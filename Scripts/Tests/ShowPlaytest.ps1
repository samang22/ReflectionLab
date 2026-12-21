# Display the latest run or a specified run directory. Never modify the raw records.
[CmdletBinding()]
param([string]$Run, [switch]$IncludeDebug, [switch]$IncludeTuned)
$ErrorActionPreference = 'Stop'
function Test-IncludedAttempt($Row) {
    $IncludeDebug -or ($Row.result -in 'clear','death' -and [double]$Row.assisted -eq 0 -and ($IncludeTuned -or [double]$Row.tuned -eq 0))
}
if (!$Run) {
    $files = @(Get-ChildItem "$PSScriptRoot/../../Saved/Lab/Playtests/*/attempts.csv" |
        Sort-Object LastWriteTimeUtc -Descending)
    if (!$files.Count) { throw 'No completed attempts yet.' }
    $Run = $files[0].DirectoryName
    foreach ($candidate in $files) {
        if (Import-Csv -LiteralPath $candidate.FullName | Where-Object { Test-IncludedAttempt $_ } | Select-Object -First 1) {
            $Run = $candidate.DirectoryName
            break
        }
    }
}
Write-Host "Playtest $Run"
$rows = @(Import-Csv -LiteralPath (Join-Path $Run 'attempts.csv'))
$events = Import-Csv -LiteralPath (Join-Path $Run 'events.csv') | Group-Object id -AsHashTable -AsString
$valid = @($rows | Where-Object { Test-IncludedAttempt $_ })
Write-Host "Included $($valid.Count)/$($rows.Count) attempts. Use -IncludeDebug for all records."
if (!$valid.Count) { return }
function Sum-Field($Items, $Key) {
    ($Items | Measure-Object -Property $Key -Sum).Sum
}
$valid | Group-Object round | ForEach-Object {
    $items = $_.Group
    [pscustomobject]@{
        Round = $_.Name
        CombatSeconds = [math]::Round((Sum-Field $items seconds), 2)
        BossSeconds = [math]::Round((Sum-Field @($items | Where-Object kind -eq boss) seconds), 2)
        Deaths = @($items | Where-Object result -eq death).Count
        Reentries = @($items | Where-Object { [int]$_.attempt -gt 1 }).Count
        Hits = Sum-Field $items hits
        Damage = Sum-Field $items damage_taken
    }
} | Format-Table -AutoSize
$valid | Format-Table id,round,wave,kind,attempt,result,seconds,end_hp,last_hit,parry_rate,perfect_roll_rate,rally_rate -AutoSize
foreach ($item in $valid) {
    $history = @($events[$item.id])
    $sources = @($history | Where-Object event -like 'hit_*' | Group-Object event | ForEach-Object { "$($_.Name)=$($_.Count)" })
    $reasons = @($history | Where-Object event -in 'stagger_bank','stagger_double_bank','stagger_shield_return' | ForEach-Object { $_.event })
    if ($sources.Count -or $reasons.Count) {
        Write-Host "#$($item.id)  damage sources [$($sources -join ', ')]  mirror stagger [$($reasons -join ', ')]"
    }
    $transfer = $history | Where-Object event -eq transfer | Select-Object -First 1
    $post = if ($transfer) { [math]::Round(([double]$item.seconds - [double]$transfer.seconds), 2) } else { '-' }
    $fails = @($history | Where-Object event -eq rally_fail | ForEach-Object { [int][double]$_.value })
    $parts = @($history | Where-Object event -eq part_broken | ForEach-Object { $_.seconds })
    $damage = @()
    foreach ($entry in $history) {
        if ($entry.event -eq 'stagger') { $damage += 0.0 }
        if ($entry.event -eq 'stagger_damage' -and $damage.Count) { $damage[-1] += [double]$entry.value }
    }
    if ($transfer -or $fails.Count -or $parts.Count -or $damage.Count) {
        Write-Host "#$($item.id)  failed stages [$($fails -join ', ')]  post-transfer sec $post  parts at sec [$($parts -join ', ')]  stagger damage [$($damage -join ', ')]"
    }
}
