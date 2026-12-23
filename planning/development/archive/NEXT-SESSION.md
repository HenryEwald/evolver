# Surface Evolver stabilization handoff

Start with tools/development/session-start.ps1 in C:\Users\Henry\Documents\evolver.
Read AGENTS.md, WORKFLOW.md, STABILIZATION-STATUS.md, REMAINING-ISSUES.md,
planning/gui/fix-ledger.md and the applicable directory instructions.
Preserve local edits, traces, first failures and raw captures in both worktrees.

Main merged S01 through S13 at d565cf32 and the [follow-up](../../gui/validation/stabilization-finish/checks.txt)
at 2a81d194. Local stabilization scope complete. Report 47/49 S13 passes
separately. No release certification. Keep the creation-only sweep and S11
numerical limits. Do not repeat unchanged routes. The architecture review
branch (../evolver-arch) was merged into main on 2026-12-18.
Architecture owns R2 including FIX-003/039/069/106/140 and sweep rows 23/31,
and R3 certification. Keep CAD conversion 46/51 and Design layout 163/170
as failures. Apply focus passed 231/231 after 230/231.

B1 step 2 (8f6bd0ef) owns journal settlement. Steps 3 and 4 were recorded
as not warranted. Preserve commandhistory.h includes, the Journal storage and
historyRecords reference, FIX-102 and T3. Before the merge the branch entries
FIX-103..139 became FIX-141..177 (old number plus 38), so the
[30 conflicting titles](../../gui/validation/stabilization-events/ledger-titles-b1.csv)
now have separate IDs. Main FIX-107 resembles architecture FIX-163 (was 125).
Architecture FIX-168 (was 130) concerns asynchronous undo anchors. Main
FIX-130 concerns manual lookup. Keep independent evidence for each.

Only on changed inputs or recurrence inspect check.ps1 -Plan by issue.
Reopen the original issue if it recurs. Preserve the original S09 failure
e9b9af05c146434091492614a56f6a3d, S12 and S13 logs, timing and event traces.
FIX-107 uses the eight-route History group listed in ownership.json. Use
-Parallel 1 to limit terminals. Preserve the reentrant Step, private saves,
print 123 then print 456, exact request and execution matching, rebuilt
membership, missing and changed programs and Interrupted. Check controls
by record identity. FIX-101 requires three normal and three minimized
Settings windows, exact instances at both samples and normal usability.
FIX-061 requires restart diagnostics, exit 2, fresh consent even under the
same name, print 73 and Revoke. Do not carry grants across engine replacement.
Original untraced failures cannot establish a unique historical cause.

Keep shell work batched and hidden. Use one build worker and serial routes
unless the user requests otherwise. Preserve raw evidence under build trees.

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
