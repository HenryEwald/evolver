param([Parameter(Mandatory)][string]$Directory, [Parameter(Mandatory)][string]$Gui, [string]$Engine)
# --verify-hang-capture: the GUI thread blocks for 12 s after the first
# ui_snapshot, so the watchdog (10 s) writes hang evidence and testloop
# records it. The GUI is responsive again afterwards; testloop closes it.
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
    Profile=$profile; Gui=$Gui; Runs=1; Tester=$python; OffDesktop=$true; TimeoutSeconds=60
    TesterArgs=@((Join-Path $PSScriptRoot 'testmode_tester.py'),'hang')
    GuiArgs=@('--verify-hang-capture',$Directory,'--engine',$Engine,
              '--model',(Join-Path $root 'fe/cube.fe'))
}
& (Join-Path $root 'scripts/testloop.ps1') @options
Check ($LASTEXITCODE -ne 0) 'testloop reports the hang as a failed run'
$report = Get-ChildItem -LiteralPath (Join-Path $profile 'crash') -Directory -ErrorAction SilentlyContinue |
    Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'hang.json') } | Select-Object -First 1
Check ([bool]$report) 'test profile has hang evidence'
if ($report) {
    $dump = Join-Path $report.FullName 'hang.dmp'
    $metadata = Get-Content -LiteralPath (Join-Path $report.FullName 'hang.json') -Raw | ConvertFrom-Json
    $calls = @(Get-Content -LiteralPath (Join-Path $report.FullName 'calls.json') -Raw | ConvertFrom-Json)
    Check ($metadata.kind -eq 'hang' -and $metadata.unresponsive_ms -ge 10000 -and $metadata.dump_written -and
           (Get-Item -LiteralPath $dump).Length -gt 0) 'native dump records a GUI thread unresponsive for at least 10 s'
    Check ($calls.Count -ge 1 -and $calls[-1].tool -eq 'ui_snapshot' -and $calls[-1].outcome -eq 'done') 'calls.json ends with the completed MCP call'
}
$ledger = @(Get-ChildItem -LiteralPath (Join-Path $profile 'ledger') -Filter 'testloop-*.md' -ErrorAction SilentlyContinue)
$recorded = $ledger.Count -eq 1 -and (Get-Content -LiteralPath $ledger[0].FullName -Raw) -match 'Kind: hang' -and
            (Get-Content -LiteralPath $ledger[0].FullName -Raw) -match 'Heartbeat stopped for \d+ ms'
Check $recorded 'watchdog records the hang in the test ledger'
if ($script:passed) { Add-Content -LiteralPath $checks 'RESULT PASS'; exit 0 }
Add-Content -LiteralPath $checks 'RESULT FAIL'
exit 1
