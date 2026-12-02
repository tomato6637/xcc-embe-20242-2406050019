param([switch]$Fault, [switch]$RestoreOriginal)
$ErrorActionPreference='Stop'
Set-Location -LiteralPath $PSScriptRoot
$taskOpenOcd=Join-Path $PSScriptRoot 'tools/openocd/xpack-openocd-0.12.0-7/bin/openocd.exe'
$taskFirmware='build/1103_UART_Mobile_Web.elf'
if($Fault){$taskFirmware='build_fault/1103_UART_Mobile_Web.elf'}
if($RestoreOriginal){$taskFirmware='backup/original_flash_verified.bin'}
if(-not(Test-Path -LiteralPath $taskFirmware)){throw "Firmware missing: $taskFirmware"}
$taskProgram="program $taskFirmware verify reset exit"
if($RestoreOriginal){$taskProgram="program $taskFirmware 0x08000000 verify reset exit"}
& $taskOpenOcd -f interface/cmsis-dap.cfg -f target/stm32f4x.cfg -c 'adapter speed 1000' -c init -c 'cmsis-dap quirk enable' -c $taskProgram 2>&1 | Tee-Object -FilePath 'evidence/flash-last.log'
exit $LASTEXITCODE
