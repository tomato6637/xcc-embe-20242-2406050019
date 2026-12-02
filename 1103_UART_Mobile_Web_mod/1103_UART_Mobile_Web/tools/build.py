"""Reproducible GCC build using the installed STM32CubeIDE toolchain."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
root = Path(__file__).resolve().parents[1]
os.chdir(root)
parser = argparse.ArgumentParser()
parser.add_argument('--fault', action='store_true')
args = parser.parse_args()
build = root / ('build_fault' if args.fault else 'build')
build.mkdir(exist_ok=True)
gcc = shutil.which('arm-none-eabi-gcc')
if not gcc:
    raise SystemExit('Install GCC for STM32 or add arm-none-eabi-gcc to PATH')
binpath = Path(gcc).parent
flags = ['-mcpu=cortex-m4','-mthumb','-mfpu=fpv4-sp-d16','-mfloat-abi=hard',
         '-std=gnu11','-Og','-g3','-Wall','-Wextra','-ffunction-sections','-fdata-sections',
         '-DUSE_HAL_DRIVER','-DSTM32F407xx','-DHSE_VALUE=8000000',
         '-ICore/Inc','-IDrivers/STM32F4xx_HAL_Driver/Inc',
         '-IDrivers/STM32F4xx_HAL_Driver/Inc/Legacy','-IDrivers/CMSIS/Device/ST/STM32F4xx/Include',
         '-IDrivers/CMSIS/Include']
if args.fault:
    flags += ['-DDHT11_FORCE_ERROR']
hal = ['hal','hal_cortex','hal_gpio','hal_rcc','hal_rcc_ex','hal_flash','hal_flash_ex',
       'hal_flash_ramfunc','hal_pwr','hal_pwr_ex','hal_sram','hal_dma','ll_fsmc']
sources = list((root/'Core/Src').glob('*.c'))
sources += [root/'Drivers/STM32F4xx_HAL_Driver/Src'/('stm32f4xx_'+s+'.c') for s in hal]
sources += list((root/'Core/Startup').glob('*.s'))
objects = []
log = []
def run(command):
    result = subprocess.run([str(x) for x in command], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    log.append(result.stdout)
    if result.stdout:
        print(result.stdout, end='')
    if result.returncode:
        (build/'build.log').write_text(''.join(log),encoding='utf-8')
        raise SystemExit(result.returncode)
for source in sources:
    obj = build/(source.stem+'.o')
    run([gcc,*flags,'-c',source,'-o',obj])
    objects.append(obj)
elf = build/'1103_UART_Mobile_Web.elf'
run([gcc,*flags,*objects,'-TSTM32F407ZETX_FLASH.ld','--specs=nano.specs','--specs=nosys.specs',
     '-Wl,--gc-sections',f'-Wl,-Map={build / "1103_UART_Mobile_Web.map"}', '-Wl,--start-group','-lc','-lm','-Wl,--end-group','-o',elf])
run([binpath/'arm-none-eabi-size.exe',elf])
for fmt, suffix in [('ihex','hex'),('binary','bin')]:
    run([binpath/'arm-none-eabi-objcopy.exe','-O',fmt,elf,build/('1103_UART_Mobile_Web.'+suffix)])
(build/'build.log').write_text(''.join(log),encoding='utf-8')
print('BUILD OK:',elf)
