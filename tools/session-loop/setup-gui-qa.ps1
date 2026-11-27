# Create the worktree and seed the GUI quality campaign.
#
# Usage (PowerShell, repository root):
#   tools/session-loop/setup-gui-qa.ps1 [-Base HEAD] [-CarryChanges]
#       [-Worktree ../evolver-gui-qa] [-Branch gui-qa-loop]
#
# -Base          commit the loop branch starts from (default HEAD).
# -CarryChanges  also copy this checkout's uncommitted changes to tracked files
#                into the worktree and commit them there as the first loop
#                commit. Untracked files are listed but not copied. This
#                checkout is not changed either way.
#
# Running it again on an existing worktree only seeds missing campaign files.
param([string]$Base = 'HEAD', [switch]$CarryChanges,
      [string]$Worktree = '../evolver-gui-qa', [string]$Branch = 'gui-qa-loop')
$ErrorActionPreference = 'Stop'
$repo = (git rev-parse --show-toplevel).Trim()
Set-Location $repo
$here = Join-Path $repo 'tools/session-loop'
$templates = Join-Path $here 'campaigns/gui-qa/templates'
$wt = [IO.Path]::GetFullPath((Join-Path $repo $Worktree))

function Invoke-Git { & git @args; if ($LASTEXITCODE) { throw "git $args failed ($LASTEXITCODE)" } }

if (-not (Test-Path $wt)) {
    $exists = git branch --list $Branch
    if ($exists) { Invoke-Git worktree add $wt $Branch }
    else { Invoke-Git worktree add -b $Branch $wt $Base }
    Write-Host "worktree $wt on branch $Branch"
    if ($CarryChanges) {
        $state = Join-Path $here 'state'
        New-Item -ItemType Directory -Force $state | Out-Null
        $patch = Join-Path $state 'carry.patch'
        Invoke-Git diff HEAD --binary "--output=$patch"
        if ((Get-Item $patch).Length -gt 0) {
            Invoke-Git -C $wt apply --index $patch
            Invoke-Git -C $wt commit -q -m 'chore: carry uncommitted changes from the main checkout' `
                -m "Tracked-file changes present in $repo when the GUI quality loop was set up."
            Write-Host 'carried uncommitted tracked changes into the worktree'
        }
        $untracked = git ls-files --others --exclude-standard
        if ($untracked) {
            Write-Host 'untracked files NOT carried:'
            $untracked | ForEach-Object { Write-Host "  $_" }
        }
    } elseif (git status --porcelain --untracked-files=no) {
        Write-Host 'note: this checkout has uncommitted changes; the worktree starts from' $Base 'without them (use -CarryChanges to include them)'
    }
} else {
    Write-Host "worktree $wt exists; seeding missing campaign files only"
}

$camp = Join-Path $wt 'planning/gui-qa'
New-Item -ItemType Directory -Force $camp | Out-Null
$added = @()
foreach ($f in 'GOAL.md', 'HANDOFF.md', 'LEDGER.md') {
    $dst = Join-Path $camp $f
    if (-not (Test-Path $dst)) { Copy-Item (Join-Path $templates $f) $dst; $added += "planning/gui-qa/$f" }
}
if ($added) {
    Invoke-Git -C $wt add -- $added
    Invoke-Git -C $wt commit -q -m 'chore(gui-qa): seed the GUI quality campaign' `
        -m 'Charter, handoff and ledger for the multi-session GUI quality loop (tools/session-loop).'
    Write-Host "seeded: $($added -join ', ')"
}
Write-Host 'ready. Start the loop with: tools/session-loop/run-gui-qa.ps1'
