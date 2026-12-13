[CmdletBinding()]
param(
    [string]$Model = 'devstral-64k',
    [ValidateSet('ollama','stub')][string]$Judge = 'ollama',
    [string]$Workspaces = 'evolve',
    [ValidateRange(1,600)][int]$MaxMinutes = 60,
    [switch]$Resume,
    [string]$Profile,
    [string]$Datafile = (Join-Path $PSScriptRoot '../fe/cube.fe'),
    [ValidateRange(0,20)][int]$MaxRestarts = 5,
    [int]$Limit = 0,
    [string]$Only,
    [switch]$Vision,
    [ValidateRange(1,2)][int]$Depth = 1,
    [switch]$NoMenus,
    [switch]$NoUncatalogued,
    [switch]$NoRevealed,
    # Extra arguments for the first GUI start only, e.g.
    # @('--verify-hang-capture', DIR) to test the restart path.
    [string[]]$FirstGuiArgs = @()
)
# Control sweep: starts the test GUI off-desktop through testloop.ps1 and runs
# scripts/control-sweep/sweep.js against it. A GUI crash or hang ends the run
# with exit 3; this script then clears the profile's settings, starts a new GUI
# and resumes the sweep at the next control. See scripts/control-sweep/README.md.
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$sweepRoot = Join-Path $root 'build-gui-main/control-sweep'
if (!$Profile) {
    if ($Resume) {
        $last = Get-ChildItem -LiteralPath $sweepRoot -Directory -ErrorAction SilentlyContinue |
            Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName '.evolver-test-profile') } |
            Sort-Object LastWriteTime | Select-Object -Last 1
        if (!$last) { throw "No earlier sweep profile under $sweepRoot to resume" }
        $Profile = $last.FullName
    } else {
        $Profile = Join-Path $sweepRoot (Get-Date -Format 'yyyyMMdd-HHmmss')
    }
}
$Profile = [IO.Path]::GetFullPath($Profile)
# The GUI opens a copy in the profile's workspace: Editor Save, Format and
# Design Apply write the open datafile in place, and test mode refuses
# writes outside the profile (fe/cube.fe was rewritten on 2026-12-11, before
# that rule). The GUI accepts a non-empty profile only with its marker, so
# a new profile is created here with the marker first.
$marker = Join-Path $Profile '.evolver-test-profile'
if (!(Test-Path -LiteralPath $Profile)) {
    New-Item -ItemType Directory -Force -Path $Profile | Out-Null
    New-Item -ItemType File -Path $marker | Out-Null
} elseif (!(Test-Path -LiteralPath $marker)) { throw "$Profile exists and is not a test profile" }
$dataDir = Join-Path $Profile 'workspace'
New-Item -ItemType Directory -Force -Path $dataDir | Out-Null
$datafilePath = Join-Path $dataDir (Split-Path -Leaf $Datafile)
if (!(Test-Path -LiteralPath $datafilePath)) { Copy-Item -LiteralPath (Resolve-Path -LiteralPath $Datafile).Path -Destination $datafilePath }
$env:EVOLVERPATH = "$(Join-Path $root 'fe');$(Join-Path $root 'doc')"
if ($Judge -eq 'ollama') {
    Write-Output 'ollama ps before the sweep:'
    & ollama ps
}

function Get-Pack {
    $ws = Join-Path $Profile 'workspace'
    Get-ChildItem -LiteralPath $ws -Directory -Filter 'sweep-*' -ErrorAction SilentlyContinue |
        Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'sweep-state.json') } |
        Sort-Object Name | Select-Object -Last 1
}

# The driver stops at its own budget; testloop only catches a stuck driver.
$timeout = $MaxMinutes * 60 + 600
$status = 'none'
for ($start = 0; $start -le $MaxRestarts; $start++) {
    if ($start -gt 0) {
        # Fresh profile state for the new GUI; evidence, ledger and crash
        # folders stay.
        foreach ($name in 'settings.ini','preferences','checkpoints') {
            $target = Join-Path $Profile $name
            if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Recurse -Force -Confirm:$false }
        }
    }
    $sweepArgs = @((Join-Path $PSScriptRoot 'control-sweep/sweep.js'),
        '--model', $Model, '--judge', $Judge, '--workspaces', $Workspaces,
        '--max-minutes', "$MaxMinutes", '--datafile', $datafilePath)
    if ($Resume -or $start -gt 0) { $sweepArgs += '--resume' }
    if ($Limit -gt 0) { $sweepArgs += @('--limit', "$Limit") }
    if ($Only) { $sweepArgs += @('--only', $Only) }
    if ($Vision) { $sweepArgs += '--vision' }
    if ($Depth -gt 1) { $sweepArgs += @('--depth', "$Depth") }
    if ($NoMenus) { $sweepArgs += '--no-menus' }
    if ($NoUncatalogued) { $sweepArgs += '--no-uncatalogued' }
    if ($NoRevealed) { $sweepArgs += '--no-revealed' }
    $guiArgs = @('--model', $datafilePath)
    if ($start -eq 0) { $guiArgs += $FirstGuiArgs }
    $reportsBefore = @(Get-ChildItem -LiteralPath (Join-Path $Profile 'crash') -Directory -ErrorAction SilentlyContinue).Count
    & (Join-Path $PSScriptRoot 'testloop.ps1') -Profile $Profile -Tester node -TesterArgs $sweepArgs `
        -Runs 1 -TimeoutSeconds $timeout -Unattended -OffDesktop -GuiArgs $guiArgs
    $reportsAfter = @(Get-ChildItem -LiteralPath (Join-Path $Profile 'crash') -Directory -ErrorAction SilentlyContinue).Count
    $log = Get-ChildItem -LiteralPath (Join-Path $Profile 'workspace') -Filter 'tester-*.out' -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime | Select-Object -Last 1
    if ($log) { Get-Content -LiteralPath $log.FullName -Tail 5 }
    $pack = Get-Pack
    if (!$pack) { Write-Warning 'The sweep wrote no state; see the tester-*.err file in the profile workspace.'; break }
    $status = (Get-Content -LiteralPath (Join-Path $pack.FullName 'sweep-state.json') -Raw | ConvertFrom-Json).status
    # testloop stops the driver as soon as the GUI writes crash or hang
    # evidence, so the state can still say running.
    if ($status -eq 'running' -and $reportsAfter -gt $reportsBefore) { $status = 'restart' }
    if ($status -ne 'restart') { break }
    if ($start -eq $MaxRestarts) { Write-Warning "GUI crash or hang recorded; restart limit $MaxRestarts reached."; break }
    Write-Output "GUI crash or hang recorded; restarting the GUI and resuming (start $($start + 2))."
}
if ($Judge -eq 'ollama') { & ollama ps }
Write-Output "Sweep status: $status"
Write-Output "Profile: $Profile"
if ($pack) { Write-Output "Evidence pack: $($pack.FullName)" }
exit $(if ($status -in 'done','budget','limit') { 0 } else { 1 })
