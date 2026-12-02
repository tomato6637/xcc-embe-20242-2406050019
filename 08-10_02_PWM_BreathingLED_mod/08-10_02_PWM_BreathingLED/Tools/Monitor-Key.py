"""Observe physical PE0/K1 and mode transitions without modifying target RAM."""
import json
import time
from pathlib import Path
from pyocd.core.helpers import ConnectHelper
from elftools.elf.elffile import ELFFile

root = Path(__file__).resolve().parents[1]
with (root/'Firmware/Breathing_2s/firmware.axf').open('rb') as stream:
    symbols = {s.name: (s['st_value'], s['st_size'])
               for s in ELFFile(stream).get_section_by_name('.symtab').iter_symbols()
               if s.name in ('app_mode', 'app_tick_ms')}
events = []
with ConnectHelper.session_with_chosen_probe(
    unique_id='0001A0000000', target_override='stm32f407ze',
    pack='E:/qianrushi/MDK5/Keil.STM32F4xx_DFP.2.14.0.pack',
    frequency=1000000, connect_mode='attach',
    options={'cmsis_dap.limit_packets': True, 'cmsis_dap.deferred_transfers': False},
) as session:
    target = session.target
    previous = None
    until = time.perf_counter()+120
    while time.perf_counter() < until:
        mode = target.read_memory(symbols['app_mode'][0], symbols['app_mode'][1]*8)
        key = target.read32(0x40021010) & 1
        tick = target.read32(symbols['app_tick_ms'][0])
        if (mode, key) != previous:
            event = {'tick_ms': tick, 'mode': mode, 'PE0': key,
                     'CCR1': target.read32(0x40014434)}
            events.append(event)
            print(json.dumps(event), flush=True)
            previous = (mode, key)
        time.sleep(0.02)
    result = {'method': 'Read-only SWD observation of physical PE0 and mode; no RAM injection',
              'events': events, 'observed_mode_changes': sum(
                  a['mode'] != b['mode'] for a,b in zip(events, events[1:]))}
    (root/'docs/physical-key-observation.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
