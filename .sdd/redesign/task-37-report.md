# Task 37 implementation report

Status: DONE_WITH_CONCERNS (accepted offset direction convention; no blocked required validation).
Base: a4e2f5e.
Commit message: Fillet and offset sketch geometry.

Files:
- gui/fluid/sketchedit.h: add the controller-authorized filletCorner and offsetChain declarations.
- gui/fluid/sketcheditround.cpp: new 339-line pure sketch edit implementation, leaving the existing 495-line sketchedit.cpp untouched.
- gui/tests/test_sketchedit.cpp: behavioral cases in the existing sketchedit suite.
- gui/CMakeLists.txt: register the new implementation source in both GUI and GUI unit targets.
- .sdd/redesign/task-37-report.md: this report.

Implementation:
- Fillet accepts exactly two incident line entities, computes d = r / tan(theta/2), refuses d >= either length, removes the old corner and point-bearing constraints on it, creates two tangent points and a centre, and appends the minor CCW arc. Adds signed Tangent constraints to both source lines and Radius with the exact supplied expression. Entity constraints unrelated to the removed point stay intact.
- Offset retains original geometry and constraints, orders the selected end-to-end chain from the first selection, and tries reverse traversal when required to consume the open chain. Lines use the signed left normal of traversal. Arcs and circles use original radius plus signed distance. Copies retain arc endpoint CCW orientation. Joins use the nearest shifted support-curve intersection to the old corner and share a single new point ID. Consecutive collinear lines and concentric arcs with matching shifted ends share that end. Appends Parallel/Concentric constraints to originals. Splines, disconnected/branched/duplicate selections, collapsed radii, and impossible joins are refused without mutating the input.
- Both operations refuse dangling input and verify danglingReferences on successful output. No serialization/schema changes, dependencies, engine, bridge, protocol, UI, or physics changes.

Commands and evidence (PowerShell, repository root):
Every build/test command prepended the pinned kit:
$env:PATH = "C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"

1. Red build after adding declarations and tests, before implementation:
   cmake --build build-21-gui --parallel 2
   FAIL as intended: undefined references to Fluid::filletCorner and Fluid::offsetChain; ld returned 1, make Error 2.
   Evidence: .sdd/redesign/task-37-red-build.log.
   No failing executable could run because the unit target did not link.

2. First implementation build:
   cmake --build build-21-gui --parallel 2
   PASS: Built target evolver-gui-unit; Built target evolver-gui.
   Evidence: .sdd/redesign/task-37-build.log.
   & build-21-gui/gui/bin/evolver-gui-unit.exe sketchedit
   FAIL: 189 passed, 1 failed; the retained Fixed corner constraint had an empty expression in the newly added rectangle fixture.
   Evidence: .sdd/redesign/task-37-unit.log.
   This was test setup failure: the existing suite's Fixed fixture specifies x,y. Corrected to "40,20"; no production behavior or tolerance changed.

3. Fixture fix and additional orientation/mixed-curve coverage:
   cmake --build build-21-gui --parallel 2
   PASS, evidence .sdd/redesign/task-37-build-2.log.
   & build-21-gui/gui/bin/evolver-gui-unit.exe sketchedit
   PASS: 220 passed, 0 failed.
   Evidence: .sdd/redesign/task-37-unit-2.log.

4. Final after adding original-byte retention and impossible-join refusal checks:
   cmake --build build-21-gui --parallel 2
   PASS, exit 0, both native GUI targets current.
   Evidence: .sdd/redesign/task-37-build-final.log.
   & build-21-gui/gui/bin/evolver-gui-unit.exe sketchedit
   PASS, exit 0: 1 suites, 224 passed, 0 failed.
   Evidence: .sdd/redesign/task-37-unit-final.log.
   ctest --test-dir build-21-gui -R gui-unit --output-on-failure
   PASS, exit 0: 1/1 Test gui-unit passed (14.54 seconds), 100% tests passed.
   Underlying unit output: 57 suites, 1743 passed, 0 failed.
   Evidence: .sdd/redesign/task-37-ctest.log and build-21-gui/Testing/Temporary/LastTest.log.
   git diff --check
   PASS (no whitespace errors; Git prints LF-to-CRLF working-tree notices).

Behavioral evidence:
- Returned fillet geometry at the (40,20) rectangle corner: centre (36,16), quarter-circle sweep pi/2, surviving line lengths 36 and 16, both direct dot-product tangency residuals exactly 0 with 1e-12 tolerance. Exact Radius expression "2 * 2" retained. Oversize, equality-to-short-line, negative radius, three incident lines, and collinear corner refused.
- Returned clockwise rectangle +2 offset: width 44, height 24, all four shared corner IDs, four Parallel constraints; original data retained byte for byte.
- Returned counterclockwise +2 offset: width 36, height 16 under the accepted traversal-left rule.
- Circle radius 6 offset -1: radius 5 and unchanged centre (3,5), Concentric constraint; collapse refused.
- Mixed line/arc +1: shared ID, line y=1, arc radius 3, nearest shared intersection x=sqrt(8), radial distance 3 within 1e-12. Mixed -1.5 produces no support intersection and is refused without input mutation.
- Reversed arc chain retains CCW sweep and shares offset end ID; reverse first-line traversal uses the traversed left normal and shares collinear ends.
- Every successful edit uses the existing valid helper to assert empty danglingReferences. That helper copies the result into a separate Sketch for solve(...); all numerical geometry assertions above inspect the original returned result, never the solver-mutated copy. Solver success checks pass without replacing direct geometry assertions.

Self-review:
- Reviewed the full task diff and new implementation for the complete required behavior, ID allocation, original retention, refusal paths, CCW arc orientation, point-vs-entity constraint reference cleanup, and both CMake registrations.
- New file is 339 lines, below 600. New statements remain one per line. No TODO/debug/placeholder remnants found in task implementation/tests.
- No added JSON keys; existing default serialization remains untouched. No test tolerance widened.
- No Task 37 real-window route was requested; controller assigns integration to Task 40. No real-window, CLI smoke, engine, package, or physics gate claimed here. Task adds only pure geometry operations and no engine/bridge/protocol or wall/role-family change.

Deviations and concerns:
- No scope deviation. Used the controller's supplied APIs/read ranges/build instructions and read only Task 37 Ruling lines in progress.md, not the redesign plan.
- Accepted direction ruling: positive line distance is the traversed left normal; positive arc/circle distance increases radius. For a CCW arc this can be opposite to a line's left-side offset. Mixed joins therefore intersect shifted supports rather than retaining original endpoint angles. Controller recorded this convention and possible later UI direction adapter; tests pin it explicitly.
- Build diagnostics include optional missing WrapVulkanHeaders during regeneration and missing aggregate fit/handles/label initializers in tests, matching existing fixture style. Neither blocks compilation or the unit gate. No new implementation diagnostics appeared.
- No external hardware/GUI checks were required or represented as passing.

## Fix round1

Finding: Important review item at sketcheditround.cpp join collection. Mutating the next shifted support's start could make its temporary segment zero length before the next intersection. Reproduced with (0,0) -> (2,0) -> (2,1) -> (4,1), distance +1: supports y=1, x=1, y=2 should join at (1,1) and (1,2). The first joined point overwrote the middle support's start to equal its still-unjoined end, so the next intersection failed. This could also zero the denominator of a following line-circle intersection.

Fix base: ba64b23. Scope: gui/fluid/sketcheditround.cpp, gui/tests/test_sketchedit.cpp, and this appended report only. Minor formatting finding2 was deferred by the controller and was not changed.

Before-fix behavioral regression:
- Added the exact three-line fixture to sketchedit, asserting successful output, both shared point IDs, and returned middle-edge endpoints exactly (1,1) and (1,2). Existing valid helper also checks no dangling refs and solves a separate copy.
- Pinned PATH as above, then cmake --build build-21-gui --parallel 2: PASS, exit 0.
- & build-21-gui/gui/bin/evolver-gui-unit.exe sketchedit: FAIL, exit 1; 224 passed, 1 failed. Exact diagnostic: "offset short middle support succeeds: Offset curves do not meet at a shared end".
- Evidence preserved: .sdd/redesign/task-37-fix1-red-build.log and .sdd/redesign/task-37-fix1-red-unit.log.

Implementation: preserve const QVector<Curve> shiftedSupports before collecting joins. Every intersection reads these immutable shifted supports; joined endpoint assignments continue into the separate output curves. This preserves the nonzero line direction and the line-circle denominator while leaving joined output topology and refusal checks unchanged. New implementation length: 341 lines. No tolerance change.

After-fix exact commands and key output:
- $env:PATH = "C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"
- cmake --build build-21-gui --parallel 2: PASS, exit 0; Built target evolver-gui-unit; Built target evolver-gui.
- & build-21-gui/gui/bin/evolver-gui-unit.exe sketchedit: PASS, exit 0; 1 suites, 230 passed, 0 failed. New fixture succeeds, has no dangling refs, solves a separate copy, shares both joined ends, and returned joins equal (1,1) and (1,2).
- ctest --test-dir build-21-gui -R gui-unit --output-on-failure: PASS, exit 0; 1/1 gui-unit passed (14.65 s), 100% tests passed. Underlying unit output: 57 suites, 1749 passed, 0 failed.
- git diff --check: PASS, no whitespace errors (only Git LF-to-CRLF notices).
- Evidence: .sdd/redesign/task-37-fix1-build.log, task-37-fix1-unit.log, task-37-fix1-ctest.log; build-21-gui/Testing/Temporary/LastTest.log.

Self-review: reviewed the complete fix diff; immutable support copy is created after all shifts and before any joined endpoint mutation. Both line-line and line-circle intersections now receive the original shifted direction, including closing joins. Direct geometry regression assertions inspect the returned sketch, while solver checks use a separate copy. No unrelated edits, debug remnants, added dependencies, or scope changes. Prior accepted direction convention remains the only documented concern; no required check is blocked.
