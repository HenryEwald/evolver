param([Parameter(Mandatory)][string]$Directory, [Parameter(Mandatory)][string]$Gui, [string]$Engine)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$profile = Join-Path $Directory 'profile'
$checks = Join-Path $Directory 'checks.txt'
$script:passed = $true
function Check([bool]$condition, [string]$description) {
    if ($condition) { Add-Content -LiteralPath $checks "PASS $description" }
    else { Add-Content -LiteralPath $checks "FAIL $description"; $script:passed = $false }
}
# The WindowsApps python is the Store installer alias, not an interpreter.
$python = Get-Command -CommandType Application python -All -ErrorAction SilentlyContinue |
    Where-Object { $_.Source -notmatch '\\WindowsApps\\' } | Select-Object -First 1
$python = if ($python) { $python.Source } else { Join-Path $root 'build-mcp-gui/mcp-sdk-venv/Scripts/python.exe' }
# FIX-489: the engine and the MCP relay under test. <checkout>/bin may hold
# neither, or an older build; then no MCP call is made and nothing crashes.
if (!$Engine) { $Engine = Join-Path $root 'bin/evolver-engine.exe' }
$relay = Join-Path (Split-Path $Gui) 'evolver-mcp.exe'
Check ((Test-Path -LiteralPath $Engine) -and (Test-Path -LiteralPath $relay)) "engine $Engine and MCP relay $relay exist"
$env:EVOLVER_TEST_MCP = $relay
$options = @{
    Profile=$profile; Gui=$Gui; Runs=1; Tester=$python; OffDesktop=$true
    TesterArgs=@((Join-Path $PSScriptRoot 'testmode_tester.py'))
    GuiArgs=@('--verify-crash-capture',$Directory,'--engine',$Engine,
              '--model',(Join-Path $root 'fe/cube.fe'))
}
& (Join-Path $root 'scripts/testloop.ps1') @options
Check ($LASTEXITCODE -ne 0) 'testloop observes the nonzero GUI exit'
$report = Get-ChildItem -LiteralPath (Join-Path $profile 'crash') -Directory -ErrorAction SilentlyContinue |
    Select-Object -First 1
Check ([bool]$report) 'test profile has crash evidence'
if ($report) {
    $dump = Join-Path $report.FullName 'crash.dmp'
    $metadata = Get-Content -LiteralPath (Join-Path $report.FullName 'crash.json') -Raw | ConvertFrom-Json
    $calls = @(Get-Content -LiteralPath (Join-Path $report.FullName 'calls.json') -Raw | ConvertFrom-Json)
    Check ($metadata.dump_written -and $metadata.exception_code -eq '0xc0000005' -and
           (Get-Item -LiteralPath $dump).Length -gt 0) 'native dump records exception 0xc0000005'
    Check ($calls.Count -eq 1 -and $calls[0].tool -eq 'ui_snapshot' -and $calls[0].arguments.limit -eq 20 -and
           $calls[0].outcome -eq 'done') 'calls.json includes the exact completed MCP call'
}
$ledger = @(Get-ChildItem -LiteralPath (Join-Path $profile 'ledger') -Filter 'testloop-*.md' -ErrorAction SilentlyContinue)
$recorded = $ledger.Count -eq 1 -and (Get-Content -LiteralPath $ledger[0].FullName -Raw) -match 'Exception 0xc0000005'
Check $recorded 'watchdog records the crash in the test ledger'
if ($script:passed) { Add-Content -LiteralPath $checks 'RESULT PASS'; exit 0 }
Add-Content -LiteralPath $checks 'RESULT FAIL'
exit 1
