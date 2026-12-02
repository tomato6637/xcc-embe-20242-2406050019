# Run after CubeMX regeneration to restore experiment targets and app.c.
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$sourceFile = Join-Path $projectRoot 'MDK-ARM/08-10_02_PWM_BreathingLED.uvprojx'
$projectFile = Join-Path $projectRoot 'MDK-ARM/Experiment3.uvprojx'
[xml]$doc = Get-Content -LiteralPath $sourceFile -Raw
$base = $doc.Project.Targets.Target | Select-Object -First 1
$base = $base.CloneNode($true)
$common = $base.TargetOption.TargetCommonOption
$common.Cpu = $common.Cpu -replace 'CLOCK\(\d+\)', 'CLOCK(168000000)'
$base.TargetOption.TargetArmAds.ArmAdsMisc.useUlib='1'
$base.TargetOption.TargetArmAds.Cads.VariousControls.MiscControls='--c99'
$base.TargetOption.DebugOption.TargetSelection='2'
$base.TargetOption.DebugOption.TargetDlls.Driver='BIN\CMSIS_AGDI.dll'
$base.TargetOption.Utilities.Flash2='BIN\UL2CM3.DLL'
$base.TargetOption.Utilities.Flash1.DriverSelection='4101'
foreach ($pathNode in $base.SelectNodes('.//FilePath')) {
  $p=$pathNode.InnerText.Replace('\','/')
  if ($p -match '/Core/(.+)$') { $pathNode.InnerText='../Core/'+$Matches[1] }
  elseif ($p -match '/Drivers/(.+)$') { $pathNode.InnerText='../Drivers/'+$Matches[1] }
}
$group = $base.Groups.Group | Where-Object {$_.GroupName -eq 'Application/User/Core'} | Select-Object -First 1
if (-not ($group.Files.File | Where-Object {$_.FileName -eq 'app.c'})) {
  $file = $doc.CreateElement('File')
  $file.InnerXml='<FileName>app.c</FileName><FileType>1</FileType><FilePath>../Core/Src/app.c</FilePath>'
  [void]$group.Files.AppendChild($file)
}
$variants = @(
  @('Breathing_2s','APP_BREATH_INTERVAL_MS=5'),
  @('Breathing_4s','APP_BREATH_INTERVAL_MS=10'),
  @('Fixed_0','APP_FIXED_CCR=0'),
  @('Fixed_200','APP_FIXED_CCR=200'),
  @('Fixed_400','APP_FIXED_CCR=400'),
  @('Fixed_800','APP_FIXED_CCR=800')
)
$targetsNode = $doc.Project.SelectSingleNode('Targets')
while ($targetsNode.HasChildNodes) { [void]$targetsNode.RemoveChild($targetsNode.FirstChild) }
foreach ($v in $variants) {
  New-Item -ItemType Directory -Path (Join-Path $projectRoot ('MDK-ARM/Objects/'+$v[0])),(Join-Path $projectRoot ('MDK-ARM/Listings/'+$v[0])) -Force | Out-Null
  $target=$base.CloneNode($true)
  $target.TargetName=$v[0]
  $target.TargetOption.TargetCommonOption.OutputDirectory='.\Objects\'+$v[0]+'\'
  $target.TargetOption.TargetCommonOption.OutputName='08-10_02_PWM_BreathingLED'
  $target.TargetOption.TargetCommonOption.ListingPath='.\Listings\'+$v[0]+'\'
  $target.TargetOption.TargetArmAds.Cads.VariousControls.Define='USE_HAL_DRIVER,STM32F407xx,'+$v[1]
  [void]$targetsNode.AppendChild($target)
}
foreach ($infos in $doc.SelectNodes('//RTE//targetInfos')) {
  while ($infos.HasChildNodes) { [void]$infos.RemoveChild($infos.FirstChild) }
  foreach ($v in $variants) {
    $info = $doc.CreateElement('targetInfo')
    $info.SetAttribute('name', $v[0])
    [void]$infos.AppendChild($info)
  }
}
$doc.Save($projectFile)
Write-Output 'Prepared MDK-ARM/Experiment3.uvprojx: six targets, ARM Compiler 5, CMSIS-DAP.'
