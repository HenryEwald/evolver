# Capillary channels: execution prompts

Prepared 2026-10-23 for [the plan](2026-10-23-capillary-channels-plan.md) and
[its task cards](2026-10-23-capillary-channels-tasks.md). Native Windows Qt
desktop application with a C engine; this is not a web project.

## Execution contract

- One task card per session, in order within a phase. These cards touch
  disjoint files and may run in parallel sessions after their prerequisites:
  Tasks 3 and 4 with Task 2; Task 12 and Task 25 any time after Task 5;
  Task 35 after Task 3. Merge order is by task number.
- Model: a small-context agent (for example GPT-6.1 Sol at medium effort) or
  Claude. Tier C cards (2, 6, 10, 14, 17, 22, 23, 25, 27, 29, 37, 42) need
  high effort or Opus. Do not switch model or raise effort silently. No
  subagents unless the user asks.
- Budgets: one brief per task; read source in batches of at most 600 lines;
  keep each tool output under 12,000 tokens (prefer 4,000); build logs to a
  file, then show errors and the last 40 lines; one unit suite while
  iterating, all suites before the commit.
- Tiers: A gives the exact interface, code and tests; B gives bounded wiring
  with anchors; C needs judgment inside the stated interfaces. A Tier C card
  that grows past about 400 lines is split at its numbered steps, each step
  with its own commit and report section.
- Working records live in `.sdd/capillary-channels/` (local, excluded from
  git by `task-brief.ps1`). Compact evidence goes to
  `planning/fluid/validation/`. Raw logs stay in `build-mcp-gui/` and
  `build-native/`.
- Branch `capillary-channels` from `mcp-research` once the user has
  committed their Task 43 work. CC6 and later start after `mcp-research`
  Task 45; Task 52 after `mcp-research` Task 53. The user owns any dirty
  baseline: the controller never commits, stashes or reverts the user's
  changes. No merge, push, publish, install or uninstall.
- Checkpoints after Tasks 34 (A: agent packet), 40 (B: authoring
  screenshots), 44 (C: regime screenshots) and 51 (D: report) stop for user
  approval. Task 49 also stops for the user's review of the elliptic
  existence ranges before Task 50 compares energies (U-11). Approval is
  never inferred from elapsed time.
- Per-phase gates: only new or changed routes, plus the visual route with
  full-window captures for UI phases. The full regression batch, numerics
  and the package run once, in Task 52.
- GUI routes run off the desktop (`-qwindowgeometry 1600x960+-4000+-4000`)
  or minimized; never over the user's screen and never on the offscreen
  platform.

Extract a brief:

```powershell
scripts/sdd/task-brief.ps1 -Task N -Plan planning/fluid/archive/2026-10-23-capillary-channels-tasks.md -Workspace .sdd/capillary-channels
```

Prepare a review package (BASE is the commit recorded before the task, never
`HEAD~1`):

```powershell
scripts/sdd/review-package.ps1 -Base <BASE> -Name cc-task-N-review
```

## Controller prompt

```text
Continue the capillary channels implementation using
planning/fluid/archive/2026-10-23-capillary-channels-plan.md (read sections 0, 3
and 8 only) and planning/fluid/archive/capillary-channels-prompts.md. No subagents
unless the user asks.

Setup: check git status and .sdd/capillary-channels/progress.md. If the tree
has user changes, ask the user to commit or stash them; do not do it
yourself. Create or switch to branch capillary-channels. Record BASE,
toolchains found and task states in progress.md.

For each open task in order:
1. Record BASE = git rev-parse HEAD. Extract the brief with task-brief.ps1.
   Mark the task started.
2. Give the implementer prompt the brief path and the report path. If the
   user starts a fresh session for it, hand over exactly those two paths.
3. DONE goes to review. DONE_WITH_CONCERNS: resolve correctness or scope
   concerns first. NEEDS_CONTEXT: supply the exact missing interface, or
   record a ruling (what mismatched, what you chose, the evidence, the cost
   if wrong). BLOCKED: record the real diagnostic and the smallest next
   step; a required gate is never dropped. A Task 2 BLOCKED result follows
   plan section 9 (Risks) and is recorded as a ruling before Task 5.
4. Build the review package and run the reviewer prompt in a fresh session
   when possible. Otherwise label it SELF-REVIEW and keep independent review
   pending.
5. Send Critical and Important findings verbatim to one fix round. Review
   only the fix diff. At most five rounds; after round 5 report what is
   unresolved instead of calling the task complete.
6. Record the commit, the checks actually run, open findings and completion.

At a checkpoint (after Tasks 34, 40, 44, 51, and the existence review after
Task 49), assemble the packet named in
the task card and then continue until the next checkpoint. Do not stop for routine reversible
choices; record a ruling instead.
```

## Implementer prompt

```text
Implement one task of the Evolver capillary channels plan.
Read <BRIEF_FILE> first: it is the whole requirement plus the Global
Constraints. Read only the files and anchors it lists, in batches of at most
600 lines. Do not read the whole plan.

1. Check git status. Do not touch unrelated changes. Find moved symbols with
   rg -n. If an interface named in the brief is missing or different, stop
   and report NEEDS_CONTEXT with path, symbol and diagnostic.
2. Implement exactly the brief. Keep to the listed files; if one more file
   is unavoidable, name it and why in the report.
3. Write the tests the brief names. Tests check behaviour, not a copy of the
   implementation.
4. Build with the commands in Global Constraints (logs to a file; show the
   errors and the last 40 lines; keep the exit code). Run the named suite,
   then all unit suites. Run any route, CLI script or smoke the brief
   requires.
5. Self-review: scope, names, error paths, units (SI vs model vs design),
   default JSON and generated bytes unchanged where required (templates
   01-15), physics tolerances fixed and recorded. git diff --check. Stage
   only your files and commit with the brief's message. Do not start the
   next task.

Write <REPORT_FILE>: task, baseline, files, commit, exact commands with
results, numbers and tolerances where relevant, deviations, open items.
Reply with STATUS (DONE | DONE_WITH_CONCERNS | NEEDS_CONTEXT | BLOCKED), the
commit hash, a one-line check summary, and concerns. A check not run is
NOT RUN, never PASS.
```

## Campaign agent prompt (Tasks 34, 47-51)

```text
You are running one replication card of research/jaron-2008 using tools,
not by changing product code. Read <BRIEF_FILE>, research/jaron-2008/README.md
and the MCP resources evolver://guide/research and
evolver://guide/fluid-statics. Use the Evolver MCP server (tools listed by
tools/list) and, for figure tracing, the MATLAB MCP Core Server
(run_matlab_file) with research/lib/matlab/digitize_curve.m.

Rules:
- Every number you report comes from an Evolver run (with its run id) or
  from an oracle tool. Never type a result by hand. From Task 48 on (U-13),
  replay_cli runs only for cited points and the runs at each boundary;
  other points are marked replay: not_run, and no claim rests on them alone.
- Run campaign jobs through research/tools/campaign.py, one runner (one
  host) at a time: a second host sees the first one's live runs as
  interrupted and refuses the budget. A failed job is quarantined and the
  rest continue (U-14). Estimate engine-hours before launching a card.
- Grid and settings (U-14, U-15, R-78): Task 49 uses AR 1.1, 1.5 and 3.0 at
  10°, 20°, 40°, 60° and 80°, with sleeves at 10° and 20° only. Sleeves use
  CG 3000 and certificate 1e-7. Drops use refinements 2 where refinement 1
  stops far below the expected limit.
- Use the nondimensionalization of plan section 2.1: perimeter 2π,
  L_ref = sqrt(A_xsec/pi), V* = V/L_ref^3, E* = E/(sigma L_ref^2).
- Sources are local and never committed: research/jaron-2008/source/
  jaron-collicott-2008.pdf (the paper), jaron-2007-ms-thesis.pdf (the
  thesis; page offsets in plan section 0.1) and
  collicott-lindsley-frazer-2006.pdf (the circular-tube paper). Crop a
  figure that is in both Jaron sources from the paper, and circular-tube
  figures from the 2006 paper. Check each file's SHA-256 against
  research.json first.
- Collicott's guidance (plan U-7 to U-12): wetting angles only (10°-80°);
  every Problem 5 run uses the true ellipse, never the stadium; Jaron's
  stadium results are compared through their traces only; gap energy stays
  on (gap constant 1 for every reported energy); existence before energy,
  with a stop for the user's review in between.
- Fix a target's tolerance at its first evaluation, and write why. Never
  widen one silently.
- Record each guess as an assumption and each mismatch with the paper as a
  discrepancy, with evidence (run ids, map cells, trace names).
- Stay inside the budget. Ask the user (ui_ask or the client's prompt)
  before overwriting, exceeding the budget, or approving anything that
  needs a person (trace overlays, review gates).
- If a tool fails because of a product bug that blocks every remaining job,
  stop and report NEEDS_CONTEXT with the call and its result. Do not patch
  product code here.

Finish with target_evaluate for each target in the card, then commit the
research files with the brief's message. Report targets by status.
```

## Reviewer prompt

```text
Review Task N of the Evolver capillary channels plan independently. Read
<BRIEF_FILE>, <REPORT_FILE> and <REVIEW_PACKAGE>. Read other source only in
bounded ranges, to verify touched behaviour. No code edits and no subagents.
Rerun a check only when the report's evidence is missing or inconsistent.

Give two verdicts: spec PASS or FAIL, and quality APPROVED or CHANGES. Each
finding: Critical, Important or Minor; path:line; the failing behaviour; the
brief or rule it breaks; the smallest correction. Check in particular: the
engine is the numerical authority (classifier and events labelled
advisory), one dispatcher and applyDesignEdit for every change, unchanged
default JSON and generated bytes for existing designs and templates 01-15,
correct units (SI, model, design), the CC-4 field convention and signs,
physics gates with fixed tolerances and a fresh CLI replay at 1e-12, no
blocking of the GUI event loop (previews and runs on workers or jobs),
cancellation and engine cleanup, compact MCP outputs (MR-4), UI object names
and interactions exactly as in plan section 5, and honest NOT RUN labels.
Do not invent requirements. Write <REVIEW_OUT>. If you also implemented the
task, label this SELF-REVIEW.
```

## Resume prompt

```text
Resume the capillary channels work. Read this prompt file,
.sdd/capillary-channels/progress.md, git status, and git log since the
recorded baseline. Completed tasks with commits and review evidence stay
complete. Resume the first incomplete task or fix round with a freshly
extracted brief. If the last completed task is 34, 40, 44 or 51, check for
the user's checkpoint approval first; without it, the checkpoint stays
pending.
```

## Progress record form

```text
Baseline: <sha>, branch capillary-channels, dirty baseline handled by the user: yes/no
Toolchains: TDM-GCC 10.3 <path>, Qt 6.8.3 + GCC 13.1.0 <path>, MATLAB R2025b, Python + mcp 1.27.1
Task N: started <BASE> | DONE <commit> | review <verdicts> | fix rounds <n>
Ruling R-k (Task N): <mismatch>; chose <resolution>; evidence <ref>; cost if wrong <text>
Checkpoint <A|B|C|D>: packet <path>; user approval <date or pending>
```
