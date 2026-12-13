# Fixtures for regressions.ps1 status rules (architecture review R1).
#
# Builds fake-route.c as a stand-in evolver-gui.exe and runs the real runner
# against route names that produce missing, empty, note-only, partial,
# failed, timed-out, crashed and retried output. Prints one PASS/FAIL line
# per expectation and exits 1 on any FAIL. No engine or window is started.
#
# Usage (PowerShell, repository root):
#   powershell -NoProfile -File planning/gui/validation/tests/regressions-fixtures.ps1 [-Work build-runner-fixtures]
param([string]$Work='build-runner-fixtures')
$ErrorActionPreference='Stop'
$here=Split-Path -Parent $MyInvocation.MyCommand.Path
$runner=Join-Path $here '../regressions.ps1'
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;'+$env:PATH
if(Test-Path $Work){ Remove-Item -Recurse -Force $Work }
$bin=New-Item -ItemType Directory -Force "$Work/gui/bin"
& gcc -O1 -o "$bin/evolver-gui.exe" (Join-Path $here 'fake-route.c')
if($LASTEXITCODE){ throw 'fake-route.c did not build' }
$fake=(Resolve-Path "$bin/evolver-gui.exe").Path
$list="$Work/routes.txt"
$script:failed=0
function Check($ok,$what){ if($ok){"PASS $what"}else{"FAIL $what"; $script:failed++} }
function Run($routes,$retry,$out){
    # The runner reports refusals on stderr; keep them as text.
    $ErrorActionPreference='Continue'
    $text=& powershell -NoProfile -File $runner -Build $Work -Engine $fake -RouteList $list -Out "$Work/$out" `
        -Routes ($routes -join ',') -Retry $retry -Parallel 4 -TimeoutMinutes 0.05 2>&1 | Out-String
    [pscustomobject]@{ Text=$text; Exit=$LASTEXITCODE }
}
function Line($result,$route){ ($result.Text -split "`r?`n" | Where-Object { $_ -like "$route *" } | Select-Object -First 1) }

$expect=[ordered]@{
    'fx-pass'             = 'PASS','^fx-pass PASS 2/2 '
    'fx-missing'          = 'FAIL','no checks\.txt'
    'fx-empty'            = 'FAIL','empty checks\.txt'
    'fx-notes'            = 'FAIL','no PASS or FAIL lines'
    'fx-partial'          = 'FAIL','no terminal line \(exit 0\)'
    'fx-fail'             = 'FAIL','^fx-fail FAIL 1/2 .*exit 1'
    'fx-verdict-fail'     = 'FAIL','RESULT FAIL without a FAIL line'
    'fx-two-exits'        = 'FAIL','more than one ROUTE-EXIT line'
    'fx-timeout'          = 'FAIL','timeout after 0\.05 min, killed'
    'fx-crash-after-pass' = 'FAIL','crashed after checks: ROUTE-EXIT 0, process exit -1073741819'
    'fx-crash'            = 'FAIL','no terminal line \(exit -1073741819\)'
    'fx-flaky-no-retry'   = 'FAIL','^fx-flaky-no-retry FAIL 1/2 '
}
(@($expect.Keys)+'fx-flaky') | Set-Content -Encoding ascii $list

$first=Run @($expect.Keys) 0 'first'
foreach($route in $expect.Keys){
    $line=Line $first $route
    $status,$pattern=$expect[$route]
    Check ($line -and $line -match "^$route $status " -and $line -match $pattern) "$route -> $status ($line)"
}
Check ($first.Exit -eq 1) "a batch with FAIL routes exits 1 (exit $($first.Exit))"
Check ($first.Text -match 'TOTAL 12 routes, 1 PASS, 11 FAIL, 0 FLAKY, retry 0') 'TOTAL counts PASS, FAIL and FLAKY separately'
Check (-not (Test-Path "$Work/first/fx-flaky-no-retry-attempt-1")) 'retry is off by default: no second attempt ran'

$retried=Run @('fx-flaky','fx-pass') 1 'retry'
$line=Line $retried 'fx-flaky'
Check ($line -match '^fx-flaky FLAKY 2/2 .*attempt 2 pass; first: fx-flaky FAIL 1/2') "a pass after a failure is FLAKY ($line)"
Check (Test-Path "$Work/retry/fx-flaky-attempt-1/checks.txt") 'the failed first attempt is kept'
Check ((Get-Content "$Work/retry/fx-flaky-attempt-1/checks.txt") -contains 'FAIL b') 'the kept attempt holds its FAIL line'
Check ($retried.Exit -eq 0) "FLAKY alone does not fail the batch (exit $($retried.Exit))"
Check ($retried.Text -match '1 FLAKY \(fx-flaky\)') 'TOTAL names the FLAKY route'

# Use the stand-in build as a workspace with no fe/ directory.
$runnerPath=(Resolve-Path $runner).Path
Push-Location $Work
try {
    $ErrorActionPreference='Continue'
    $missing=& powershell -NoProfile -File $runnerPath -Build . -Engine $fake -Routes mesh 2>&1 | Out-String
    Check ($LASTEXITCODE -ne 0 -and $missing -match 'Missing fixture fe/cube.fe for mesh') 'missing cube refused before launch'
} finally {
    $ErrorActionPreference='Stop'
    Pop-Location
}

$unknown=Run @('fx-pass','no-such-route') 0 'unknown'
Check ($unknown.Exit -ne 0 -and $unknown.Text -match 'unknown route\(s\): no-such-route') 'an unknown route is refused before any run'
$twice=Run @('fx-pass','fx-pass') 0 'twice'
Check ($twice.Exit -ne 0 -and $twice.Text -match 'requested twice: fx-pass') 'a route requested twice is refused'

"RESULT $(if($script:failed){'FAIL'}else{'PASS'})"
if($script:failed){ exit 1 }
