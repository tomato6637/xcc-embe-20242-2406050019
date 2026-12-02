"""Program/read back six lab variants and inspect live MCU registers over SWD.

Mode checks write foreground mode state through the debugger. They do not
replace physical K1/jumper tests or optical/electrical waveform measurement.
The final reset leaves the default 2-second version running.
"""
import argparse
import hashlib
import json
import time
import subprocess
from pathlib import Path
from elftools.elf.elffile import ELFFile
from intelhex import IntelHex
from pyocd.core.helpers import ConnectHelper

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--pack', default='E:/qianrushi/MDK5/Keil.STM32F4xx_DFP.2.14.0.pack')
parser.add_argument('--probe', default='0001A0000000')
args = parser.parse_args()
assert (root / 'Backup/BeforeFix_20261202/board-original-flash.bin').exists(), 'Back up flash first'

def symbols(path):
    with path.open('rb') as stream:
        table = ELFFile(stream).get_section_by_name('.symtab')
        return {s.name: (s['st_value'], s['st_size']) for s in table.iter_symbols()
                if s.name in ('app_mode', 'app_tick_ms', 'mode_started_ms', 'key_candidate')}

report = {'method': 'SWD registers and debugger-injected mode state; no physical key/LED measurement',
          'variants': {}, 'physical_key_test': 'pending', 'visual_led_test': 'pending'}
with ConnectHelper.session_with_chosen_probe(
    unique_id=args.probe, target_override='stm32f407ze', pack=args.pack,
    frequency=1000000, connect_mode='attach',
    options={'cmsis_dap.limit_packets': True, 'cmsis_dap.deferred_transfers': False},
) as session:
    target = session.target
    report['device_id'] = hex(target.read32(0xE0042000))
    report['flash_kb'] = target.read16(0x1FFF7A22)
    assert int(report['device_id'], 16) & 0xFFF == 0x413

    def flash(variant):
        folder = root / 'Firmware' / variant
        image = IntelHex(str(folder / 'firmware.hex'))
        assert all(0x08000000 <= start < end <= 0x08080000 for start, end in image.segments())
        session.close()
        ocroot = root / 'Tools/openocd'
        run = subprocess.run([str(ocroot/'bin/openocd.exe'), '-s', str(ocroot/'openocd/scripts'),
                              '-f', 'interface/cmsis-dap.cfg', '-c', 'transport select swd',
                              '-c', 'adapter speed 1000', '-f', 'target/stm32f4x.cfg', '-c',
                              'program '+(folder/'firmware.hex').as_posix()+' verify reset exit'],
                             capture_output=True, text=True, timeout=30)
        (root/'docs'/('openocd-'+variant+'.log')).write_text(run.stdout+run.stderr, encoding='utf-8')
        assert run.returncode == 0 and 'Verified OK' in run.stdout+run.stderr
        session.open()
        for start, end in image.segments():
            for address in range(start, end, 1024):
                stop = min(address + 1024, end)
                actual = bytes(target.read_memory_block8(address, stop-address))
                assert actual == image.tobinarray(start=address, end=stop-1).tobytes(), 'Flash mismatch'
        target.reset_and_halt()
        target.resume()
        time.sleep(0.15)
        return symbols(folder / 'firmware.axf')

    for variant, interval, fixed in [('Fixed_0', 0, 0), ('Fixed_200', 0, 200),
                                    ('Fixed_400', 0, 400), ('Fixed_800', 0, 800),
                                    ('Breathing_4s', 10, None), ('Breathing_2s', 5, None)]:
        print('Checking '+variant, flush=True)
        syms = flash(variant)
        tick_addr = syms['app_tick_ms'][0]
        registers = {name: target.read32(address) for name, address in {
            'RCC_PLLCFGR': 0x40023804, 'RCC_CFGR': 0x40023808,
            'GPIOF_MODER': 0x40021400, 'GPIOF_AFRL': 0x40021420,
            'GPIOE_MODER': 0x40021000, 'GPIOE_PUPDR': 0x4002100C,
            'SYSCFG_EXTICR1': 0x40013808, 'EXTI_IMR': 0x40013C00,
            'EXTI_FTSR': 0x40013C0C, 'TIM6_PSC': 0x40001028,
            'TIM6_ARR': 0x4000102C, 'TIM6_DIER': 0x4000100C,
            'TIM10_PSC': 0x40014428, 'TIM10_ARR': 0x4001442C,
            'TIM10_CCMR1': 0x40014418, 'TIM10_CCER': 0x40014420,
            'TIM10_CR1': 0x40014400, 'TIM10_DIER': 0x4001440C,
            'TIM10_CCR1': 0x40014434}.items()}
        assert registers['TIM6_PSC'] == 83 and registers['TIM6_ARR'] == 999
        assert registers['TIM6_DIER'] & 1
        assert registers['TIM10_PSC'] == 20 and registers['TIM10_ARR'] == 799
        assert registers['TIM10_CCMR1'] & 0x78 == 0x68  # PWM1, CCR preload
        assert registers['TIM10_CCER'] & 3 == 3  # enabled, low polarity
        assert registers['TIM10_CR1'] & 1 and registers['TIM10_DIER'] == 0
        assert registers['GPIOF_MODER'] >> 12 & 3 == 2
        assert registers['GPIOF_AFRL'] >> 24 & 15 == 3
        assert registers['GPIOE_MODER'] & 3 == 0 and registers['GPIOE_PUPDR'] & 3 == 1
        assert registers['SYSCFG_EXTICR1'] & 15 == 4
        assert registers['EXTI_IMR'] & 1 and registers['EXTI_FTSR'] & 1
        tick0, time0 = target.read32(tick_addr), time.perf_counter()
        time.sleep(0.2)
        tick1, time1 = target.read32(tick_addr), time.perf_counter()
        tick_rate = (tick1-tick0)/(time1-time0)
        assert 900 < tick_rate < 1100, ('Unexpected tick rate', tick_rate)
        result = {'flash_readback': 'PASS', 'hex_sha256': hashlib.sha256(
            (root/'Firmware'/variant/'firmware.hex').read_bytes()).hexdigest(),
                  'registers': registers, 'approx_tick_hz_host_clock': round(tick_rate, 2)}
        if fixed is not None:
            assert registers['TIM10_CCR1'] == fixed
            time.sleep(0.1)
            assert target.read32(0x40014434) == fixed
            result['fixed_ccr'] = fixed
        else:
            mode_addr, mode_size = syms['app_mode']
            start_addr = syms['mode_started_ms'][0]
            assert target.read_memory(mode_addr, mode_size*8) == 0
            assert target.read32(0x40014434) == 800
            traces = {}
            for mode in (1, 2):
                target.halt()
                start_tick = target.read32(tick_addr)
                target.write32(start_addr, start_tick)
                target.write_memory(mode_addr, mode, mode_size*8)
                target.resume()
                trace = []
                until = time.perf_counter() + (1.15 if mode == 1 else interval*0.4+0.15)
                while time.perf_counter() < until:
                    before = target.read32(tick_addr)-start_tick
                    ccr = target.read32(0x40014434)
                    after = target.read32(tick_addr)-start_tick
                    if mode == 1:
                        allowed = {800 if (t//500)%2 == 0 else 0 for t in range(max(0,before-2), after+3)}
                        assert ccr in allowed
                    else:
                        allowed = set()
                        for t in range(max(0,before-2), after+3):
                            phase = (t//interval)%400
                            allowed.add(phase*4 if phase <= 200 else 1600-phase*4)
                        assert ccr in allowed, (variant, before, after, ccr)
                    trace.append({'tick_ms': before, 'ccr': ccr})
                    time.sleep(0.06)
                assert len({point['ccr'] for point in trace}) > 1
                if mode == 2:
                    values = [point['ccr'] for point in trace]
                    assert max(values) >= 760 and min(values) <= 40
                    assert any(b>a for a,b in zip(values, values[1:]))
                    assert any(b<a for a,b in zip(values, values[1:]))
                traces[str(mode)] = trace
            result['debugger_mode_traces'] = traces
        report['variants'][variant] = result
        (root/'docs/board-verification.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
        print(variant+': PASS', flush=True)
    target.reset_and_halt()
    target.resume()
    time.sleep(0.1)
    assert target.read_memory(syms['app_mode'][0], syms['app_mode'][1]*8) == 0
    assert target.read32(0x40014434) == 800
    report['final_firmware'] = 'Breathing_2s, reset to default ON mode'
    report['status'] = 'PASS'
    (root/'docs/board-verification.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    print('PASS: final default 2-second firmware is running', flush=True)
