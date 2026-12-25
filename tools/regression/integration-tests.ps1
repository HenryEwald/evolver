# Exercise the wrapper using the existing runner fixture. No real GUI starts.
# The two parts use separate builds and run side by side unless one is named.
param([ValidateSet('','evidence','resume')][string]$Part='')
$ErrorActionPreference='Stop'
if (!$Part) {
    $jobs=foreach ($name in 'evidence','resume') {
        $log="build-regression/integration-$name-$([guid]::NewGuid().ToString('N')).log"
        New-Item -ItemType Directory -Path build-regression -Force | Out-Null
        $process=Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput $log -RedirectStandardError "$log.err" `
            -ArgumentList "-NoProfile -File `"$PSCommandPath`" -Part $name"
        $null=$process.Handle
        [pscustomobject]@{Name=$name;Log=$log;Process=$process}
    }
    $bad=0
    foreach ($job in $jobs) {
        $job.Process.WaitForExit()
        "Part $($job.Name) exit $($job.Process.ExitCode)"
        Get-Content -LiteralPath $job.Log,"$($job.Log).err"
        if ($job.Process.ExitCode) {$bad++}
    }
    exit [int]($bad -gt 0)
}
$store='build-regression'
$build="$store/test-$([guid]::NewGuid().ToString('N'))"
$bin=New-Item -ItemType Directory -Path "$build/gui/bin" -Force
$source=Get-Content planning/gui/validation/tests/fake-route.c -Raw
$source.Replace('"fx-pass"','"state"').Replace('"fx-fail"','"startup-failure"').Replace('"fx-flaky"','"geometry"').Replace('"fx-change-unit"','"selection"') |
    Set-Content "$build/fixture.c" -Encoding ascii
$exe="$bin/evolver-gui.exe"
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;'+$env:PATH
& gcc.exe -o $exe "$build/fixture.c"
if ($LASTEXITCODE) {throw 'Fixture compilation failed'}
function Invoke-SampleRun($expected,$pattern,[string[]]$options) {
    $ErrorActionPreference='Continue'
    $log=& powershell -NoProfile -File "$PSScriptRoot/check.ps1" -Build $build -Engine $exe -Profile Smoke @options 2>&1
    if ($LASTEXITCODE -ne $expected -or !(($log -join ' ') -match $pattern)) {throw "Expected $expected $pattern. Got $log"}
    Write-Host "PASS $pattern"
    $started=@($log -match '^Run ')
    if ($started) {$started[0].Split(' ')[1]}
}
Set-Content "$bin/evolver-gui-unit.exe" 'unit' -Encoding ascii
if ($Part -eq 'evidence') {
    function Assert-Evidence($Condition,$Name) {
        if (!$Condition) {throw "Failed: $Name"}
        "PASS $Name"
    }
    function Get-Evidence($run,$directory) {(Get-FileHash -LiteralPath "$store/$run/raw/$directory/checks.txt" -Algorithm SHA256).Hash}
    $flaky=Invoke-SampleRun 1 'FLAKY' @('-Routes','geometry','-Retry','1')
    # FIX-308: the journal and the report carry the digest of each attempt.
    $rows=@(Get-Content "$store/$flaky/attempts.jsonl" -Encoding UTF8 | ForEach-Object {$_ | ConvertFrom-Json} | Where-Object Route -eq 'geometry')
    $one=Get-Evidence $flaky 'geometry'
    $two=Get-Evidence $flaky 'geometry-attempt-2'
    Assert-Evidence ($one -ne $two -and $rows.Count -eq 2 -and $rows[0].Digest -eq $one -and $rows[1].Digest -eq $two) 'journal binds each attempt'
    $row=(Get-Content "$store/$flaky/report.json" -Raw -Encoding UTF8 | ConvertFrom-Json).Results | Where-Object Route -eq 'geometry'
    Assert-Evidence ($row.Status -eq 'FLAKY' -and $row.Digest -eq $two) 'report binds the passing attempt'
    # FIX-309: a baseline whose route failed every attempt.
    $failed=Invoke-SampleRun 1 'UNCLASSIFIED' @('-Retry','1')
    $null=Invoke-SampleRun 1 'KNOWN-FAILURE' @('-Retry','1','-Baseline',$failed)
    # FIX-310: a route whose reference data changed is run but not compared.
    $manifest=Get-Content "$store/$failed/manifest.json" -Raw -Encoding UTF8 | ConvertFrom-Json
    $manifest.Identity.References | Add-Member 'startup-failure' 'other'
    $manifest | ConvertTo-Json -Depth 7 | Set-Content "$store/$failed/manifest.json" -Encoding UTF8
    $null=Invoke-SampleRun 1 'Reference data of startup-failure changed.*startup-failure +FAIL +UNCLASSIFIED' @('-Retry','1','-Baseline',$failed)
    Add-Content "$store/$failed/raw/startup-failure/checks.txt" 'modified'
    $null=Invoke-SampleRun 1 'Baseline evidence changed for startup-failure' @('-Retry','1','-Baseline',$failed)
    # FIX-312: the selection stand-in changes the unit executable during the run.
    $mixed=Invoke-SampleRun 1 'Discard comparison' @('-Routes','selection')
    $report=Get-Content "$store/$mixed/report.json" -Raw -Encoding UTF8 | ConvertFrom-Json
    Assert-Evidence ($report.Mixed -and !$report.Stable) 'mixed run is not stable'
    $null=Invoke-SampleRun 1 'Ineligible baseline' @('-Routes','selection','-Baseline',$mixed)
    exit 0
}
# The standard shell route uses --verify. The fixture deliberately exits 2.
# Also exercise the documented interactive invocation in script scope.
& "$PSScriptRoot/check.ps1" -Build $build -Engine $exe -Routes state
if ($LASTEXITCODE) {throw 'In-session route observation failed'}
'PASS in-session observation'
$first=Invoke-SampleRun 1 'INCOMPLETE' @()
$null=Invoke-SampleRun 1 'KNOWN-FAILURE' @('-Baseline',$first)
# Model a process interruption after the first successful observation by
# copying that record into a new fixture directory. Preserve the original.
$partial=[guid]::NewGuid().ToString('N')
$dest="$store/$partial"
New-Item -ItemType Directory -Path "$dest/raw/state" -Force | Out-Null
Copy-Item -LiteralPath "$store/$first/raw/state/checks.txt" -Destination "$dest/raw/state"
foreach ($file in 'manifest.json','attempts.jsonl') {
    $rows=Get-Content "$store/$first/$file" -Encoding UTF8
    if ($file -eq 'attempts.jsonl') {$rows=$rows -match '"Route":"state"'}
    $rows -replace $first,$partial | Set-Content "$dest/$file" -Encoding UTF8
}
$null=Invoke-SampleRun 1 'Reused 1 of 3' @('-Resume',$partial)
Add-Content "$dest/raw/state/checks.txt" 'modified'
$null=Invoke-SampleRun 1 'Reused 0 of 3' @('-Resume',$partial)
$ErrorActionPreference='Continue'
$log=& powershell -NoProfile -File "$PSScriptRoot/check.ps1" -Build $build -Engine $exe -Profile Smoke -Parallel 1 -Resume $partial 2>&1
if (!$LASTEXITCODE -or ($log -join ' ') -notmatch 'Resume needs identical inputs') {throw "Expected mismatch refusal. Got $log"}
'PASS mismatched settings refused'
