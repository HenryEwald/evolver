# Continue Surface Evolver stabilization

Implement, build, verify and document fixes in C:\Users\Henry\Documents\evolver.
Start with tools/development/session-start.ps1. Report overall plan progress as a percentage before editing. Count S07 as investigated with FIX-101 open and S12 as eight of nine verified locally.
Inspect git status, diff, log, worktrees, running builds and live executable
paths. Read AGENTS.md, relevant CLAUDE.md sections, planning/development/
WORKFLOW.md, REMAINING-ISSUES.md and STABILIZATION-STATUS.md, planning/gui/
fix-ledger.md, STATUS.md and 2026-12-13-architecture-review.md, and
tools/regression/README.md. Follow gui/AGENTS.md, gui/mcp/AGENTS.md, any
other applicable directory instructions, GUI_PLAN.md, decisions, protocol
and validation. Consult reference/collicott-guide/README.md for fluids.

Main merged 09770005 at d565cf32. Original evidence uses 75933a6e plus local edits. Preserve all edits, untracked workflow
files and raw evidence. Do not merge ../evolver-arch or replace local
work. Check overlaps first. Read the branch-title table at
planning/gui/validation/stabilization-events/ledger-titles.csv before
assigning IDs. At architecture-review ccc7a0ee, FIX-102 a78bd330 is
already an ancestor followed by T3 6dca2a7e. Main HEAD lacks a78bd330
but d565cf32 includes the identical gui/modelhistory.cpp blob 84254743. B1 slice 1 committed at ccc7a0ee. Keep Journal ownership,
shell.h historyRecords reference, shell.cpp binding and commandhistory.h
includes in modelhistory.cpp and verify_evolvehistory.cpp. B1 pilot
evolve-history passed 19/19. Separate evolution failed 96/97 then passed
97/97 alone. Check later B1 commits and new logs in both worktrees. Preserve tracing and record the future architecture merge SHA separately. R2 owns
main FIX-003/039/069/106/140 and sweep rows 23/31. R3 owns certification.
No dashboard, dependencies or release claims.

S13 selected validation and local R3 handoff complete on 2026-12-16.
Report about 99% of planned work using equal stage weights, S07 investigated,
S12 8/9, S13 exercised 49/49. Separately report 47/49 passed. No release
certification. Read planning/gui/validation/stabilization-s13/checks.txt
for 11 stable run IDs, failures and binary hashes. Read the earlier
stabilization-*/checks.txt files for controls. Compare the actual route
set against S01-S13 in tools/development/ownership.json. Extra agent,
minimized windows and scale children do not increase the denominator.
The ui-sweep was limited to model creation. Do not repeat unchanged
groups just to turn a failure green.

Read planning/gui/validation/stabilization-timing/checks.txt first. Recheck
both worktree tips, ledger titles, source and binary identities. Main and
architecture use different titles for FIX-103 through FIX-129. Preserve
all IDs and refer to branch plus title. Main FIX-107 Evolve History also
failed as architecture FIX-125 at S1. Architecture FIX-107 is unrelated.
The S1 runner serialized History. Neither failure logged the individual
predicates. Do not infer parallel contention or premature readiness.
Main follow-up 7820910be0c74517abe823e1b237a13a passed History 19/19
and failed only R2 CAD conversion. All six Settings windows passed 172/172.
Normal shell activation changed after Display in all three passes.

Read planning/gui/validation/stabilization-events/checks.txt for the latest
GUI 0B370F2F944EB850 and stable grouped run 99212e39fab94be28dc4f6c18079ae3e.
Verification now traces command_finished by request and PagePopover events.
All three History completions matched. All six Settings runs passed with
inactive shell throughout. Neither failure recurred. Preserve all traces,
raw logs and original checks. First inspect new failures in both worktrees.
On changed inputs or recurrence compare Step to print 123 via controlSent,
query versus execution, request-specific completion and rebuilt membership.
For Settings compare expected and active instance, focus, Show, Close, Hide
and activation around gear clicks and All settings. A null active popup at
Show also occurs on passes. Original settings routes-t25f and routes-t25h
lost Display and Evolution. Avoid unchanged repeats. Both event manifests match main source A103D474160A312C.
The local ownership review found 45 Verified plus only FIX-061, FIX-101
and FIX-107 outstanding. With unchanged inputs and no new failures,
report the pending decisions and integration status without rerunning.
Keep FIX-061 partial pending a reconnect decision. Architecture R2 retains
FIX-069 cad-convert 46/51, FIX-140 design-layout 163/170 and FIX-106
workspace-visual 231/231 after S08 230/231. Do not absorb that work.
For R3 supply the S13 evidence and blockers to the integrated owner.
Follow planning/gui/2026-12-13-architecture-review.md R3 on a frozen
candidate, with fresh builds, full gates and installed package evidence.
Do not merge, publish or certify from these partial runs.

For changed inputs repeat affected S13 groups from checks.txt with explicit
-Routes, -Parallel 2 and -Retry 0. Use process-local Git core.safecrlf=false
if CRLF warnings interrupt the wrapper. For element-creation,ui-sweep set
process-only EVOLVER_UI_SWEEP_ONLY to model\.new_(vertex|edge|facet|body)
and unset immediately after. Check open loop refusal, triangle 25 and CLI
parity. Run ide-editor both normal and minimized with folded View at 1024.
Use planning/gui/validation/regressions.ps1 -Minimized -Parallel 1 -Retry 0
with fresh -Out under build-h1 for minimized runs. For FIX-101 compare
three fresh normal and three minimized settings windows with focus,
visibility and page diagnostics. Keep usability normal.
Keep S11 isolated-pair controls and all numerical limitations in
stabilization-s11/checks.txt. Preserve conversion markers separately from
qq.value for the three quadratic uniform knot normalizers. A 20 s read
timeout verifies no value. Printed NaN is not numerical success. Check
34 integrand probes, 234 method comparisons and the published V14 tally.
Reconcile coverage and remaining issues for R3. No release certification.

FIX-107 stays open. Preserve original S09 failure e9b9af05c146434091492614a56f6a3d,
S12 traces and S13 logs. On recurrence or changed inputs replay -Parallel 2
-Routes viewport,model-history,evolve-history,session,checkpoints,cad-import,cad-convert,cad-section
with CAD helper built. Evolve History runs serially in the group.
Compare synchronous RUNNING row, sent request, started engine execution,
READY_MAIN, outcome and rebuilt list membership. Check intervening requests
before comparing global IDs. Keep strict assertions, reentrant Step, missing
and changed programs. Standalone passes cannot close FIX-107. Keep FIX-101
open with normal and minimized Settings focus logs. Preserve FIX-105 VP2.3
bounds-centre pivot, exact display commands, Model refusals, Section 60 degree
preview, action search silence and sketch independent CLI comparison.

Check build-native/CMakeCache.txt before engine work. Isolated headless
TDM-GCC 10.3 C:/Users/Henry/TDM-GCC-64/bin. build-native/bin/evolver.exe
D6D68EC725DF53B6 and evolver-engine.exe 1C72D7F62EAD94FF. Both 2.70a.
Check banners and print evolver_version, never --version. Compare CLI smoke
cmake -DEVOLVER_EXECUTABLE=<absolute-exe> -P scripts/smoke.cmake against
the pinned CLI and run the sample for engine work. Use py -3 for Python. Use separate toolchains.
Finish builds first. Pass -Engine build-native/bin/evolver-engine.exe to
check.ps1 and keep native stderr separate. Never relink a live binary.
Run units with Qt and MinGW prepended to the normal PATH including Node
(C:/Program Files/nodejs) for PT2-ring-seeds.cjs. V14-coverage.py uses
--tally planning/fluid/validation/R7-final-validation/final-post63c/source-only-tally.csv.
Avoid unrelated inventory drift.

Use build-h1 Release Qt 6.8.3 MinGW-w64 13.1.0 with separate
build-native/bin/evolver-engine.exe. Never update shared bin or relink a live binary.
Build evolver-gui, evolver-gui-unit and evolver-mcp, plus evolver-cadimport
for CAD. Use the current 2.70a CLI for engine checks. Aim for 2-4 related
cards or one substantial implementation. Prioritize data integrity,
numerical accuracy and crashes. Reproduce first, trace history, keep negative
and neighboring cases, reassess after two failed attempts. Move to independent
work if blocked. Run tools/regression/check.ps1 -Plan and review explicit
-Issue, -Routes or -Files against unrelated edits. Use only matching reviewed
baselines. Keep first failures, retries, incomplete results and raw run IDs.
Do not relax assertions or tolerances. Run required units, real windows and
applicable CLI, numerical, hardware, protocol and domain checks. Investigate
new failures. Update ledger, ownership, compact evidence and stabilization
status. Review diffs and links, run git diff --check and session-close.ps1.
Replace this prompt with a self-contained next handoff. Report changes,
binaries, checks, blockers and next work with links to STABILIZATION-STATUS.md
and NEXT-SESSION.md and a copyable continuation prompt.
