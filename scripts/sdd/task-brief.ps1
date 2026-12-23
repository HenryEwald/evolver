# Extract one "### Task N:" block of an implementation plan into a brief file
# that an implementer reads instead of the whole plan, and append the plan's
# Global Constraints section so the brief is self-contained.
#
# Usage (repository root, PowerShell):
#   scripts/sdd/task-brief.ps1 -Task 14
#   scripts/sdd/task-brief.ps1 -Task 14 -Plan <plan.md> -Workspace .sdd/redesign
# Without -Plan, Tasks 1-31 come from the R1-R3 plan and Tasks 32 onward from
# the R4-R7 plan.
# Prints the brief path and its line count. No superpowers or plugin needed.
param(
    [Parameter(Mandatory = $true)][int]$Task,
    [string]$Plan = "",
    [string]$Workspace = ".sdd/redesign"
)
$ErrorActionPreference = "Stop"
if (-not $Plan) {
    $Plan = if ($Task -ge 32) { "planning/fluid/archive/2026-10-08-design-workspace-r4-r7-plan.md" } else { "planning/fluid/archive/2026-10-06-design-workspace-redesign-plan.md" }
}
$root = (git rev-parse --show-toplevel).Trim()
$planPath = Join-Path $root $Plan
if (-not (Test-Path -LiteralPath $planPath)) { throw "no such plan: $planPath" }
$dir = Join-Path $root $Workspace
New-Item -ItemType Directory -Force -Path $dir | Out-Null

# Keep the workspace out of commits without editing .gitignore.
$exclude = (git rev-parse --git-path info/exclude).Trim()
if (-not [IO.Path]::IsPathRooted($exclude)) { $exclude = Join-Path (Get-Location) $exclude }
New-Item -ItemType Directory -Force -Path (Split-Path $exclude) | Out-Null
if (-not (Test-Path -LiteralPath $exclude)) { New-Item -ItemType File -Path $exclude | Out-Null }
if (-not (Select-String -LiteralPath $exclude -SimpleMatch -Pattern "/.sdd/" -Quiet)) {
    Add-Content -LiteralPath $exclude -Value "/.sdd/"
}

$lines = [IO.File]::ReadAllLines($planPath, [Text.Encoding]::UTF8)
$brief = New-Object System.Collections.Generic.List[string]
$constraints = New-Object System.Collections.Generic.List[string]
$inFence = $false
$inTask = $false
$inConstraints = $false
foreach ($line in $lines) {
    if ($line.StartsWith('```')) { $inFence = -not $inFence }
    if (-not $inFence) {
        if ($line -match '^#+\s+Task\s+(\d+)(\D|$)') { $inTask = ([int]$Matches[1] -eq $Task) }
        if ($line -match '^##\s') { $inConstraints = ($line -match '^##\s+Global Constraints') }
        if ($line -match '^##\s' -and $line -notmatch 'Task') { $inTask = $false }
    }
    if ($inTask) { $brief.Add($line) }
    if ($inConstraints) { $constraints.Add($line) }
}
if ($brief.Count -eq 0) { throw "Task $Task not found in $Plan" }
$brief.Add("")
$brief.Add("---")
$brief.Add("")
$brief.Add("(Appended from the plan; these bind every task.)")
$brief.Add("")
foreach ($line in $constraints) { $brief.Add($line) }

$out = Join-Path $dir "task-$Task-brief.md"
[IO.File]::WriteAllLines($out, $brief, (New-Object System.Text.UTF8Encoding $false))
Write-Output "wrote $out ($($brief.Count) lines)"
