#!/usr/bin/env bash
# Git Bash twin of task-brief.ps1: extract "### Task N:" plus the plan's
# Global Constraints into <workspace>/task-N-brief.md.
# Usage: scripts/sdd/task-brief.sh N [PLAN] [WORKSPACE]
set -euo pipefail
n=$1
plan=${2:-planning/fluid/2026-10-06-design-workspace-redesign-plan.md}
workspace=${3:-.sdd/redesign}
root=$(git rev-parse --show-toplevel)
mkdir -p "$root/$workspace"
exclude=$(git rev-parse --git-path info/exclude)
mkdir -p "$(dirname "$exclude")"
touch "$exclude"
grep -qxF "/.sdd/" "$exclude" || echo "/.sdd/" >> "$exclude"
out="$root/$workspace/task-$n-brief.md"
awk -v n="$n" '
  /^```/ { fence = !fence }
  !fence && /^#+[ \t]+Task[ \t]+[0-9]+/ { task = ($0 ~ ("^#+[ \t]+Task[ \t]+" n "([^0-9]|$)")) }
  task { print }
' "$root/$plan" > "$out"
[ -s "$out" ] || { echo "Task $n not found in $plan" >&2; exit 3; }
{
  printf '\n---\n\n(Appended from the plan; these bind every task.)\n\n'
  awk '
    /^```/ { fence = !fence }
    !fence && /^##[ \t]/ { keep = ($0 ~ /^##[ \t]+Global Constraints/) }
    keep { print }
  ' "$root/$plan"
} >> "$out"
echo "wrote $out ($(wc -l < "$out" | tr -d ' ') lines)"
