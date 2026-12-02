"""Read and preserve connected F407 flash before programming. Requires pyocd."""
import hashlib
import json
from pathlib import Path
from pyocd.core.helpers import ConnectHelper

root = Path(__file__).resolve().parents[1]
pack = Path('E:/qianrushi/MDK5/Keil.STM32F4xx_DFP.2.14.0.pack')
with ConnectHelper.session_with_chosen_probe(
    unique_id='0001A0000000', target_override='stm32f407ze',
    pack=str(pack), frequency=1000000, connect_mode='attach',
    options={'cmsis_dap.limit_packets': True, 'cmsis_dap.deferred_transfers': False},
) as session:
    target = session.target
    target.halt()
    try:
        chip_id = target.read32(0xE0042000)
        flash_kb = target.read16(0x1FFF7A22)
        assert chip_id & 0xFFF == 0x413, 'Unexpected MCU; do not program'
        assert flash_kb in (512, 1024), 'Unexpected flash capacity'
        data = bytearray()
        for offset in range(0, flash_kb * 1024, 1024):
            data.extend(target.read_memory_block8(0x08000000 + offset, 1024))
            if offset % (256 * 1024) == 0:
                print(f'Backing up flash: {offset // 1024}/{flash_kb} KiB', flush=True)
        output = root / 'Backup/BeforeFix_20261202/board-original-flash.bin'
        assert not output.exists(), 'Never overwrite the original flash backup'
        output.write_bytes(data)
        info = dict(device_id=hex(chip_id), flash_kb=flash_kb,
                    backup=str(output), sha256=hashlib.sha256(data).hexdigest())
        output.with_suffix('.json').write_text(json.dumps(info, indent=2), encoding='utf-8')
        print(json.dumps(info, indent=2))
    finally:
        target.resume()
