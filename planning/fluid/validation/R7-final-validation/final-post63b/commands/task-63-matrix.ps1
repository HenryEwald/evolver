$ErrorActionPreference='Stop'
$taskDir='planning/fluid/validation/R7-final-validation/final-post63b'
$taskBase=($env:PATH -split ';' | Where-Object {$_ -and $_ -notmatch '(?i)TDM-GCC|C:\\Qt\\|mingw|gcc'}) -join ';'
$env:PATH='C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;'+$taskBase
$env:QT_SCALE_FACTOR='1'
$all=@(Get-Content planning/gui/validation/regression-routes.txt | Where-Object {$_ -and -not $_.StartsWith('#')})
$focus=@(Get-Content .sdd/redesign/r7-focus-route-scan.txt | ForEach-Object {($_ -split ' : ')[0]})
$other=@($all | Where-Object {$focus -notcontains $_})
if($all.Count -ne 113 -or $focus.Count -ne 27 -or $other.Count -ne 86 -or @($focus | Where-Object {$all -notcontains $_}).Count -or @($all | Sort-Object -Unique).Count -ne 113){throw 'matrix partition mismatch'}
$focus | Set-Content "$taskDir/focus-routes.txt"
$other | Set-Content "$taskDir/other-routes.txt"
$all | Set-Content "$taskDir/all-routes.txt"
@{inventory=113; focus=27; complement=86; uniqueUnion=113; intersection=0; exhaustive=$true; requestedScale=1; expectedDpr=1.5} | ConvertTo-Json | Set-Content "$taskDir/partition.json"
& powershell -NoProfile -ExecutionPolicy Bypass -Command '& planning/gui/validation/regressions.ps1 -Build build-21-gui -Parallel 1 -Retry 0 -Engine build-native/bin/evolver-engine.exe -Routes (Get-Content planning/fluid/validation/R7-final-validation/final-post63b/focus-routes.txt) -Out build-21-gui/r7-final-focus-post63b -Summary planning/fluid/validation/R7-final-validation/final-post63b/focus-summary.txt' *> "$taskDir/focus-run.txt"
$taskExit=$LASTEXITCODE
"exit=$taskExit" | Set-Content "$taskDir/focus-exit.txt"
Get-Content "$taskDir/focus-summary.txt"
if($taskExit -ne 0){exit $taskExit}
& powershell -NoProfile -ExecutionPolicy Bypass -Command '& planning/gui/validation/regressions.ps1 -Build build-21-gui -Parallel 4 -Retry 0 -Engine build-native/bin/evolver-engine.exe -Routes (Get-Content planning/fluid/validation/R7-final-validation/final-post63b/other-routes.txt) -Out build-21-gui/r7-final-other-post63b -Summary planning/fluid/validation/R7-final-validation/final-post63b/other-summary.txt' *> "$taskDir/other-run.txt"
$taskExit=$LASTEXITCODE
"exit=$taskExit" | Set-Content "$taskDir/other-exit.txt"
Get-Content "$taskDir/other-summary.txt"
exit $taskExit
