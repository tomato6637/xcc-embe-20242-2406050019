param([string]$Compiler = 'gcc')
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
Push-Location $projectRoot
try {
  $testDir = Join-Path $env:TEMP 'pwm-breathing-tests'
  New-Item -ItemType Directory -Path $testDir -Force | Out-Null
  $variants = @(
    @{Name='Breathing_2s'; Define='APP_BREATH_INTERVAL_MS=5'},
    @{Name='Breathing_4s'; Define='APP_BREATH_INTERVAL_MS=10'},
    @{Name='Fixed_0'; Define='APP_FIXED_CCR=0'},
    @{Name='Fixed_200'; Define='APP_FIXED_CCR=200'},
    @{Name='Fixed_400'; Define='APP_FIXED_CCR=400'},
    @{Name='Fixed_800'; Define='APP_FIXED_CCR=800'}
  )
  foreach ($v in $variants) {
    $exe = Join-Path $testDir ($v.Name+'.exe')
    & $Compiler '-std=c99' '-I' 'Tests/stubs' '-I' 'Core/Inc' ('-D'+$v.Define) 'Tests/test_app.c' '-o' $exe
    if ($LASTEXITCODE -ne 0) { throw ('Compile failed: '+$v.Name) }
    & $exe
    if ($LASTEXITCODE -ne 0) { throw ('Test failed: '+$v.Name) }
    Write-Output ($v.Name+': PASS')
  }
} finally { Pop-Location }
