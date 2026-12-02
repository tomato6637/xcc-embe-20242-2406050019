param([string]$Toolchain = 'C:/Keil_v5/ARM/ARMCC/bin')
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$variants = [ordered]@{
  Breathing_2s='APP_BREATH_INTERVAL_MS=5'
  Breathing_4s='APP_BREATH_INTERVAL_MS=10'
  Fixed_0='APP_FIXED_CCR=0'
  Fixed_200='APP_FIXED_CCR=200'
  Fixed_400='APP_FIXED_CCR=400'
  Fixed_800='APP_FIXED_CCR=800'
}
[xml]$project = Get-Content (Join-Path $projectRoot 'MDK-ARM/08-10_02_PWM_BreathingLED.uvprojx')
$files = $project.Project.Targets.Target[0]
if (-not $files) { $files=$project.Project.Targets.Target }
$sources = @($files.Groups.Group.Files.File.FilePath | Where-Object { $_ -like '*.c' })
$includes = 'Core/Inc','Drivers/STM32F4xx_HAL_Driver/Inc','Drivers/STM32F4xx_HAL_Driver/Inc/Legacy','Drivers/CMSIS/Device/ST/STM32F4xx/Include','Drivers/CMSIS/Include'
Push-Location $projectRoot
try {
  foreach ($variant in $variants.Keys) {
    $out = Join-Path $projectRoot ('Firmware/'+$variant)
    New-Item -ItemType Directory -Path $out -Force | Out-Null
    $log = Join-Path $projectRoot ('docs/armcc-'+$variant+'.log')
    "ARM Compiler 5 build: $variant" | Set-Content $log
    $objects = @()
    foreach ($source in $sources) {
      $inputFile = [IO.Path]::GetFullPath((Join-Path "$projectRoot/MDK-ARM" $source))
      $objectFile = Join-Path $out (([IO.Path]::GetFileNameWithoutExtension($source))+'.o')
      $argsList = @('--cpu','Cortex-M4.fp','--c99','-c','-g','-O1','--split_sections','--library_type=microlib','-D__MICROLIB','-DUSE_HAL_DRIVER','-DSTM32F407xx',('-D'+$variants[$variant]))
      foreach ($include in $includes) { $argsList += @('-I',(Join-Path $projectRoot $include)) }
      & "$Toolchain/armcc.exe" @argsList $inputFile '-o' $objectFile 2>&1 | Tee-Object -FilePath $log -Append
      if ($LASTEXITCODE -ne 0) { throw "C compile failed: $source" }
      $objects += $objectFile
    }
    $startup = Join-Path $out 'startup_stm32f407xx.o'
    & "$Toolchain/armasm.exe" '--cpu' 'Cortex-M4.fp' '-g' '--pd' '__MICROLIB SETA 1' 'MDK-ARM/startup_stm32f407xx.s' '-o' $startup 2>&1 | Tee-Object -FilePath $log -Append
    if ($LASTEXITCODE -ne 0) { throw 'Assembler failed' }
    $objects += $startup
    $scatter = Join-Path $out 'firmware.sct'
    @'
LR_IROM1 0x08000000 0x00080000 {
  ER_IROM1 0x08000000 0x00080000 {
    startup_stm32f407xx.o (RESET, +First)
    *(InRoot$$Sections)
    .ANY (+RO)
  }
  RW_IRAM1 0x20000000 0x00020000 { .ANY (+RW +ZI) }
}
'@ | Set-Content $scatter -Encoding ascii
    $axf = Join-Path $out 'firmware.axf'
    & "$Toolchain/armlink.exe" '--cpu' 'Cortex-M4.fp' '--library_type=microlib' '--strict' '--scatter' $scatter '--map' '--symbols' '--list' (Join-Path $out 'firmware.map') @objects '-o' $axf 2>&1 | Tee-Object -FilePath $log -Append
    if ($LASTEXITCODE -ne 0) { throw 'Link failed' }
    & "$Toolchain/fromelf.exe" '--i32combined' '--output' (Join-Path $out 'firmware.hex') $axf
    if ($LASTEXITCODE -ne 0) { throw 'HEX conversion failed' }
    $logText = Get-Content $log -Raw
    if ($logText -match '(?i)warning|error') { throw "Warnings/errors: $log" }
    "PASS: $variant (0 errors, 0 warnings)" | Tee-Object -FilePath $log -Append
  }
} finally { Pop-Location }
