param([Parameter(Mandatory=$true)][string]$EngineRoot)
$ErrorActionPreference="Stop"
$r=Split-Path $PSScriptRoot -Parent
$pr=Join-Path $r 'XianYing.uproject'
$uat=Join-Path $EngineRoot 'Engine/Build/BatchFiles/RunUAT.bat'
$shared=@('BuildCookRun',"-project=$pr",'-targetplatform=Android','-cookflavor=ASTC','-clientconfig=Development','-map=/Game/XianYing/Maps/Production/L_Darkroom+/Game/XianYing/Maps/Production/living_room+/Game/XianYing/Maps/Production/garden+/Game/XianYing/Maps/Tests/L_VR45','-pak','-noP4','-unattended','-utf8output','-AdditionalBuildOptions=-NoUBA -MaxParallelActions=5','-AdditionalCookerOptions=-DDC=InstalledNoZenLocalFallback')
& $uat @shared -build -cook -skipstage -skippackage
if($LASTEXITCODE){throw "Cook failed"}
python "$PSScriptRoot/chapters.py" "$r/Donor14" "$r/Saved/Cooked/Android_ASTC" install "$r/Docs/installed.sha256"
if($LASTEXITCODE){throw "Overlay failed"}
$installed=(Get-Content -LiteralPath "$r/Docs/installed.sha256") -join "`n"
$expected=(Get-Content -LiteralPath "$r/Docs/donor18.sha256") -join "`n"
if($installed -cne $expected){throw "Donor mismatch"}
& $uat @shared -skipcook -stage -package -archive "-archivedirectory=$r/Builds/Merge18"
if($LASTEXITCODE){throw "Package failed"}
