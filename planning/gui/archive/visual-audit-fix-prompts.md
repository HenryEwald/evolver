# Visual audit fixes: execution and review prompts

Prepared 2026-10-18. Applies to Tasks 1-27 of
[the implementation plan](2026-10-18-visual-audit-fix-plan.md).
Native Windows Qt desktop application; this is not a web project.
Mockups: [Visual Audit Fixes canvas](https://claude.ai/artifact/CecCkz7QFgb7mrpbFvWoVj).

## Execution contract

Do one task at a time, in order, at GPT-6.1 Sol medium effort. Do not use
subagents unless the user asks. "Controller", "implementer" and "reviewer"
are roles; they do not authorize spawning agents. If the only review is a
self-review, say so and leave independent review pending.

Tier A tasks (1-7, 22) give complete code and tests: transcribe them. Tier B
tasks give bounded wiring with object names, tables and route checks. Tier C
(Task 10) needs a diagnosis first: run its probe, write the evidence, then
fix. If an interface in a brief does not match the code, stop and write a
NEEDS_CONTEXT report; do not redesign.

Budgets: one brief per task; read source in batches of at most about 600
lines; keep tool output under 12,000 tokens (prefer 4,000); keep build logs
on disk and show errors, warnings and the last 40 lines only; run only the
task's named unit suite while you iterate; run all units at phase
checkpoints. Keep exit codes before you filter output. A unit run that selects
zero suites is a failure.

Records: working notes in `.sdd/visual-fixes/` (git-excluded by the brief
script); tracked receipts `planning/gui/validation/VF1.txt` to `VF6.txt`;
raw logs and captures in `build-visual-fixes/` (untracked).

Before implementation the user commits or stashes their dirty work. Then
create branch `visual-audit-fixes` from `zero-vanes` (or `main` if it has
been merged). Do not stage, revert or stash the user's changes. No merge,
push, publishing, installation or uninstall.

## Prepare a task brief

```powershell
scripts/sdd/task-brief.ps1 -Task N -Plan planning/gui/archive/2026-10-18-visual-audit-fix-plan.md -Workspace .sdd/visual-fixes
```

Pass both flags: the script's defaults select older plans. Read a source
range like this:

```powershell
Get-Content gui/fluid/resultspanel.cpp | Select-Object -Skip 16 -First 40
```

Line ranges refer to commit `1443092d`. If an earlier task moved a symbol,
find it with `rg -n 'symbol' path` and read the new bounded range.

## Controller prompt

```text
Continue the visual audit fixes using
planning/gui/archive/2026-10-18-visual-audit-fix-plan.md and
planning/gui/archive/visual-audit-fix-prompts.md. Read this prompt file and the plan
header through "Review Focus" only. No subagents unless the user asks.

Setup: check git status and .sdd/visual-fixes/progress.md. If the user's
dirty work is still uncommitted, stop and ask them to commit or stash it.
Create or use branch visual-audit-fixes. Record BASE, the toolchain and the
next open task in progress.md.

For each open task, in order:
1. Record BASE=git rev-parse HEAD. Run scripts/sdd/task-brief.ps1 -Task N
   -Plan planning/gui/archive/2026-10-18-visual-audit-fix-plan.md
   -Workspace .sdd/visual-fixes.
2. Implement from the brief only (implementer prompt below).
3. Review the diff against the brief (reviewer prompt below). Fix
   Critical and Important findings before the commit.
4. Commit only the task's allowed files with the brief's message.
5. Update progress.md: task, commit, suites and routes with counts.
At Tasks 11, 15, 18, 22, 24 and 27: run the phase checkpoint the task
describes, write the VF receipt, show the user the captures, and wait for
approval before the next phase.
```

## Implementer prompt

```text
Implement exactly one task from .sdd/visual-fixes/task-N-brief.md. The brief
plus its appended Global Constraints is your full specification.
- Read only the listed ranges. Edit only the allowed files.
- Tier A: transcribe the code and tests exactly; fix only compile errors and
  say what you changed and why.
- Tier B: follow the tables and object names; keep every existing object
  name and handler; no Undo entry or engine command for presentation.
- Tier C: run the probe, write the evidence, then fix at the source.
- Build with the GUI recipe, run the task's unit suite and routes.
- Write .sdd/visual-fixes/task-N-report.md: files, commands with real
  counts, failures, open questions, and the route check names you added.
Stop with NEEDS_CONTEXT if the brief and the code disagree.
```

## Reviewer prompt

```text
Review the diff BASE..HEAD (or the working tree) for task N against
.sdd/visual-fixes/task-N-brief.md. Report one line per finding with
severity Critical, Important or Minor and a file:line. Check:
- Scope: only allowed files; no unrelated changes; no src/, bridge or
  protocol edits.
- Engine authority: no recomputed values, no refresh commands, no
  view_matrix write from Design, CSV keeps exact text.
- Undo: presentation never pushes Design Undo; document edits go through
  applyDesignEdit.
- Ownership (Tasks 9, 11, 14): no report, chip or status describes a design
  other than the one it names; conversions use the report's own units.
- Layout (Tasks 12-17, 23-26): no form-level horizontal scroll at 300 px or
  wider; overlays placed only by placeOverlays; no overlay collisions.
- Theme (Tasks 19-22): tokens, not hex; themed icons registered; selected
  text >= 4.5:1.
- Evidence: the route block exists, its checks match the brief, captures
  are full-window, and the receipt states the actual DPR.
```

## Phase checkpoint packet

For each phase, put this in `planning/gui/validation/VF<n>.txt`: the commit
list; unit totals; each route with PASS/FAIL counts at QT_SCALE_FACTOR 1
(actual DPR 1.5) and 2 (actual DPR 3); the capture file names under
`build-visual-fixes/`; known limits; and the line
`User approval: pending`. Replace that line only after the user approves.
