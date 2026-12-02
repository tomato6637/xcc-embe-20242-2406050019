param([switch]$Fault)
$ErrorActionPreference='Stop'
Set-Location -LiteralPath $PSScriptRoot
$taskPython='C:/Program Files/WindowsApps/OpenAI.CodexPrimaryRuntime.v26-1130-1169-0_26.1130.1169.0_x64__3k8sg7r9htsxt/dependencies/python/python.exe'
if($Fault){ & $taskPython tools/build.py --fault } else { & $taskPython tools/build.py }
exit $LASTEXITCODE
