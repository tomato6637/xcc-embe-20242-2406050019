param(
  [ValidateSet('Breathing_2s','Breathing_4s','Fixed_0','Fixed_200','Fixed_400','Fixed_800')]
  [string]$Variant = 'Breathing_2s'
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$openocd = Join-Path $PSScriptRoot 'openocd/bin/openocd.exe'
$scripts = Join-Path $PSScriptRoot 'openocd/openocd/scripts'
$firmware = (Join-Path $projectRoot ("Firmware/$Variant/firmware.hex")).Replace('\','/')
if (-not (Test-Path -LiteralPath $firmware)) { throw "Missing firmware: $firmware" }
$log = Join-Path $projectRoot ("docs/flash-$Variant.log")
& $openocd '-s' $scripts '-f' 'interface/cmsis-dap.cfg' '-c' 'transport select swd' '-c' 'adapter speed 1000' '-f' 'target/stm32f4x.cfg' '-c' 'gdb_port disabled' '-c' 'telnet_port disabled' '-c' 'tcl_port disabled' '-c' "program {$firmware} verify reset exit" 2>&1 | Tee-Object -FilePath $log
if ($LASTEXITCODE -ne 0) { throw "Programming failed. See $log" }
if ((Get-Content $log -Raw) -notmatch 'Verified OK') { throw 'Programming completed without verification confirmation' }
Write-Output "$Variant programmed, verified, and running."
