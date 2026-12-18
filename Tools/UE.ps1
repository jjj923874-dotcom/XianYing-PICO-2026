param([ValidateSet('Editor','Android','Test','TestNoInput','Log')][string]$Task='Editor',[string]$EngineRoot=$env:UE_ROOT)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$project=Join-Path $root 'XianYing.uproject'
if (!(Test-Path -LiteralPath $project)){throw "Missing $project"}
if ($Task -eq 'Log') {
 $adb=Get-Command adb.exe -ErrorAction SilentlyContinue
 if ($adb) {$exe=$adb.Source} elseif ($env:ANDROID_HOME) {$exe=Join-Path $env:ANDROID_HOME 'platform-tools\adb.exe'} else {throw 'Set ANDROID_HOME or add adb to PATH.'}
 $devices=@(& $exe devices | Where-Object {$_ -match '\sdevice$'})
 if ($devices.Count -ne 1){throw 'Connect one authorized headset.'}
 $log=Join-Path $root ('PICO_'+(Get-Date -Format yyyyMMdd_HHmmss)+'.txt')
 & $exe logcat -d -v threadtime | Select-String -Pattern 'XianYing|com\.xianying\.five|XY11|XY5 |B01 |B02 |VR45|XYMemory|Darkroom|OpenXR|GaussianSplat|Fatal signal|AndroidRuntime' | ForEach-Object {$_.Line} | Set-Content -Encoding UTF8 $log
 if ($LASTEXITCODE -ne 0 -or !(Test-Path $log)){throw 'No log available.'}
 Write-Output $log
 exit 0
}
if (!$EngineRoot) {$EngineRoot=(Get-ItemProperty 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.8' -ErrorAction SilentlyContinue).InstalledDirectory}
if (!$EngineRoot){throw 'Supply -EngineRoot with the UE 5.8.4 folder containing Engine.'}
$eng=Join-Path $EngineRoot 'Engine'
$version=Get-Content (Join-Path $eng 'Build\Build.version') -Raw | ConvertFrom-Json
if ("$($version.MajorVersion).$($version.MinorVersion).$($version.PatchVersion)" -ne '5.8.4'){throw 'Use UE 5.8.4 for this handoff.'}
& "$eng\Build\BatchFiles\Build.bat" XianYingEditor Win64 Development "-Project=$project" -WaitMutex -NoUBA -MaxParallelActions=5
if ($LASTEXITCODE -ne 0){throw 'Editor build failed.'}
if ($Task -eq 'Editor'){exit 0}
if ($Task -eq 'Android'){
 & "$PSScriptRoot/Build14.ps1" -EngineRoot $EngineRoot
 exit 0
}
$log=Join-Path $root ("$Task-"+(Get-Date -Format yyyyMMdd_HHmmss)+'.log')
$flags=@('-game','-NoHMD','-RenderOffscreen','-unattended','-nop4','-ResX=900','-ResY=720','-windowed','-DDC=InstalledNoZenLocalFallback','-XYTrayCheck','-XYMemoryCheck','-XYFiveCheck','-benchmark','-fps=15','-seconds=425','-nosound','-NoSplash',"-abslog=$log")
if ($Task -eq 'TestNoInput'){$flags+='-XYNoPress'}
& "$eng\Binaries\Win64\UnrealEditor-Cmd.exe" $project @flags
if ($LASTEXITCODE -ne 0){throw "Test failed. See $log"}
$s=Get-Content -Raw -LiteralPath $log -Encoding UTF8
$pos=0
foreach($key in @('XYMemory travel','B01 first photo taken','B02 second photo taken','XY5 Garden to Dining','VR45 stage 3','VR45 stage 6','XY5 Wall to Darkroom','LoadMap: /Game/XianYing/Maps/Production/L_Darkroom')){
 $pos=$s.IndexOf($key,$pos)
 if ($pos -lt 0){throw "Missing $key in $log"}
}
if ($Task -eq 'TestNoInput' -and ([regex]::Matches($s,'XY18 simulated press after hold')).Count -lt 2){throw 'Missing delayed input evidence.'}
Write-Output "PASS $log"
