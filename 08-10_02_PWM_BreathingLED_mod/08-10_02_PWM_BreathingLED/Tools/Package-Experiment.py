"""Package source, firmware, report and evidence; exclude backups and caches."""
import hashlib
import json
import zipfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
files = [root/'README.md', root/'实验报告.md', root/'08-10_02_PWM_BreathingLED.ioc']
for folder in ('Core', 'Drivers', 'Tests'):
    files += [p for p in (root/folder).rglob('*') if p.is_file() and '__pycache__' not in p.parts]
files += [p for p in (root/'MDK-ARM').iterdir() if p.suffix in ('.uvprojx', '.uvoptx', '.s')]
files += [p for p in (root/'MDK-ARM/RTE').rglob('*') if p.is_file()]
files += [p for p in (root/'Firmware').rglob('*') if p.suffix in ('.axf', '.hex', '.map', '.sct')]
files += [p for p in (root/'Tools').iterdir() if p.suffix in ('.ps1', '.py', '.txt')]
files += [p for p in (root/'Tools/openocd').rglob('*') if p.is_file()]
for pattern in ('armcc-*.log', 'openocd-*.log', 'host-tests-20261202.log',
                'board-verification.json', 'board-verification.log',
                'physical-key-observation.*', 'reset-diagnosis.*', 'cubemx-check-20261202.log'):
    files += list((root/'docs').glob(pattern))
for name in ('board-keypad-marked.jpg', '按键位置说明.md',
             'physical-key-observation-before-photo.log', 'physical-key-observation-before-photo.json',
             'flash-Breathing_2s.log'):
    path = root/'docs'/name
    if path.exists():
        files.append(path)
files = sorted(set(files))
manifest = {
    'software_and_debug_validation': 'PASS',
    'physical_key_acceptance': 'PENDING: P8 2-3 jumper location/connection not confirmed',
    'final_firmware': 'Breathing_2s, default ON',
    'files': {p.relative_to(root).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
              for p in files},
}
manifest_path = root/'docs/package-manifest.json'
manifest_path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False), encoding='utf-8')
files.append(manifest_path)
output = root/'课堂实验3_工程与报告_20261202.zip'
with zipfile.ZipFile(output, 'w', compression=zipfile.ZIP_DEFLATED) as archive:
    for path in files:
        archive.write(path, root.name+'/'+path.relative_to(root).as_posix())
with zipfile.ZipFile(output) as archive:
    assert archive.testzip() is None
    assert len(archive.namelist()) == len(files)
print(f'Created and verified {output.name}: {len(files)} files, {output.stat().st_size} bytes')
