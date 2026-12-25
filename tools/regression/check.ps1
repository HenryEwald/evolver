# Run from the repository root in Windows PowerShell 5.1.
[CmdletBinding()]
param(
    [ValidateSet('Auto','Static','Smoke','Targeted','Subsystem','Integration','Full','Release')]
    [string]$Profile='Auto',
    [string]$Build=$env:EVOLVER_GUI_BUILD,[string]$Engine='bin/evolver-engine.exe',
    [string]$Base='HEAD',[string[]]$Files,[string[]]$Subsystem,[string[]]$Routes,[string]$Issue,
    [string]$Baseline,[string]$Resume,[switch]$Plan,
    [ValidateRange(1,32)][int]$Parallel=8,[ValidateRange(0,5)][int]$Retry=0,
    [ValidateRange(0,1440)][double]$TimeoutMinutes=30
)
$ErrorActionPreference='Stop'
$runnerCode=0
. "$PSScriptRoot/../development/context.ps1"
. "$PSScriptRoot/select.ps1"
. "$PSScriptRoot/compare.ps1"
if ($Profile -eq 'Static' -and ($Routes -or $Issue -or $Subsystem)) {throw 'Static cannot run routes'}
if ($Profile -eq 'Release' -and $Resume) {throw 'Release requires fresh evidence'}
$selection=@(Get-RoutePlan)
$requested=@($selection | ForEach-Object {$_.Route})
if ($selection) {$selection | Format-Table -AutoSize | Out-Host}
else {'Static checks only'}
if ($Profile -eq 'Release') {
    Write-Warning 'This runs the matrix only. R3 also requires independent numerical, unit, harness, scale, receipt and installer checks.'
}
if ($Plan) {exit 0}
& "$PSScriptRoot/../development/consistency.ps1"
if (!$requested.Count) {exit 0}
$store='build-regression'
function Read-Run($id) {
    if ($id -notmatch '^[0-9a-f]{32}$') {throw 'Expected a run ID printed by check.ps1'}
    $manifest=Get-Content -LiteralPath "$store/$id/manifest.json" -Raw | ConvertFrom-Json
    if ($manifest.Id -ne $id) {throw 'Foreign manifest'}
    $manifest
}
function Read-Attempts($id) {
    $records=@{}
    $file="$store/$id/attempts.jsonl"
    if (Test-Path -LiteralPath $file) {
        foreach ($line in (Get-Content -LiteralPath $file -Encoding UTF8)) {
            $row=$line | ConvertFrom-Json
            if ($row.Run -ne $id -or $matrix -cnotcontains $row.Route) {throw 'Foreign result'}
            $records[$row.Route]=@($records[$row.Route])+@($row) | Where-Object {$_}
        }
    }
    $records
}
if (!$Build) {throw 'Specify -Build or set EVOLVER_GUI_BUILD to the active GUI build tree'}
foreach ($file in "$Build/gui/bin/evolver-gui.exe",$Engine,'fe/cube.fe') {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) {throw "BLOCKED missing $file"}
}
if ($requested -match '^(agent-attach|mcp-capture|research-ui)$' -and !(Test-Path "$Build/gui/bin/evolver-mcp.exe")) {
    throw 'BLOCKED build evolver-mcp alongside the GUI first'
}
if ($requested -match '^cad-' -and !(Test-Path "$Build/gui/bin/evolver-cadimport.exe") -and !(Test-Path bin/evolver-cadimport.exe)) {
    throw 'BLOCKED no CAD helper in build or bin'
}
if ($requested -contains 'qa-pairwise' -and ($env:QA_PAIRWISE_CASES -or $env:QA_PAIRWISE_FAMILIES -or $env:QA_PAIRWISE_LIMIT)) {
    throw 'Remove pairwise filters before running the matrix'
}
$identity=Get-RunIdentity
$previous=@{}
if ($Baseline) {
    $prior=Read-Run $Baseline
    if ($prior.Identity.CompareKey -ne $identity.CompareKey) {throw 'Baseline context differs. Run fresh without -Baseline.'}
    $report=Get-Content -LiteralPath "$store/$Baseline/report.json" -Raw | ConvertFrom-Json
    if ($report.Id -ne $Baseline -or !$report.Stable -or $report.Mixed -or $report.Resume) {throw 'Ineligible baseline'}
    foreach ($row in $report.Results) {
        if ($row.Run -ne $Baseline -or $previous[$row.Route] -or $prior.Requested -cnotcontains $row.Route) {throw 'Foreign, duplicate or unexpected baseline result'}
        if ($row.Digest -ne (Get-FileDigest (Get-EvidenceFile "$store/$Baseline/raw" $row))) {
            throw "Baseline evidence changed for $($row.Route)"
        }
        $previous[$row.Route]=$row
    }
    if ($previous.Count -ne $prior.Requested.Count) {throw 'Missing baseline result'}
    foreach ($name in $requested) {
        if ($previous[$name] -and $prior.Identity.References.$name -ne $identity.References[$name]) {
            Write-Warning "Reference data of $name changed since the baseline. Not compared."
            $previous.Remove($name)
        }
    }
}
$carry=@{}
if ($Resume) {
    $prior=Read-Run $Resume
    if ($prior.Identity.ResumeKey -ne $identity.ResumeKey -or $prior.Resume -or $prior.Baseline -ne $Baseline) {throw 'Resume needs identical inputs and an original run'}
    if (Test-Path "$store/$Resume/report.json") {throw 'Run already finished'}
    $saved=Read-Attempts $Resume
    foreach ($name in $requested) {
        $rows=@($saved[$name])
        if ($rows.Count -eq 1 -and $rows[0].Status -eq 'PASS' -and $rows[0].Complete -and $rows[0].Passed -gt 0 -and
            $rows[0].Digest -match '^[a-f0-9]{64}$' -and
            $rows[0].Digest -eq (Get-FileDigest (Get-EvidenceFile "$store/$Resume/raw" $rows[0]))) {
            $carry[$name]=$rows[0]
        }
    }
}
$id=[guid]::NewGuid().ToString('N')
$dir="$store/$id"
New-Item -ItemType Directory -Path $dir | Out-Null
"Run $id ($dir)"
@{Id=$id;Identity=$identity;Requested=$requested;Resume=$Resume;Baseline=$Baseline;Profile=$Profile;
    Started=[DateTime]::UtcNow.ToString('o')} | ConvertTo-Json -Depth 7 | Set-Content "$dir/manifest.json" -Encoding UTF8
$pending=@($requested | Where-Object {!$carry[$_]})
if ($Baseline) {
    $pending=@($pending | Sort-Object -Property @{Expression={ [double]$previous[$_].Seconds };Descending=$true},
        @{Expression={ [array]::IndexOf($requested,$_) }})
}
$journal="$dir/attempts.jsonl"
# GetNewClosure captures variables, but a caller's script-local functions
# are invisible in its dynamic module when check.ps1 runs via &.
$digestFile=${function:Get-FileDigest}
$evidenceFile=${function:Get-EvidenceFile}
$observer={
    param($attempt)
    $attempt | Add-Member Run $id
    $attempt | Add-Member Digest (& $digestFile (& $evidenceFile "$dir/raw" $attempt))
    $attempt | ConvertTo-Json -Compress -Depth 4 | Add-Content -LiteralPath $journal -Encoding UTF8
}.GetNewClosure()
$clock=[Diagnostics.Stopwatch]::StartNew()
if ($pending) {
    $oldPath=$env:PATH
    $oldModels=$env:EVOLVERPATH
    $oldDirectory=[Environment]::CurrentDirectory
    try {
        $opts=@{Build=$Build;Engine=$Engine;Routes=$pending;Out="$dir/raw";Retry=$Retry;Parallel=$Parallel;
            Summary="$dir/summary.txt";TimeoutMinutes=$TimeoutMinutes;OnResult=$observer}
        & "$validation/regressions.ps1" @opts
        $runnerCode=$LASTEXITCODE
    } finally {
        $env:PATH=$oldPath
        $env:EVOLVERPATH=$oldModels
        [Environment]::CurrentDirectory=$oldDirectory
    }
}
$mixed=$pending.Count -gt 0 -and (Test-MixedRun "$dir/raw")
$stable=!$mixed -and (Get-RunIdentity).ResumeKey -eq $identity.ResumeKey
$attempts=Read-Attempts $id
$results=@(foreach ($name in $requested) {
    if ($carry[$name]) {$row=$carry[$name]}
    else {
        if (!$attempts[$name]) {throw "Missing result $name"}
        $history=@($attempts[$name])
        $row=$history[-1]
        if ($history.Count -gt 1) {
            if ($row.Status -eq 'PASS') {$row.Status='FLAKY'}
            else {
                $row=$history[0]
                $row | Add-Member FirstAttempt $true
            }
        }
        if ($Resume -and $saved[$name] -and $row.Status -eq 'PASS' -and
            @($saved[$name] | Where-Object Status -ne 'PASS').Count) {$row.Status='FLAKY'}
    }
    $change=Compare-RouteResult $row $previous[$name]
    $row | Add-Member Change $change
    if ($previous[$name]) {$row | Add-Member Delta (Get-CheckDelta $row $previous[$name])}
    elseif ($Baseline) {Write-Warning "No baseline route $name"}
    $row
})
@{Id=$id;Results=$results;Stable=$stable;Mixed=$mixed;Resume=$Resume;Seconds=$clock.Elapsed.TotalSeconds} |
    ConvertTo-Json -Depth 6 | Set-Content "$dir/report.json" -Encoding UTF8
$results | Format-Table Route,Status,Change,Passed,Seconds -AutoSize
"Evidence $dir. Reused $($carry.Count) of $($requested.Count)."
if ($mixed) {throw 'The runner did not report one unmixed run. Discard comparison.'}
if (!$stable) {throw 'Inputs changed during validation. Discard comparison.'}
if ($runnerCode -or @($results | Where-Object {$_.Status -ne 'PASS' -or $_.Change -in 'COVERAGE-LOSS','UNCLASSIFIED','INCOMPLETE'}).Count) {exit 1}
if ($Profile -eq 'Release') {Write-Warning 'Release sign-off pending R3 gates'; exit 2}
exit 0
