# Create the new branch and worktree for the engine overhaul relay and seed it.
#
# Usage (PowerShell, repository root):
#   tools/session-loop/setup-engine-overhaul.ps1 [-Base main] [-Check] [-Force]
#       [-Worktree ../evolver-engine-overhaul] [-Branch claude/engine-overhaul]
#
# -Base   commit the new branch starts from. Default: main, once main contains
#         claude/fix-ledger. Before that merge, pass -Base claude/fix-ledger.
# -Check  report whether setup could start now, and change nothing.
# -Force  start although the fix-ledger checks below fail.
#
# Setup refuses to start while the fix-ledger relay looks active (uncommitted
# tracked changes, or a commit in the last hour) and when the base does not
# contain its work. Running it again on an existing worktree only seeds missing
# campaign files. This checkout is not changed.
param([string]$Base = 'main', [switch]$Check, [switch]$Force,
      [string]$Worktree = '../evolver-engine-overhaul',
      [string]$Branch = 'claude/engine-overhaul')
$ErrorActionPreference = 'Stop'
$repo = (git rev-parse --show-toplevel).Trim()
Set-Location $repo
$prior = 'claude/fix-ledger'
$plan = 'planning/engine/2026-12-25-engine-overhaul-plan.md'
$campaign = 'tools/session-loop/campaigns/engine-overhaul'
$carry = @($plan, "$campaign/config.json", "$campaign/prompt.md",
           "$campaign/templates/GOAL.md", "$campaign/templates/HANDOFF.md",
           "$campaign/templates/LEDGER.md",
           'tools/session-loop/run-engine-overhaul.ps1',
           'tools/session-loop/setup-engine-overhaul.ps1')
$wt = [IO.Path]::GetFullPath((Join-Path $repo $Worktree))

function Invoke-Git { & git @args; if ($LASTEXITCODE) { throw "git $args failed ($LASTEXITCODE)" } }

foreach ($f in $carry) { if (-not (Test-Path -LiteralPath $f)) { throw "missing $f" } }

$new = -not (Test-Path -LiteralPath $wt)
if ($new) {
    $problems = @()
    if (git branch --list $prior) {
        $entry = git worktree list --porcelain | Select-String -SimpleMatch "branch refs/heads/$prior" -Context 2, 0
        if ($entry) {
            $priorTree = ($entry.Context.PreContext | Where-Object { $_ -like 'worktree *' }) -replace '^worktree ', ''
            if ($priorTree -and (git -C $priorTree status --porcelain --untracked-files=no)) {
                $problems += "$prior has uncommitted changes in $priorTree"
            }
        }
        $age = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds() - [long](git log -1 --format=%ct $prior)
        if ($age -lt 3600) { $problems += "$prior was committed to $([int]($age / 60)) minutes ago" }
        git merge-base --is-ancestor $prior $Base
        if ($LASTEXITCODE) { $problems += "$Base does not contain $prior (merge it first, or pass -Base $prior once its relay has ended)" }
    }
    if ($problems) {
        Write-Host 'not ready to start:'
        $problems | ForEach-Object { Write-Host "  $_" }
        if ($Check) { return }
        if (-not $Force) { throw 'setup stopped; nothing was changed' }
        Write-Host 'continuing because of -Force'
    }
    if ($Check) { Write-Host "ready: would create $wt on new branch $Branch from $Base"; return }
    if (git branch --list $Branch) { Invoke-Git worktree add $wt $Branch }
    else { Invoke-Git worktree add -b $Branch $wt $Base }
    Write-Host "worktree $wt on branch $Branch"
} else {
    Write-Host "worktree $wt exists; seeding missing files only"
    if ($Check) { return }
}

$onBranch = (git -C $wt branch --show-current).Trim()
if ($onBranch -ne $Branch) { throw "$wt is on '$onBranch', expected '$Branch'" }

$added = @()
foreach ($f in $carry) {
    $dst = Join-Path $wt $f
    if (-not (Test-Path -LiteralPath $dst)) {
        New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null
        Copy-Item -LiteralPath $f $dst
        $added += $f
    }
}
foreach ($f in 'GOAL.md', 'HANDOFF.md', 'LEDGER.md') {
    $rel = "planning/engine/engine-overhaul-loop/$f"
    $dst = Join-Path $wt $rel
    if (-not (Test-Path -LiteralPath $dst)) {
        New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null
        Copy-Item -LiteralPath "$campaign/templates/$f" $dst
        $added += $rel
    }
}
if ($added) {
    Invoke-Git -C $wt add -- $added
    Invoke-Git -C $wt commit -q -m 'Add the engine overhaul plan and relay' `
        -m 'Approved plan, campaign files, charter, handoff and ledger (tools/session-loop).' `
        -m 'Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>'
    Write-Host "seeded $($added.Count) files"
}

# bin/ is ignored by git. The new worktree needs the Qt and MinGW runtime there.
if (-not (Test-Path -LiteralPath (Join-Path $wt 'bin'))) {
    robocopy (Join-Path $repo 'bin') (Join-Path $wt 'bin') /E /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "copying bin/ failed ($LASTEXITCODE)" }
    $global:LASTEXITCODE = 0
    Write-Host 'copied bin/'
}
Write-Host 'ready. Start the relay with: tools/session-loop/run-engine-overhaul.ps1 -Window'
Write-Host 'The plan and relay files in this checkout are still untracked copies.'
Write-Host 'Remove them here before merging the branch into this checkout.'
