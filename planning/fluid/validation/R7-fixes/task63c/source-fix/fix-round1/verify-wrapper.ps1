param([ValidateSet('before','after')][string]$State)
$ErrorActionPreference='Stop'
Set-Location -LiteralPath 'C:\Users\Henry\Documents\evolver'
$root='planning/fluid/validation/R7-fixes/task63c/source-fix/fix-round1'
$wrapperPath='planning/fluid/validation/R7-fixes/task63c/source-fix/commands/gates.ps1'
$wrapper=[IO.File]::ReadAllText((Resolve-Path -LiteralPath $wrapperPath).Path)
$rows=@()
foreach($outcome in @('failure','success')){
    $case="$root/$State-$outcome"
    if(Test-Path -LiteralPath $case){ throw 'Control attempt must be fresh' }
    New-Item -ItemType Directory -Path $case | Out-Null
    $fixture=(Resolve-Path -LiteralPath "$root/controls/runner-$outcome.ps1").Path
    $call='& planning/gui/validation/regressions.ps1'
    if(-not $wrapper.Contains($call)){ throw 'Exact runner invocation mismatch' }
    $controlled=$wrapper.Replace($call,"& '$fixture'")
    $controlled=$controlled.Replace('$evidence=''planning/fluid/validation/R7-fixes/task63c/source-fix''',('$evidence='''+$case+''''))
    $controlled=$controlled.Replace('$ErrorActionPreference=''Stop''',('$global:LASTEXITCODE=75'+"`r`n"+'$ErrorActionPreference=''Stop'''))
    [IO.File]::WriteAllText((Join-Path (Get-Location).Path "$case/gates-controlled.ps1"),$controlled,(New-Object Text.UTF8Encoding($false)))
    $arguments=@('-NoProfile','-ExecutionPolicy','Bypass','-File',"$case/gates-controlled.ps1",'-Phase','serial')
    $process=Start-Process -PassThru -WindowStyle Hidden -FilePath 'powershell.exe' -ArgumentList $arguments -RedirectStandardOutput "$case/stdout.txt" -RedirectStandardError "$case/stderr.txt"
    $handle=$process.Handle
    $completed=$process.WaitForExit(15000)
    $runnerExpected=if($outcome -eq 'failure'){1}else{0}
    $expected=if($State -eq 'before'){0}else{$runnerExpected}
    $actual=$process.ExitCode
    $rows+=[pscustomobject]@{ State=$State; Outcome=$outcome; RunnerExpectedExit=$runnerExpected; ExpectedControlObservation=$expected; ActualWrapperExit=$actual; Completed=$completed; MatchesControlExpectation=($completed -and $actual -eq $expected); PropagatesRunner=($completed -and $actual -eq $runnerExpected); SeedLASTEXITCODE=75; Arguments=$arguments; SourceWrapperSHA256=(Get-FileHash -Algorithm SHA256 -LiteralPath $wrapperPath).Hash; FixtureSHA256=(Get-FileHash -Algorithm SHA256 -LiteralPath $fixture).Hash }
    if(-not $completed -or $actual -ne $expected){ throw "Unexpected control result: $State-$outcome exit=$actual" }
}
$rows | ConvertTo-Json -Depth 4 | Set-Content -Encoding utf8 "$root/$State-results.json"
exit 0
