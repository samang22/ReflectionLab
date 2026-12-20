# From the repository root: ./Scripts/Tests/RunLab.ps1 -Mode All -Filter ReflectionLab.
# Test uses the existing editor binaries. Timeout applies separately to each process.
[CmdletBinding()]
param(
    [ValidateSet('Build','Test','All')][string]$Mode = 'All',
    [ValidatePattern('^ReflectionLab(?:\.[A-Za-z0-9_]+)*\.?$')][string]$Filter = 'ReflectionLab.',
    [string]$EngineRoot = 'C:/Program Files/Epic Games/UE_5.9',
    [ValidateRange(1,86400)][int]$TimeoutSeconds = 1200
)
$ErrorActionPreference = 'Stop'

function Assert-LabResults([string[]]$Lines) {
    $found = 0
    $passed = @{}
    $complete = $false
    foreach ($line in $Lines) {
        if ($line -match 'LogAutomationController: Error:|Fatal error:|Assertion failed:|LogAutomationCommandLine: Error:') {
            throw $line
        }
        if ($line -match 'LogAutomationCommandLine: .*Found (\d+) automation tests?\b') {
            $found = [int]$Matches[1]
        }
        if ($line -match 'LogAutomationController: .*Test Completed\. Result=\{([^}]+)\} .*Path=\{([^}]+)\}') {
            if ($Matches[1] -ne 'Success') { throw $line }
            $passed[$Matches[2]] = $true
        }
        if ($line -match 'LogAutomationCommandLine: .*TEST COMPLETE\. EXIT CODE: (-?\d+)') {
            if ($Matches[1] -ne '0') { throw $line }
            $complete = $true
        }
    }
    if (!$found) { throw "No tests discovered for $Filter" }
    if (!$complete -or $passed.Count -ne $found) {
        throw "Incomplete run: $($passed.Count)/$found succeeded, completion marker=$complete"
    }
    Write-Output "Passed $found/$found tests for $Filter"
}

function Invoke-LabProcess([string]$Stage, [string]$Program, [string]$Arguments) {
    $process = Start-Process -FilePath $Program -ArgumentList $Arguments -WorkingDirectory $root `
        -WindowStyle Hidden -PassThru -RedirectStandardOutput "$logs/$Stage.stdout.log" `
        -RedirectStandardError "$logs/$Stage.stderr.log"
    try {
        if (!$process.WaitForExit($TimeoutSeconds * 1000)) {
            if (!$process.HasExited) { & taskkill.exe /PID $process.Id /T /F | Out-Null }
            throw "$Stage timed out after $TimeoutSeconds seconds. See $logs"
        }
        $process.WaitForExit()
        if ($process.ExitCode -ne 0) {
            Get-Content -LiteralPath "$logs/$Stage.stdout.log","$logs/$Stage.stderr.log" -Tail 20
            throw "$Stage exited with $($process.ExitCode). See $logs"
        }
    } finally {
        $process.Dispose()
    }
}

$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$project = (Resolve-Path -LiteralPath "$root/ReflectionLab.uproject").Path
$engine = (Resolve-Path -LiteralPath "$EngineRoot/Engine").Path
$version = Get-Content -LiteralPath "$engine/Build/Build.version" -Raw | ConvertFrom-Json
$association = (Get-Content -LiteralPath $project -Raw | ConvertFrom-Json).EngineAssociation
if ("$($version.MajorVersion).$($version.MinorVersion)" -ne $association) {
    throw "EngineRoot does not match the project engine $association"
}
$run = (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + "-$PID"
$logs = (New-Item -ItemType Directory -Path "$root/Saved/Logs/RunLab/$run").FullName
Write-Output "RunLab logs: $logs"
if ($Mode -ne 'Test') {
    $build = (Resolve-Path -LiteralPath "$engine/Build/BatchFiles/Build.bat").Path
    $command = '"{0}" ReflectionLabEditor Win64 Development "-Project={1}" -WaitMutex -NoUBA -MaxParallelActions=5' -f $build,$project
    Invoke-LabProcess Build $env:ComSpec ('/d /s /c "' + $command + '"')
    if (!(Select-String -LiteralPath "$logs/Build.stdout.log" -Pattern 'Result:\s+Succeeded\b' -Quiet)) {
        throw "Missing successful UBT result. See $logs"
    }
    Write-Output 'ReflectionLabEditor Win64 Development succeeded'
}
if ($Mode -ne 'Build') {
    $editor = (Resolve-Path -LiteralPath "$engine/Binaries/Win64/UnrealEditor-Cmd.exe").Path
    $log = "$logs/Automation.log"
    $arguments = '"{0}" -unattended -nop4 -nosound -NoSplash -stdout -RenderOffscreen -ModelContextProtocolPort=8096 "-abslog={1}" "-ExecCmds=Automation RunTests {2};Quit" "-TestExit=Automation Test Queue Empty"' -f $project,$log,$Filter
    Invoke-LabProcess Test $editor $arguments
    Assert-LabResults (Get-Content -LiteralPath $log)
}
