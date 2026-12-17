# Exercise the wrapper using the existing runner fixture. No real GUI starts.
$ErrorActionPreference='Stop'
$store='build-regression'
$build="$store/test-$([guid]::NewGuid().ToString('N'))"
$bin=New-Item -ItemType Directory -Path "$build/gui/bin" -Force
$source=Get-Content planning/gui/validation/tests/fake-route.c -Raw
$source.Replace('"fx-pass"','"state"').Replace('"fx-fail"','"startup-failure"').Replace('"fx-flaky"','"geometry"') |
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
    ($log -match '^Run ')[0].Split(' ')[1]
}
# The standard shell route uses --verify. The fixture deliberately exits 2.
# Also exercise the documented interactive invocation in script scope.
& "$PSScriptRoot/check.ps1" -Build $build -Engine $exe -Routes state
if ($LASTEXITCODE) {throw 'In-session route observation failed'}
'PASS in-session observation'
$first=Invoke-SampleRun 1 'INCOMPLETE' @()
$null=Invoke-SampleRun 1 'KNOWN-FAILURE' @('-Baseline',$first)
$null=Invoke-SampleRun 1 'FLAKY' @('-Routes','geometry','-Retry','1')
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
