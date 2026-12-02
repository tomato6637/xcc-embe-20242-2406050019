param([string]$Port='COM3', [int]$HttpPort=8765)
$ErrorActionPreference='Stop'
Set-Location -LiteralPath $PSScriptRoot
$taskPython='C:/Program Files/WindowsApps/OpenAI.CodexPrimaryRuntime.v26-1130-1169-0_26.1130.1169.0_x64__3k8sg7r9htsxt/dependencies/python/python.exe'
if(-not (Test-Path -LiteralPath $taskPython)){$taskPython=$null}
if(-not $taskPython){$taskPython=(Get-Command python).Source}
& $taskPython 'host/gateway.py' --port $Port --http-port $HttpPort --bind 0.0.0.0
exit $LASTEXITCODE
