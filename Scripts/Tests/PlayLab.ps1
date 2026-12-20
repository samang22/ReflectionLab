# Isolated editor process. No map or DataAsset saves.
[CmdletBinding()]
param(
    [ValidateRange(1,5)][int]$Round = 3,
    [switch]$Boss, [switch]$Panel, [switch]$Probe, [switch]$Swing, [switch]$UI,
    [ValidateSet('Default','A','B')][string]$Preset = 'Default',
    [ValidateRange(1,60)][int]$Seconds = 2,
    [string]$EngineRoot = 'C:/Program Files/Epic Games/UE_5.9',
    [ValidateRange(30,1800)][int]$TimeoutSeconds = 240
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$room = @('R01_Explosion','R02_Reflection','R03_OverloadRally','R04_TwinCores','R05_RobotBoss')[$Round-1]
$editor = (Resolve-Path "$EngineRoot/Engine/Binaries/Win64/UnrealEditor-Cmd.exe").Path
$run = (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + "-$PID"
$folder = (New-Item -ItemType Directory -Path "$root/Saved/Lab/Runs/$run").FullName
$log = "$folder/PIE.log"
Write-Output "PlayLab: $folder"
$options = "-LabRun=$run -LabRound=$Round -LabSeconds=$Seconds -LabPreset=$Preset"
if ($Boss) { $options += ' -LabBoss' }
if ($Panel) { $options += ' -LabPanel' }
if ($Probe) { $options += ' -LabProbe' }
if ($Swing) { $options += ' -LabSwing' }
if ($UI) { $options += ' -LabUI' }
$arguments = '"{0}/ReflectionLab.uproject" /Game/ReflectionLab/Maps/Campaign/Rooms/{1} -unattended -nop4 -nosound -NoSplash -RenderOffscreen -NoSaveLayout -NoAutoSave -ModelContextProtocolPort=8097 "-ExecutePythonScript={0}/Scripts/Tests/play_lab.py" "-abslog={2}" {3}' -f $root,$room,$log,$options
$p = Start-Process -FilePath $editor -ArgumentList $arguments -WorkingDirectory $root -WindowStyle Hidden -PassThru
try {
    if (!$p.WaitForExit($TimeoutSeconds * 1000)) {
        if (!$p.HasExited) { & taskkill.exe /PID $p.Id /T /F | Out-Null }
        throw "PlayLab timeout. See $log"
    }
    $summary = Select-String -LiteralPath $log -Pattern 'PLAYLAB |Fatal error:|Assertion failed:|LogPython: Error:|Ensure condition failed'
    $summary.Line | Write-Output
    $events = (Select-String -LiteralPath $log -Pattern 'RLLAB (OK|FAIL)').Line
    $events | Write-Output
    if (!($events -match "RLLAB OK status panel=$([int]$Panel.IsPresent) boss=$([int]$Boss.IsPresent) ") -or
        ($Probe -and !($events -match 'RLLAB OK fire ')) -or
        ($Preset -ne 'Default' -and !($events -match "RLLAB OK $Preset "))) {
        throw "PIE state or command mismatch. See $log"
    }
    if ($p.ExitCode -ne 0 -or !($summary.Line -match 'PLAYLAB PASS ') -or
        ($summary.Line -match 'PLAYLAB FAIL|Fatal error:|Assertion failed:|LogPython: Error:|Ensure condition failed') -or
        !(Test-Path "$folder/frame*.png") -or !(Test-Path "$folder/session.json")) {
        throw "PIE verification failed. See $log"
    }
} finally { $p.Dispose() }
