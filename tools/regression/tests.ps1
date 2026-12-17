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
Assert-Check ((Get-TextDigest 'one') -ne (Get-TextDigest 'two')) 'input digest'
