# Deterministic unit checks, no GUI or engine.
$ErrorActionPreference='Stop'
. "$PSScriptRoot/../development/context.ps1"
. "$PSScriptRoot/select.ps1"
. "$PSScriptRoot/compare.ps1"
function Assert-Check($Condition,$Name) {
    if (!$Condition) {throw "Failed: $Name"}
    "PASS $Name"
}
function Get-Sample($status,[string[]]$lines,$passed=5,$complete=$true) {
    [pscustomobject]@{Status=$status;Failures=$lines;Passed=$passed;Complete=$complete;ExitCode=[int]($status -eq 'FAIL')}
}
$clean=Get-Sample PASS @() 6
$bad=Get-Sample FAIL @('FAIL a')
$more=Get-Sample FAIL @('FAIL b','FAIL a')
Assert-Check ((Compare-RouteResult $clean $null) -eq 'PASS') 'first clean run'
Assert-Check ((Compare-RouteResult $bad $null) -eq 'UNCLASSIFIED') 'no baseline'
Assert-Check ((Compare-RouteResult $bad $clean) -eq 'NEW-FAILURE') 'new failure'
Assert-Check ((Compare-RouteResult $clean $bad) -eq 'FIXED-CANDIDATE') 'correction requires review'
Assert-Check ((Compare-RouteResult $bad $bad) -eq 'KNOWN-FAILURE') 'identical failed check'
Assert-Check ((Compare-RouteResult $more $bad) -eq 'WORSENED') 'additional failed check'
Assert-Check ((Compare-RouteResult (Get-Sample FAIL @('FAIL A')) $bad) -eq 'WORSENED') 'case-sensitive replacement'
Assert-Check ((Compare-RouteResult (Get-Sample FAIL @('FAIL a','FAIL a')) $bad) -eq 'WORSENED') 'duplicate counts'
Assert-Check ((Compare-RouteResult (Get-Sample FAIL @('FAIL a') 6) $more) -eq 'IMPROVED-STILL-FAILING') 'partial improvement'
Assert-Check ((Compare-RouteResult (Get-Sample PASS @() 2) $clean) -eq 'COVERAGE-LOSS') 'missing checks'
Assert-Check ((Compare-RouteResult (Get-Sample FAIL @() 1 $false) $clean) -eq 'INCOMPLETE') 'missing terminal'
Assert-Check ((Compare-RouteResult (Get-Sample FLAKY @()) $clean) -eq 'FLAKY') 'retry never green'
$Profile='Auto'
$Files='gui/modelhistory.cpp'
Assert-Check ((Get-RoutePlan).Route -contains 'model-history') 'history'
$Files='gui/verify_evolution.cpp'
Assert-Check ((Get-RoutePlan).Route -contains 'evolution') 'direct route'
$Files='gui/new.cpp'
Assert-Check ((Get-RoutePlan -WarningAction SilentlyContinue).Route -contains 'workflow') 'unmapped expands scope'
$Files='gui/shell.h'
Assert-Check ((Get-RoutePlan).Route -contains 'state') 'shared header'
# FIX-311: reference data that a route reads, against generated evidence.
$rules='planning/gui/validation/21v-selectors/engine-rules.txt'
$Files=$rules
Assert-Check ((@(Get-RoutePlan).Route -join ' ') -eq 'ide-port-selectors') 'reference data selects its route'
$Files='planning/gui/validation/21ac-parallel/source-only-audit.csv'
$plan=@(Get-RoutePlan).Route
Assert-Check (!(Compare-Object $plan 'ide-port-geometry-calls','ide-port-runtime-commands','ide-port-transform-definitions')) 'every reader of shared reference data'
$Files='planning/gui/validation/se-fit-export/fixtures/sequence/new.dmp'
Assert-Check ((Get-RoutePlan).Route -contains 'sequence') 'file in a reference directory'
$Files='planning/gui/validation/fix-ledger/early-fixes/checks.txt'
Assert-Check (@(Get-RoutePlan).Count -eq 0) 'generated evidence selects nothing'
$Files='README.md'
Assert-Check (@(Get-RoutePlan).Count -eq 0) 'documentation only'
$Issue='FIX-101'
Assert-Check ((Get-RoutePlan).Route -contains 'settings') 'issue mapping'
$Issue=$null
$Profile='Full'
Assert-Check (@(Get-RoutePlan).Count -eq $matrix.Count) 'matrix coverage'
$Routes='not-a-route'
$refused=$false
try {Get-RoutePlan | Out-Null} catch {$refused=$true}
Assert-Check $refused 'unknown route rejected'
$entries=@(Get-DevelopmentIssues)
Assert-Check (!@($entries | Where-Object State -eq 'Missing').Count) 'ledger status present'
# FIX-310: the reference data of the selected routes belongs to the identity.
$before=Get-ReferenceDigests @('ide-port-selectors','state') @{$rules='1';'fe/cube.fe'='1'}
$after=Get-ReferenceDigests @('ide-port-selectors','state') @{$rules='2';'fe/cube.fe'='1'}
Assert-Check ($before['ide-port-selectors'] -and $before['ide-port-selectors'] -ne $after['ide-port-selectors']) 'reference data changes its route'
Assert-Check (!$before.Contains('state')) 'route without reference data'
Assert-Check (@(Get-ReferenceDigests @('state') @{$rules='1'}).Keys.Count -eq 0) 'reference data of other routes'
$Build='tools';$Engine='none';$requested=@('ide-port-selectors')
$identity=Get-RunIdentity
Assert-Check ($identity.References['ide-port-selectors'] -and $identity.Binaries.Contains('tools/gui/bin/evolver-gui-unit.exe')) 'identity covers reference data and unit executable'
# FIX-308, FIX-309: each attempt names its own directory.
Assert-Check ((Get-EvidenceFile raw ([pscustomobject]@{Route='a';Attempt=1;Directory='a'})) -eq 'raw/a/checks.txt') 'first attempt evidence'
Assert-Check ((Get-EvidenceFile raw ([pscustomobject]@{Route='a';Attempt=2;Directory='a-attempt-2'})) -eq 'raw/a-attempt-2/checks.txt') 'retry evidence'
foreach ($row in @{Route='a';Attempt=2;Directory='a'},@{Route='a';Attempt=1;Directory='../a'},@{Route='a'}) {
    $refused=$false
    try {Get-EvidenceFile raw ([pscustomobject]$row) | Out-Null} catch {$refused=$true}
    Assert-Check $refused 'foreign evidence directory'
}
# FIX-312: only the runner can say that its binaries stayed the same.
$raw="build-regression/unit-$([guid]::NewGuid().ToString('N'))"
New-Item -ItemType Directory -Path $raw | Out-Null
foreach ($case in @('complete',$false),@('PARTIAL: diagnostic run',$false),@('MIXED: not a release run',$true),@('',$true)) {
    $line=if ($case[0]) {"verdict          $($case[0])"} else {'finished'}
    Set-Content "$raw/run-1.manifest.txt" 'run 1',$line -Encoding UTF8
    Assert-Check ((Test-MixedRun $raw) -eq $case[1]) "runner verdict '$($case[0])'"
}
Remove-Item -LiteralPath $raw -Recurse
Assert-Check (Test-MixedRun $raw) 'missing runner manifest'
Assert-Check ((Get-TextDigest 'one') -ne (Get-TextDigest 'two')) 'input digest'
