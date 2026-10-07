# Write one review package (commit list, stat summary, full diff with
# context) for a reviewer to read in one call.
#
# Usage (repository root, PowerShell):
#   scripts/sdd/review-package.ps1 -Base <commit> -Name task-14-review
#   scripts/sdd/review-package.ps1 -Base <commit> -Head <commit> -Name task-14-fix-1
# BASE is the commit recorded before the implementer started (never HEAD~1).
param(
    [Parameter(Mandatory = $true)][string]$Base,
    [string]$Head = "HEAD",
    [Parameter(Mandatory = $true)][string]$Name,
    [string]$Workspace = ".sdd/redesign"
)
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$root = (git rev-parse --show-toplevel).Trim()
$dir = Join-Path $root $Workspace
New-Item -ItemType Directory -Force -Path $dir | Out-Null
$range = "$Base..$Head"
$content = New-Object System.Collections.Generic.List[string]
$content.Add("# Review package $Name ($range)")
$content.Add("")
$content.Add("## Commits")
foreach ($line in (git log --oneline $range)) { $content.Add($line) }
$content.Add("")
$content.Add("## Files changed")
foreach ($line in (git diff --stat $range)) { $content.Add($line) }
$content.Add("")
$content.Add("## Diff")
foreach ($line in (git diff -U10 $range)) { $content.Add($line) }
$out = Join-Path $dir "$Name.diff"
[IO.File]::WriteAllLines($out, $content, (New-Object System.Text.UTF8Encoding $false))
Write-Output "wrote $out ($($content.Count) lines)"
