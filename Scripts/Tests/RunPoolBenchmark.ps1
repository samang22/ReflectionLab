param(
    [Parameter(Mandatory=$true)][ValidatePattern('^(before|after|none)$')][string]$Label,
    [string]$EngineRoot = 'C:/Program Files/Epic Games/UE_5.8',
    [ValidateRange(1,100)][int]$Runs = 5
)
$ErrorActionPreference = 'Stop'
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$projectFile = Join-Path $projectRoot 'ReflectionLab.uproject'
$editorCmd = Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
if (-not (Test-Path -LiteralPath $editorCmd)) { throw "Missing engine: $editorCmd" }
$runningEditors = @(Get-CimInstance Win32_Process | Where-Object {
    $_.Name -in @('UnrealEditor.exe', 'UnrealEditor-Cmd.exe') -and $_.CommandLine -like '*ReflectionLab.uproject*'
})
if ($runningEditors.Count) { throw 'Close ReflectionLab editor/test instances before measuring.' }
for ($index=1; $index -le $Runs; $index++) {
    $log = Join-Path $projectRoot "Saved/Logs/Pool_${Label}_${index}.log"
    $testName = if ($Label -eq 'none') { 'ReflectionLabPerformance.NoPool' } else { 'ReflectionLabPerformance.Pools' }
    & $editorCmd $projectFile /Engine/Maps/Entry -unattended -nop4 -nosplash -nosound -nullrhi `
        "-ExecCmds=Automation RunTests $testName" `
        '-TestExit=Automation Test Queue Empty' "-RLPoolBenchmarkLabel=${Label}_$index" "-abslog=$log" *> "$log.console.log"
    if ($LASTEXITCODE -ne 0) { throw "Benchmark failed; see $log" }
    if (-not (Select-String -LiteralPath $log -Pattern 'Test Completed. Result=\{Success\}' -Quiet)) {
        throw "Benchmark did not report a passing test; see $log"
    }
    Write-Output "$Label $index/$Runs completed"
}
