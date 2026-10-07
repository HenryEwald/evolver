#!/usr/bin/env bash
# Git Bash twin of review-package.ps1.
# Usage: scripts/sdd/review-package.sh BASE HEAD NAME [WORKSPACE]
set -euo pipefail
base=$1
head=${2:-HEAD}
name=$3
workspace=${4:-.sdd/redesign}
root=$(git rev-parse --show-toplevel)
mkdir -p "$root/$workspace"
out="$root/$workspace/$name.diff"
{
  echo "# Review package $name ($base..$head)"
  echo
  echo "## Commits"
  git log --oneline "$base..$head"
  echo
  echo "## Files changed"
  git diff --stat "$base..$head"
  echo
  echo "## Diff"
  git diff -U10 "$base..$head"
} > "$out"
echo "wrote $out ($(wc -l < "$out" | tr -d ' ') lines)"
