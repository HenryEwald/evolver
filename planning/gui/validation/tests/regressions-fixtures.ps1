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
function Run($routes,$retry,$out,$engine=$fake){
    # The runner reports refusals on stderr; keep them as text.
    $ErrorActionPreference='Continue'
    $text=& powershell -NoProfile -File $runner -Build $Work -Engine $engine -RouteList $list -Out "$Work/$out" `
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
(@($expect.Keys)+'fx-flaky'+'fx-change-engine'+'fx-other-engine') | Set-Content -Encoding ascii $list

$first=Run @($expect.Keys) 0 'first'
foreach($route in $expect.Keys){
    $line=Line $first $route
    $status,$pattern=$expect[$route]
    Check ($line -and $line -match "^$route $status " -and $line -match $pattern) "$route -> $status ($line)"
}
Check ($first.Exit -eq 1) "a batch with FAIL routes exits 1 (exit $($first.Exit))"
Check ($first.Text -match 'TOTAL 12 routes, 1 PASS, 11 FAIL, 0 FLAKY, retry 0') 'TOTAL counts PASS, FAIL and FLAKY separately'

# Review R1: the run manifest and attempt records bind each result to what ran.
$runLine=($first.Text -split "`r?`n" | Where-Object { $_ -like 'RUN *' } | Select-Object -First 1)
Check ($runLine -match '^RUN (\S+) (run-\S+\.manifest\.txt) sha256-at-end [0-9a-f]{64}$') "the report starts with the run line ($runLine)"
$manifest=Get-Content "$Work/first/$($Matches[2])"
$records=@(Import-Csv -Delimiter "`t" "$Work/first/run-$($Matches[1]).attempts.tsv")
Check (($manifest -match '^tool gui +[0-9a-f]{64} ').Count -eq 1 -and ($manifest -match '^tool engine +[0-9a-f]{64} ').Count -eq 1) 'the manifest hashes the GUI and the engine'
Check (($manifest -match '^head ').Count -eq 1 -and ($manifest -match '^dirty ').Count -eq 1 -and ($manifest -match '^qt runtime ').Count -eq 1) 'the manifest records HEAD, dirty state and the Qt runtime'
Check (($manifest -match '^routes +12 of 15 in the matrix, PARTIAL: fx-pass,').Count -eq 1 -and ($manifest -match '^verdict +PARTIAL').Count -eq 1) 'a filtered run is PARTIAL'
Check ($first.Text -match 'TOTAL .*, PARTIAL, evidence') 'TOTAL marks a filtered run PARTIAL'
Check ($records.Count -eq 12 -and @($records | Where-Object { $_.route -eq 'fx-crash' -and $_.status -eq 'FAIL' -and $_.terminal -eq 'none' -and $_.exit -eq '-1073741819' }).Count -eq 1) "one attempt record per route, with exit and terminal line ($($records.Count))"
Check (@($records | Where-Object { $_.route -eq 'fx-pass' -and $_.passed -eq '2' -and $_.engine -eq $fake }).Count -eq 1) 'an attempt records the engine the child was given'

# A child that reports another engine than the one it was given fails.
$other=Run @('fx-other-engine') 0 'other'
Check ((Line $other 'fx-other-engine') -match '^fx-other-engine FAIL 1/1 .*child resolved another engine') "a child that resolved another engine fails ($(Line $other 'fx-other-engine'))"

# A batch whose engine changes while it runs is MIXED and fails.
Copy-Item $fake "$Work/engine-copy.exe"
$mixed=Run @('fx-change-engine','fx-pass') 0 'mixed' (Resolve-Path "$Work/engine-copy.exe").Path
$mixedRun=($mixed.Text -split "`r?`n" | Where-Object { $_ -like 'RUN *' } | Select-Object -First 1) -split ' '
$mixedManifest=Get-Content "$Work/mixed/$($mixedRun[2])"
Check ($mixed.Exit -eq 1 -and $mixed.Text -match 'TOTAL 2 routes, 2 PASS, 0 FAIL.*MIXED binaries') "a changed engine fails the batch even when every route passes (exit $($mixed.Exit))"
Check (($mixedManifest -match '^MIXED +tool engine changed during the run').Count -eq 1 -and ($mixedManifest -match '^verdict +MIXED').Count -eq 1) 'the manifest names the changed tool and the MIXED verdict'
Check (-not (Test-Path "$Work/first/fx-flaky-no-retry-attempt-2")) 'retry is off by default: no second attempt ran'

$retried=Run @('fx-flaky','fx-pass') 1 'retry'
$line=Line $retried 'fx-flaky'
Check ($line -match '^fx-flaky FLAKY 2/2 .*attempt 2 pass; first: fx-flaky FAIL 1/2') "a pass after a failure is FLAKY ($line)"
Check (Test-Path "$Work/retry/fx-flaky/checks.txt") 'the failed first attempt stays where it ran'
Check ((Get-Content "$Work/retry/fx-flaky/checks.txt") -contains 'FAIL b') 'the kept attempt holds its FAIL line'
Check ((Get-Content "$Work/retry/fx-flaky-attempt-2/checks.txt") -contains 'PASS b') 'the retry ran in its own attempt directory'
Check ((Get-Content "$Work/retry/fx-flaky-attempt-2.argv.txt") -match '^arguments .*--verify-fx-flaky') 'the retry records its command line'
Check ($retried.Exit -eq 0) "FLAKY alone does not fail the batch (exit $($retried.Exit))"
Check ($retried.Text -match '1 FLAKY \(fx-flaky\)') 'TOTAL names the FLAKY route'
$retryRun=($retried.Text -split "`r?`n" | Where-Object { $_ -like 'RUN *' } | Select-Object -First 1) -split ' '
$retryRecords=@(Import-Csv -Delimiter "`t" "$Work/retry/run-$($retryRun[1]).attempts.tsv" | Where-Object { $_.route -eq 'fx-flaky' })
Check ($retryRecords.Count -eq 2 -and $retryRecords[0].attempt -eq '1' -and $retryRecords[0].status -eq 'FAIL' -and $retryRecords[1].attempt -eq '2' -and $retryRecords[1].status -eq 'PASS') 'both attempts of a retried route are recorded with their first result'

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

# Review R0 (FIX-096): output ownership. A stand-in foreign tree takes the
# route's name; the runner must leave its bytes alone and run beside it.
$reuse="$Work/reuse"
New-Item -ItemType Directory -Force "$reuse/fx-pass/nested" | Out-Null
[IO.File]::WriteAllBytes("$reuse/fx-pass/checks.txt",[byte[]](0x46,0x41,0x49,0x4c,0x20,0x6f,0x6c,0x64,0x0a))
[IO.File]::WriteAllBytes("$reuse/fx-pass/nested/sentinel.bin",[byte[]](0..255))
$sentinels={ Get-ChildItem -LiteralPath "$reuse/fx-pass" -Recurse -File | Sort-Object FullName |
    ForEach-Object { "$($_.FullName) $((Get-FileHash -LiteralPath $_.FullName).Hash)" } }
$before=& $sentinels
$one=Run @('fx-pass') 0 'reuse'
$two=Run @('fx-pass','fx-fail') 0 'reuse'
Check (((& $sentinels) -join "`n") -eq ($before -join "`n")) 'a foreign tree with the route name keeps every byte'
Check ((Line $one 'fx-pass') -match ' dir fx-pass-2$' -and (Get-Content "$reuse/fx-pass-2/checks.txt") -contains 'PASS b') "first invocation runs beside it ($(Line $one 'fx-pass'))"
Check ((Line $two 'fx-pass') -match ' dir fx-pass-3$' -and (Test-Path "$reuse/fx-pass-2/checks.txt")) "second invocation keeps the first and runs in a new directory ($(Line $two 'fx-pass'))"
Check ((Test-Path "$reuse/fx-fail/checks.txt") -and -not (Test-Path "$reuse/fx-fail-2")) 'a free route name is used as is'
$failedAttempt=Run @('fx-fail') 1 'reuse'
Check ((Test-Path "$reuse/fx-fail/checks.txt") -and (Test-Path "$reuse/fx-fail-2/checks.txt") -and (Test-Path "$reuse/fx-fail-2-attempt-2/checks.txt")) 'a failed retry keeps both attempts and the earlier run'

# Spaces and a non-ASCII letter in Out reach the child as one argument.
$spaced="$Work/out with space $([char]0xE9)"
$space=Run @('fx-pass') 0 ($spaced.Substring($Work.Length+1))
Check ((Line $space 'fx-pass') -match '^fx-pass PASS 2/2 ' -and (Test-Path -LiteralPath "$spaced/fx-pass/checks.txt")) "an Out with spaces and non-ASCII works ($(Line $space 'fx-pass'))"
$argvText=Get-Content -LiteralPath "$spaced/fx-pass.argv.txt" -Encoding UTF8
Check (($argvText -match '^arguments .*"[^"]*out with space ').Count -eq 1) 'the recorded command line quotes the spaced directory'

# A junction inside the repository is refused before any route starts.
$target=New-Item -ItemType Directory -Force "$Work/junction-target"
cmd /c mklink /J "$((Resolve-Path $Work).Path)\linked" "$($target.FullName)" | Out-Null
$linked=Run @('fx-pass') 0 'linked/out'
Check ($linked.Exit -ne 0 -and $linked.Text -match 'link or junction' -and -not (Get-ChildItem -LiteralPath $target.FullName -Recurse)) 'an Out under a junction is refused and nothing is written through it'
cmd /c rmdir "$((Resolve-Path $Work).Path)\linked" | Out-Null

# Review R1 step 3: the receipt joins each summary to its run manifest.
$receipt=Join-Path $here '../release-receipt.ps1'
$passList="$Work/pass-routes.txt"; 'fx-pass' | Set-Content -Encoding ascii $passList
function Summarize($out,$summary,$engine=$fake){
    $ErrorActionPreference='Continue'
    New-Item -ItemType Directory -Force (Split-Path -Parent $summary) | Out-Null
    & powershell -NoProfile -File $runner -Build $Work -Engine $engine -RouteList $passList -Out "$Work/$out" -Summary $summary 2>&1 | Out-Null
}
function Receipt($summaries,$engine=$fake){
    $ErrorActionPreference='Continue'
    (& powershell -NoProfile -File $receipt -Build $Work -Engine $engine -Summary ($summaries -join ',') -Out "$Work/receipt.txt" 2>&1 | Out-String)
}
Summarize 'receipt-a' "$Work/build-a/summary.txt"
Summarize 'receipt-b' "$Work/build-b/summary.txt"
$good=Receipt @("$Work/build-a/summary.txt")
Check ($good -match 'release evidence +complete' -and $good -match 'verdict complete') 'a complete run of the candidate gives complete release evidence'
$foreign=Receipt @("$Work/build-a/summary.txt") (Resolve-Path "$Work/engine-copy.exe").Path
Check ($foreign -match 'flag +run \S+ used a foreign engine' -and $foreign -match 'release evidence +incomplete') 'a run of another engine is foreign'
$mixedSummary="$Work/mixed-summary.txt"; ($mixed.Text -split "`r?`n") | Set-Content -Encoding utf8 $mixedSummary
$mixedReceipt=Receipt @($mixedSummary)
Check ($mixedReceipt -match 'flag +run \S+ is MIXED' -and $mixedReceipt -match 'release evidence +incomplete') 'a synthetic mixed batch cannot give complete release evidence'
$missing=Receipt @("$Work/build-a/summary.txt","$Work/no-such-summary.txt")
Check ($missing -match 'flag +missing summary' -and $missing -match 'release evidence +incomplete') 'a missing summary is flagged'
$twice=Receipt @("$Work/build-a/summary.txt","$Work/build-a/summary.txt")
Check ($twice -match 'flag +run \S+ given twice') 'the same run given twice is flagged'
$same=Receipt @("$Work/build-a/summary.txt","$Work/build-b/summary.txt")
Check ($same -match 'flag +route fx-pass reported twice' -and $same -notmatch 'given twice') 'identical summary names from two runs are two runs, and their shared route is flagged'
$old="$Work/old-summary.txt"; (Get-Content "$Work/build-a/summary.txt" | Where-Object { $_ -notlike 'RUN *' }) | Set-Content -Encoding utf8 $old
$oldReceipt=Receipt @($old)
Check ($oldReceipt -match 'no RUN line: not joined' -and $oldReceipt -match 'release evidence +incomplete') 'a summary without a run record is not joined'
$firstSummary="$Work/first-summary.txt"; ($first.Text -split "`r?`n") | Set-Content -Encoding utf8 $firstSummary
$filtered=Receipt @($firstSummary)
Check ($filtered -match 'flag +run \S+ is PARTIAL' -and $filtered -match 'flag +route fx-fail FAIL') 'a filtered run and its failed routes are flagged'
$manifestFile=Get-ChildItem "$Work/receipt-a" -Filter 'run-*.manifest.txt' | Select-Object -First 1
Add-Content -LiteralPath $manifestFile.FullName 'verdict          complete'
$altered=Receipt @("$Work/build-a/summary.txt")
Check ($altered -match 'manifest changed since the run') 'a manifest edited after the run is refused'

"RESULT $(if($script:failed){'FAIL'}else{'PASS'})"
if($script:failed){ exit 1 }
