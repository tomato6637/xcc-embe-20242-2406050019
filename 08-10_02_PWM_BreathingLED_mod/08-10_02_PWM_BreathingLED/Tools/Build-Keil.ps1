param([string]$UV4 = 'C:/Keil_v5/UV4/UV4.exe')
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
& (Join-Path $PSScriptRoot 'Prepare-Keil.ps1')
$project = Join-Path $projectRoot 'MDK-ARM/Experiment3.uvprojx'
$targets = 'Breathing_2s','Breathing_4s','Fixed_0','Fixed_200','Fixed_400','Fixed_800'
foreach ($target in $targets) {
  $log = Join-Path $projectRoot ('docs/keil-' + $target + '.log')
  $argsList = @('-r', $project, '-t', $target, '-o', $log)
  $process = Start-Process -FilePath $UV4 -ArgumentList $argsList -WindowStyle Hidden -PassThru
  if (-not $process.WaitForExit(60000)) {
    Stop-Process -Id $process.Id
    Write-Warning 'uVision did not finish in 60 seconds; using the installed ARM Compiler 5 directly.'
    & (Join-Path $PSScriptRoot 'Build-Armcc.ps1')
    return
  }
  if ($process.ExitCode -notin 0,1 -or -not (Test-Path -LiteralPath $log)) {
    Write-Warning "uVision exited without a build log (exit $($process.ExitCode)); using ARM Compiler 5 directly."
    & (Join-Path $PSScriptRoot 'Build-Armcc.ps1')
    return
  }
  $result = Get-Content -LiteralPath $log -Raw
  if ($result -notmatch '0 Error\(s\), 0 Warning\(s\)') {
    throw "Build failed or warned: $target. See $log"
  }
  Write-Output "$target : 0 errors, 0 warnings"
}
