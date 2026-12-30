# Learn: execution prompts

Prepared 2026-12-27 for [the plan](2026-12-27-learn-plan.md); the reasons are in the [design note](2026-12-27-learn-design.md).
Native Windows Qt desktop application with a C engine; not a web project.

## Execution contract

- One task card per session, in order. Phases 6 and 7 (Tasks 37-54) may move ahead of Phase 5; within a phase the order is fixed.
- Model: a small-context agent (for example GPT-6.1 Sol at medium effort) or Claude. Do not switch model or raise effort silently. No subagents unless the user asks.
- Budgets: one brief per task; read source in batches of at most 600 lines; keep each tool output under 12,000 tokens (prefer 4,000); send build and route logs to a file, then show errors and the last 40 lines.
- Working records live in `.sdd/learn/` (local, excluded from git by `task-brief.ps1`). Evidence goes to `planning/gui/validation/learn/`.
- Branch `claude/learn` from `main`, in the worktree `../evolver-learn`. Files that belong to other work stay untouched. No merge, push, publish, install or uninstall.
- The stops for the user after Tasks 28, 36, 49 and 66 are lifted: on 2026-12-29 the user wrote "You are free to progress until the end of the plan". Task 20 was approved before. Still record the evidence each card asks for.
- Fix-ledger rule: anything found broken outside the card's scope goes to `planning/gui/fix-ledger.md` and the report's "Recorded for fixing".

## Controller prompt

```
You coordinate planning/gui/archive/2026-12-27-learn-plan.md. For task N:
1. Record BASE = git rev-parse HEAD.
2. Run scripts/sdd/task-brief.ps1 -Task N -Plan planning/gui/archive/2026-12-27-learn-plan.md -Workspace .sdd/learn
3. Give the brief path to the implementer with the implementer prompt.
4. When it reports, give BASE, HEAD and the brief to the reviewer.
5. If the reviewer finds blocking issues, send them back once; a second
   failure stops for the user.
6. Copy the report's "Recorded for fixing" list into your session summary.
Do not stop for approval (lifted 2026-12-29). Keep the evidence the card asks for.
```

## Implementer prompt

```
Read the brief at <path>. From the plan itself read only the Design and
Interaction table sections, and only if the brief needs them. Read only the
anchors the brief lists. Implement the card, build with the pinned Windows
kit, run the listed suites and routes, copy changed executables to bin/ and
check each with cmp. Commit once with the message in the card. Report:
files, suites and routes with pass counts, bin/ files, deviations from the
card, and "Recorded for fixing" (entries you added to
planning/gui/fix-ledger.md, or "None").
For a content card also report, per lesson: the walk result, each measured
value beside its known value, and the source of each physics statement.
```

## Reviewer prompt

```
Review git diff BASE..HEAD against the brief at <path>. Check: the card's
interfaces and object names exactly; Global Constraints (engine through
Shell::dispatch, Design through Shell::applyDesignEdit, nothing in src/ or
gui/protocol/ changed, neither player nor agent does a learner's step, no
OS input synthesis, user settings untouched by tests); version 1 and 2
lessons unchanged; tests cover the stated cases; bin/ copies.
For a content card: 4 to 9 steps, a step the learner's own result decides,
no computed number written as fixed text without a source, no tolerance
widened to pass, and a walk log for each lesson.
One line per finding with file:line, severity and fix. Confirm the report's
"Recorded for fixing" list matches the ledger diff.
```
