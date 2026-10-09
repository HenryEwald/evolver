# R4-R7 ledger snapshot

This is a snapshot of `.sdd/redesign/progress.md`, taken on 2026-10-09 after Task 52. `.sdd/` is git-excluded and is lost when a container is reclaimed. A new controller rebuilds `.sdd/redesign/progress.md` from this file (copy it back, dropping this header and the code fence lines) before resuming. Every line is kept verbatim; nothing is summarised or dropped. See [R4-R7-handoff.md](R4-R7-handoff.md).

```text
# Ledger - plans: planning/fluid/2026-10-06-design-workspace-redesign-plan.md, planning/fluid/2026-10-08-design-workspace-r4-r7-plan.md
Task 1-31: complete (commits ..d929fab, R1-R3 reviewed; R3 captures approved 2026-10-07)
Task 32: complete (commits 06b34d1..55bcf63, no ledger review; reviewed with Task 36-39 package)
Task 33: complete (commits 55bcf63..353bccc, no ledger review; reviewed with Task 36-39 package)
Task 34: complete (commits 353bccc..813d50d, no ledger review; reviewed with Task 36-39 package)
Task 35: complete (commits 353bccc..813d50d with 34, no ledger review; reviewed with Task 36-39 package)
Task 36: Ruling: Tasks 36-39 are already committed (6786fc9, a4e2f5e, ba64b23, 606c016, 8fb40a1, 2d00c92, 14eedcc, plus fix e839b89 for 32-35) by a session on the pinned Windows kit after section 11 was written; that session's ledger was lost (only task-37-report.md survived, committed by mistake). Section 11 is stale. They are treated as implemented-but-unreviewed: one prompt-6 review over 06b34d1..14eedcc (Tasks 32-39 briefs), fix loop as usual, then each gets a complete line - not re-implemented - cost if wrong: a defect from a missed per-task review surfaces later in Task 40 or the final review.
Task 36: Ruling: c3b3d04 (stuffToAdd.txt notes) is outside the plan and not reviewed - cost if wrong: none to product code.
Task 36: Ruling: this container is Linux with no PowerShell: the Git Bash twins scripts/sdd/task-brief.sh and review-package.sh are used (same outputs); builds use Qt 6.8.3 from conda-forge (/root/qtenv) in build-21-gui and the Linux engine/CLI; every route run here is a development check (Xvfb), never gate evidence - cost if wrong: none to gates, which stay listed as to-run on the pinned kit.
Task 36: Ruling: implementers and reviewers are Claude subagents (Codex not reachable from here): tiers A/B Sonnet, tier C and fix rounds 4-5 Opus; reviewers Sonnet, tier C reviewers Opus - cost if wrong: weaker A/B implementations need more fix rounds.
Task 39: Ruling: tests live in a new test_sketchcontrolleredit.cpp instead of extending test_sketchcontroller.cpp - keeps files under ~600 lines (Global Constraints) - cost if wrong: none.
Task 40: interface: consumes 39's controller edit tools and projectLoops, 32's entitySamples, 33's Curvature kind; coverageRow design.sketch already exists in gui/commands/coverage.csv.
Task 42: interface: produces FluidDesign planes/axes, Sketch planeRef, Feature axisRef/profileOpen + openChains; consumed by 43 (OffsetPlane/Axis commands), 45 (plane chooser), 55 (films from open profiles), 56 (constraint surfaces).
Task 43: interface: produces CommandKind/commandFields/applyCommand/CommandContext/measureFaces; consumed by 44, 45, 47 (edit mode via edited feature id), 48, 59 (template author).
Task 44: interface: produces Shell::previewDesign/endDesignPreview and CommandDialog; consumed by 45-48.
Task 45: Ruling: Revolve's wall representation choice (45) precedes Feature::wallSurface (53): Task 45 shows the row as a disabled "Auto" choice that applyCommand ignores; Task 53 adds Feature::wallSurface, maps the field in applyCommand and enables the row - spec RD-10/RD-12 put the field in R6 - cost if wrong: one small dialog rework in 53.
Task 47: interface: historymodel historyItems/moveFeature; consumes 43 edited-feature edit mode and 44 dialog.
Task 51: interface: consumes 33's ProfileSegment ctrl (Bezier points); produces revolvedprofile/chebfit consumed by 52-53.
Task 53: interface: produces Feature::wallSurface and SurfaceType::Revolved; consumed by 54, 56 (Constraint role uses the same exact/levelset/boundary choice), 57 (Properties), 59 (spline tank template).
Task 55: interface: produces Role::Film, Role::BoundaryCurve, filmgen; consumed by 56, 57, 59 (catenoid template).
Task 57: interface: design.role_constraint ActionSpec already exists (ASSIGN index 4); 57 wires role_film/role_boundary_curve and rewires role_constraint to Role::Constraint; coverage row design.roles is added by Task 60 - until then 57's actions use the existing design.workspace row - cost if wrong: one coverageRow string change in 60.
Task 62: Ruling: Task 62 (final branch review fixes) and the controller's post-63 final review overlap: at Task 62 the controller runs the prompt-9 reviewer on d929fab..HEAD and an implementer fixes Critical/Important findings as Task 62; after Task 63 is approved the controller-mandated final review still runs on the whole range and is expected to find only what 62-63 introduced - cost if wrong: one extra review pass.
Task 59: Ruling: Tasks 59-63 have no Tier/Files lines; treat as tier B; the brief is the task text plus Global Constraints - cost if wrong: thin briefs produce NEEDS_CONTEXT round-trips.
Task 61: Ruling: pinned-kit items (regression batch, package rebuild, selftest, Windows routes, 24-numerical against the Windows engine) cannot run in this Linux container and are recorded as not run - spec section 11 and Global Constraints forbid substitutes - cost if wrong: none; they stay on the checkpoint's to-run list.
Task 36: minor (deferred): .sdd/redesign/task-37-report.md is tracked in git (committed in ba64b23/606c016) although .sdd/ is never committed; remove from the index in the final fix session.
Task 32-39: review started (package 06b34d1..e839b89 task-32-35-review, e839b89..14eedcc task-36-39-review; reviewers Sonnet)
Task 32-39: Ruling: gui/verify_usability.cpp includes <windows.h>/<psapi.h> unguarded, so evolver-gui does not compile on the Linux dev platform (the unit target does: 59 suites, 1951 passed on HEAD 14eedcc under Xvfb). A Q_OS_WIN guard with a non-Windows fallback for workingSetMB is added in the 32-35 fix round as a separate commit - needed for any dev-platform route run - cost if wrong: one small out-of-plan GUI commit; Windows behaviour unchanged.
Task 32-35: review: spec FAIL (Task 33 refusal text "Constrain a fit point instead" missing), quality CHANGES (Important: Curvature constraint without a spline reads an empty fit vector in solve()).
Task 36-39: review: spec PASS, quality CHANGES (Important: line+arc chain offset sign inconsistent; Important: large inward offset flips edges instead of refusing).
Task 37: Ruling: offset sign convention - the signed distance moves every chain entity to the traversal's left: lines along their left normal, an arc traversed counter-clockwise (its stored direction) changes radius by -d and one traversed clockwise by +d; a lone circle (no traversal) changes radius by +d, which keeps the plan's "circle by -1 gives r - 1" test - spec RD-9 wants a consistent offset curve and the plan text only fixed the line rule - cost if wrong: a lone arc's positive offset shrinks it, opposite to a lone circle (the controller picks the side from the cursor, so users rarely see the sign).
Task 32-35: minor (deferred): Esc with >=2 spline points returns true even if commitSpline fails, so Esc cannot cancel (sketchcontroller.cpp Esc branch).
Task 32-35: minor (deferred): commitTangentArc/commitSlot ignore constraintsForSelection's why; refused tangents dropped silently.
Task 32-35: minor (deferred): polygon "5.6" sides silently rounds; parseValue parameters discarded.
Task 32-35: minor (deferred): closed spline with a handle only on the first fit point kinks at the seam (pinned by tests).
Task 32-35: minor (deferred): viewportsketch.cpp hard-codes #c9a2f2 (the plan names this colour; theme token optional).
Task 32-35: minor (deferred): weak tests - centre rectangle Midpoint/H/V, slot Tangent/Equal, profile area vs exact Bezier at 1e-12, solver PointOnEntity-on-spline refusal not asserted directly.
Task 32-35: minor (deferred): duplicated helpers (distanceOf/unitOf, crossOf/dotOf/angleAbout, nearestOnSegment, three point lookups, three entity lookups).
Task 32-35: minor (deferred): profiles.cpp pieces(s) rebuilt per call; multi-statement lines in modified profileSweep/profilePoint/reversed and solver cases.
Task 36-39: minor (deferred): sketchedittools.cpp duplicates ordered() from sketcheditround.cpp.
Task 36-39: minor (deferred): typed negative offset distance silently made positive (sketchedittools.cpp:223).
Task 36-39: minor (deferred): extend keeps Fixed on the moved endpoint, refused with a generic conflict message (sketchedit.cpp:487).
Task 36-39: minor (deferred): rectangular pattern copies Fixed/Radius and adds H/V distance and Equal (redundant).
Task 36-39: minor (deferred): mirror/pattern copies inherit projected = true.
Task 36-39: minor (deferred): mirror with the axis selected, or an entity entirely on the axis, duplicates the entity on the same points.
Task 36-39: minor (deferred): circular pattern with the centre point selected rotates the centre per copy.
Task 36-39: minor (deferred): controller Undo test compares the harness's saved sketch, not a real undo.
Task 36-39: minor (deferred): tests pin constraint counts/entity indices; long one-line erase/remove_if lambdas.
Task 32-35: fix round 1/5 started (FIX_BASE 14eedcc, implementer Sonnet subagent)
Task 32-35: fix round 1/5 (2 addressed, 0 open pending re-review - point-on-spline refusal text, spline-less curvature; commits 638c406; separate build-guard commit 2d610ef)
Task 36-39: fix round 1/5 started (FIX_BASE 2d610ef, implementer Sonnet subagent)
Task 32-35: fix round 1/5 re-review: 2 addressed, 0 open, no new breakage (commits 638c406; build guard 2d610ef)
Task 32-35: minor (deferred): solver exception text never reaches the user (SolveResult carries only status and conflicting id).
Task 32: complete (commits 06b34d1..55bcf63, fixes e839b89 638c406, review clean)
Task 33: complete (commits 55bcf63..353bccc, fixes e839b89 638c406, review clean)
Task 34: complete (commits 353bccc..813d50d, fix e839b89, review clean)
Task 35: complete (commits 353bccc..813d50d, fix e839b89, review clean)
Ruling: user authorised pushes at any time without asking (2026-10-08); merges still need the user.
Task 36-39: fix round 1/5 (2 addressed pending re-review - offset sign convention, reversed-offset refusal; commits ef0bec9)
Task 36-39: fix round 1/5 re-review: 2 addressed, 0 open, no new breakage (commits ef0bec9)
Task 37: minor (deferred): offset reversal guard covers lines only; an arc whose trimmed sweep inverts is not refused.
Task 36: complete (commits e839b89..6786fc9, a4e2f5e, review clean)
Task 37: complete (commits ba64b23 606c016, fix ef0bec9, review clean)
Task 38: complete (commits 8fb40a1, review clean)
Task 39: complete (commits 2d00c92 14eedcc, fix ef0bec9, review clean)
Task 40: started (base ef0bec9, implementer Opus subagent, tier C)
Task 40: implementer DONE_WITH_CONCERNS (commit 6847b22; unit 59 suites 2127 passed; route dev check Linux Xvfb 172 PASS 3 FAIL - engine ready, windows platform, hardware OpenGL: environment only)
Task 40: Ruling: concerns "slot reports Redundant and draws red" and "slot Width box covers the cursor path" are Task 35/39 defects, outside Task 40's brief; they become extra Task 40a (fix before Checkpoint R4) - spec RD-9 requires a well-constrained slot - cost if wrong: one extra small task.
Task 40: Ruling: Linux exit crash (malloc_consolidate) reproduces on the base commit with existing routes; recorded as a dev-platform issue for the checkpoint, not a Task 40 finding - cost if wrong: a real bug also present on Windows goes unseen until the pinned run.
Task 40: review: spec PASS, quality APPROVED (5 minor)
Task 40: minor (deferred): verify_sketchtools.cpp:248-319 create tools not checked for byte-for-byte Undo/Redo.
Task 40: minor (deferred): viewportsketch.cpp:243-257 standalone points ignore the Points display toggle.
Task 40: minor (deferred): viewportsketch.cpp:239-263 selected/conflicting spline handles lose their highlight (diamond fixed pending colour).
Task 40: minor (deferred): sketchpalette.cpp:380-390 stacked captioned boxes not clamped to the viewport near edges.
Task 40: minor (deferred): sketchpalette.cpp:48-51 captioned() depends on input-kind enum order.
Task 40: complete (commits ef0bec9..6847b22, review clean)
Task 40a: started (base 6847b22, implementer Sonnet subagent, tier B; brief written by controller)
Task 40a: implementer DONE_WITH_CONCERNS (commit f045d3c): replaced the slot's four Tangent constraints with four construction radii.
Task 40a: Ruling: that fix contradicts Task 35's binding rule "tangent at all four joins, equal arcs". Root cause is the solver's line-arc Tangent row (sketchsolver.cpp:185, signed distance from centre to line minus r): when the line and the arc share an endpoint, that row is at an extremum at the solution (the shared point already lies on both), so its gradient vanishes and the Jacobian reports Redundant. Fix in the solver instead: when a line and an arc/circle share a point id, the Tangent row is the perpendicularity residual dot(line direction, shared point - centre) (normalised); otherwise keep the distance row. Revert the construction radii; the slot keeps its four Tangent rows and Equal. This also fixes tangent arcs and fillets (the implementer's concern). Sent back to the same implementer - cost if wrong: a solver row change could perturb existing tangent tests (the full unit suite guards it).
Task 40a: rework DONE (commit 06542ca: shared-point line-arc Tangent row is perpendicularity; slot keeps Tangent/Equal; unit 60 suites 2154 passed)
Task 40a: review: spec PASS, quality APPROVED
Task 40a: minor (deferred): sketchsolver.cpp:68-70 several statements per line in new code.
Task 40a: minor (deferred): no test of the unshared "-" Tangent sign or a shared tangent started from the wrong side.
Task 40a: minor (deferred): test_sketchshapes.cpp:241 magic threshold 12/10.0 not tied to pixels per unit; :195-203 relies on solveDrag mutating in place.
Task 40a: minor (deferred): sketchshapes3.cpp:35 Width box flips sides when the cursor crosses the axis; a fast crossing can land on it for one event.
Task 40a: complete (commits 6847b22..06542ca, review clean)
Task 41: started (base 06542ca, implementer Sonnet subagent, tier B)
Task 41: implementer DONE_WITH_CONCERNS (commit d3de1ec): sketch-tools dev route 174 PASS / 3 env FAIL; --verify-sketch dev check 124 PASS / 5 FAIL (3 env + "production Apply validates and reloads", "CG through shared dispatcher", both engine-dependent while the Linux engine never reports ready); both abort at exit (malloc_consolidate).
Task 41: Ruling: the two extra --verify-sketch failures are recorded in R4.txt as to-recheck on the pinned kit, not investigated further here, because every engine-dependent check fails while the GUI never sees the Linux engine ready - cost if wrong: a real R4 regression in Apply/CG surfaces at the Windows run.
Task 41: complete (commits 06542ca..d3de1ec)
Checkpoint R4: user approved on 2026-10-08 with one change: fix the pattern labels (zero-length "0*(10) = 0" pattern dimensions); no re-check of that fix needed before moving on.
Task 41a: Ruling: extra task for the R4 change: rectangular-pattern ties whose step component is zero (k*0) are emitted as an axis alignment (Horizontal/Vertical between source and copy points, no dimension label) instead of a zero distance dimension; nonzero components keep k*(d) - keeps freedoms unchanged and the Task 38 rule for nonzero steps - cost if wrong: a reviewer may prefer hiding zero labels in the painter instead.
Task 41a: started (base d3de1ec, implementer Sonnet subagent, tier B)
Task 41a: NEEDS_CONTEXT: no two-point alignment ConstraintKind exists (Horizontal/Vertical take one line; sketchinfer.cpp:196 already expresses two-point alignment as HorizontalDistance/VerticalDistance "0").
Task 41a: Ruling (replaces the earlier 41a ruling): no new constraint kind or JSON change. A HorizontalDistance/VerticalDistance whose expression is the literal "0" is the existing two-point alignment convention (sketchinfer.cpp:196). The pattern emits "0" (not "0*(d)") for an index-0 tie, and the viewport sketch painter draws any HorizontalDistance/VerticalDistance whose value is zero as the alignment glyph (like Horizontal/Vertical) instead of a dimension label - this also removes "0 = 0" labels from inferred alignments - cost if wrong: a user who wants to edit a zero alignment into a nonzero distance must use the constraint list rather than a label.
Task 41a: implementer DONE (commit f338e9c; zero rule in sketchannotate.cpp drawnAsDimension, not viewportsketch.cpp, because the annotate step builds the glyph/dimension lists)
Task 42: started (base f338e9c, implementer Sonnet subagent, tier B)
Task 41a: review: spec PASS, quality APPROVED
Task 41a: minor (deferred): no task-41a-report.md was written by the implementer.
Task 41a: minor (deferred): n2=1 test asserts expressions, not that no vertical dimension is drawn; absolute 1e-12 zero threshold; annotate() re-evaluates axis distances each call.
Task 41a: minor (deferred): STATUS.md Evidence line still says "awaiting user review" for R4.
Task 41a: complete (commits d3de1ec..f338e9c, review clean)
Task 42: implementer DONE_WITH_CONCERNS (commit 3e726b7; unit 63 suites 0 failed)
Task 42: Ruling: Role has no Film/Constraint yet, so openProfileRole() (profiles.cpp) accepts Wall only while the refusal text names all three; Tasks 55 and 56 must add Film and Constraint to openProfileRole() (their briefs get this line) - cost if wrong: open profiles refused for films until then.
Task 42: review: spec PASS, quality CHANGES (3 Important: branch anywhere fails every open feature; multi-statement lines in profiles.cpp; openChains duplicates profiles() segment collection)
Task 42: minor (deferred): open Revolve not tested (asked if cheap); axis test only axis-aligned XY 360 deg; fromJson does not check duplicate plane/axis ids or dangling plane_ref/axis_ref; planeRef ignored on Face sketches; axisEntity silently wins over axisRef; self-crossing open chain not diagnosed.
Task 42: fix round 1/5 started (FIX_BASE 3e726b7, same implementer)
Task 42: fix round 1/5 (3 addressed pending re-review; commits 3583da8)
Task 42: fix round 1/5 re-review: 3 addressed, 0 open, no new breakage (commits 3583da8)
Task 42: minor (deferred): openChains discards collectSegments diagnostics (invalid open segments dropped silently).
Task 42: complete (commits f338e9c..3583da8, review clean)
Task 43: started (base 3583da8, implementer Sonnet subagent, tier A)
Task 43: implementer DONE (commit 741bda2; unit 66 suites 2284 passed); CommandContext gains newId (preset id so preview and commit agree) beyond the brief
Task 43: review: spec PASS, quality APPROVED (newId justified)
Task 43: minor (deferred): finishFeature dead before parameter; evaluate() problems filtered by "name:" prefix (duplicate names could accept a bad feature); featureIndex/byId logic reimplemented; stacked case labels and multi-statement lambdas; Measure non-planar areas approximate and untested; no test that before is untouched, Selection fields/Rod/Ring/Cap defaults/FillTank edit untested.
Task 43: complete (commits 3583da8..741bda2, review clean)
Task 44: started (base 741bda2, implementer Opus subagent, tier C)
Task 44: implementer DONE_WITH_CONCERNS (commit 7c6349f; unit 67 suites 2309 passed; added widget-free CommandSession and commandLabel(); OK refuses if Shell::design changed while open; no real-window run - Task 48)
Task 44: Ruling: CommandSession (commandsession.h/.cpp) accepted as the brief's testable core - keeps CommandDialog thin - cost if wrong: none.
Task 45: Ruling: viewport highlight of the picked item for the active selection box is Task 45's ("viewport face picks fill the active selection box") - cost if wrong: small.
Task 47: Ruling: in edit mode, clearing an Extrude/Revolve selection with x must show an empty box and require a re-pick before OK; Task 47 owns this (it opens dialogs in edit mode) - cost if wrong: confusing edit UX until fixed.
Task 44: review: spec PASS, quality CHANGES (Important: purity tests in test_commandsession.cpp pass by construction)
Task 44: minor (deferred): expressions validated against live design while proposal uses the opened design; preview over datafile geometry draws the stale datafile mesh; commandIconName duplicates the ribbon icon mapping; previewDesign/endDesignPreview defined in commanddialog.cpp.
Task 48: Ruling: the dialog never takes keyboard focus on open (Task 44 minor, commanddialog.cpp:135-138); Task 48's route must open dialogs from the ribbon and press Enter/Esc without clicking into them first; if that fails it is a Task 48 finding fixed there - spec RD-3 says Enter is OK and Esc is Cancel - cost if wrong: none.
Task 44: fix round 1/5 started (FIX_BASE 7c6349f, same implementer)
Task 44: fix round 1/5 (1 addressed pending re-review; commits 4a10fd9)
Task 45: started (base 4a10fd9, implementer Sonnet subagent, tier B)
Task 44: fix round 1/5 re-review: 1 addressed, 0 open, no new breakage (commits 4a10fd9)
Task 44: minor (deferred): test_commandsession no longer asserts a positive proposal ("the cylinder proposal is valid" dropped).
Task 44: complete (commits 741bda2..4a10fd9, review clean; dialog-level purity verified by Task 48's route)
Task 45: implementer DONE_WITH_CONCERNS (commit 22cba4f; unit 68 suites 0 failed; dev routes: design-workspace "Place on face" picks face 5 not 0, design-datafile "Plate support footprint doubles Box dimensions" and later checks fail - possibly caused by dialog defaults)
Task 45: Ruling: existing routes that this task's behaviour change breaks must be updated or fixed in Task 45, not deferred to Task 48; the controller is building the base commit 4a10fd9 to see which failures predate it - cost if wrong: none.
Task 45: Ruling: no Browser groups for construction planes/axes and no profile picking in Extrude/Revolve dialogs: recorded for Task 47/48 only if the spec requires them (RD-3 does not name them); deferred as minor - cost if wrong: a Revolve about a construction axis is not choosable from the UI until added.
Task 45: review: spec FAIL (routes broken by this task not fixed: design-datafile stale dialog swallows a pick; design-workspace Plate thickness expectation), quality CHANGES (Important: finish() not idempotent / Shell keeps finished dialog; profile choice lost; no Revolve design axis)
Task 45: Ruling: Revolve design axis chosen from a dialog choice ("sketch line" + construction axes by name -> Feature::axisRef) instead of new Browser groups - spec RD-3 dialogs carry their own selections - cost if wrong: one more way to pick an axis later.
Task 45: minor (deferred): Measure rows show a bare face index; openCommandDialog rejects the open dialog before the no-tank check; pure-function-only tests; wall-representation disable is a magic-string check; accept-after-click snippet repeated in five routes.
Task 45: fix round 1/5 started (FIX_BASE 22cba4f, same implementer)
Task 45: base 4a10fd9 dev runs: design-workspace fails only env + 'return to Explore restores engine camera'; design-datafile only env + engine-ready group. 'Place on face' and 'Plate support footprint' pass at base -> Task 45 regressions, sent to the fix round.
Ruling: the Linux "real engine ready" failures were an invocation error (routes run without --model fe/cube.fe --directory . as regressions.ps1:71 does), not an engine/platform issue. Dev route runs from now on use the regressions.ps1 invocation; build-native/bin/evolver.exe and evolver-engine.exe are local (ignored) symlinks to the Linux binaries for routes that hardcode them. Earlier R4 dev notes blaming the engine ("production Apply validates and reloads", "CG through shared dispatcher") must be re-run with --model before Checkpoint R5 - cost if wrong: none.
Task 45: fix round 1/5 (4 addressed + 2 route regressions fixed pending re-review; commits a70cf07)
Task 45: fix round 1/5 re-review: 4 addressed, 0 open, no new breakage (commits a70cf07)
Task 45: minor (deferred): expected Plate in verify_designworkspace drops fluid=water (dialog clears fluid on Wall features; contact angle still asserted); the first-feature view fit also fires after Move/Rotate/Place/Offset plane on a one-feature design; closing flag stays set if applyDesignEdit failed; a construction axis named "Sketch line" is ambiguous; profile row not changeable by picking.
Task 45: base 4a10fd9 --verify-sketch (with --model) fails the same set as after Task 45: env x2, "fresh CLI replay completes", "CLI energy equals GUI engine", two QT_SCALE_FACTOR 2 children, "real drag moves free point 20 pixels" -> pre-existing on the Linux dev platform, not Task 45; listed for Checkpoint R5 as dev-platform failures to recheck on Windows.
Task 45: complete (commits 4a10fd9..a70cf07, review clean)
Task 46: started (base a70cf07, implementer Sonnet subagent, tier B)
Task 46: implementer DONE_WITH_CONCERNS (commit 6e2a6d2; designSection 24/24; dev design-layout 159 PASS, design-workspace 54 PASS, env-only FAILs)
Task 48: Ruling: Task 48's captures include one with the Design section active so the fragment discard is seen in a capture (no route draws it yet) - cost if wrong: none.
Task 46: review: spec PASS, quality APPROVED
Task 46: minor (deferred): picks/hover/zoom-to-cursor hit section-discarded faces (filter with sectionDiscards); syncRange clamps offset permanently on a smaller preview; SectionPanel::close() hides QWidget::close(); panel wiring/discard untested; two statements on one line in Viewport::setDesignSection; ribbon button not checked while open.
Task 46: complete (commits a70cf07..6e2a6d2, review clean)
Task 47: started (base 6e2a6d2, implementer Sonnet subagent, tier B)
Task 47: implementer DONE_WITH_CONCERNS (commit a48f4d9; unit pass; dev routes env-only failures)
Task 47: Ruling: History lists all sketches first, then features in feature order - the document keeps sketches and features in separate arrays and RD-18 only requires features "in order" - cost if wrong: a Fusion-style interleaved timeline needs a document-order field later.
Task 47: Ruling: historymodel.h did not exist and was created (the plan's "historymodel.h:" names the interface it produces) - cost if wrong: none.
Task 47: review: spec PASS, quality APPROVED
Task 47: minor (deferred): History delete duplicates designpanel.cpp:567 feature delete; dragPoint unused; openCommandEdit leaves Browser selection stale until the dialog finishes; deleting the feature an open dialog edits leaves the dialog on a removed record; re-picking a different sketch in a Revolve edit keeps the old axisEntity; error state covers only missing sketches; no drag auto-scroll; no red run.
Task 47: complete (commits 6e2a6d2..a48f4d9, review clean)
Task 48: started (base a48f4d9, implementer Opus subagent, tier B raised to Opus: real-window route over dialogs/history)
Task 48: implementer DONE_WITH_CONCERNS (commit 5df607f; dev route 201 PASS at scale 1, 1.5, 2; env-only FAILs; added CommandDialog::fitHeight() to stop the Measure result clipping - accepted as an in-scope defect found by the route's captures)
Task 48: Ruling: "viewport.top looks along X in the Design scene" is recorded for Checkpoint R5 as an observation for the user (may be the Z-up Design frame or c3b3d04's navigation change), not fixed here - cost if wrong: a wrong standard view ships until reported.
Task 48: review: spec PASS, quality APPROVED
Task 48: minor (deferred): typeField types straight into the QLineEdit; Enter path does not assert isClean after Undo; fitHeight runs twice per keystroke; menuChoice fixed waits; route at 527 lines.
Task 48: complete (commits a48f4d9..5df607f, review clean)
Task 49: started (base 5df607f, implementer Sonnet subagent, tier B)
Task 49: complete (commits 5df607f..5a1029f; dev runs: all routes env-only failures plus the known pre-existing sketch set; R4 engine-blamed failures now pass with --model)
Checkpoint R5: user approved on 2026-10-09 ("looks great"), no changes requested; user asked to continue to the next good stopping point (Checkpoint R6) and push.
Task 50: started (base 5a1029f, implementer Sonnet subagent, tier B)
Task 50: implementer DONE_WITH_CONCERNS (commits 465d0b1 R5 approval, d7b148c spike): gate FAILED - constraint E=1.4969997611756651, boundary E=3.5990772682646481 (rel 1.40 vs 1e-6); initial body volume 0.6667 (constraint) vs -1.6667 (boundary) before any step.
Task 50: Ruling: a volume mismatch before any iteration is a datafile/integrand-orientation question, not yet evidence that the engine misbehaves (spec 12's fallback is for engine misbehaviour). Fix round 1 goes to a fresh Opus implementer to diagnose the boundary datafile (edge orientation, content/energy integrand signs on BOUNDARY edges, SYMMETRIC_CONTENT, p1/p2 vertex values) against doc/datafile.htm and doc/constrnt.htm; the gate tolerance stays 1e-6 (fixed at the first run). If the cause is the engine, record it and keep Level-set the default - cost if wrong: one more spike round; Tasks 53-54 depend on a working Boundary form.
Task 50: Ruling: the commit message prescribed by the plan ("...matches the constraint") is misleading for a failed gate; the fix round's commit states the actual result - cost if wrong: none.
Task 50: fix round 1/5 (Opus): cause 1 fixed (BOUNDARY volume integrands are added with the opposite edge orientation, src/lexinit2.c convert_bodies_to_quantities; negated c1,c3); cause 2 engine-side: refining a BOUNDARY edge extrapolates the new vertex's parameters from one endpoint instead of projecting (INTERP_BDRY_PARAM unusable across the angle wrap), so the unconverged fixed schedule ends on a different mesh. Gate FAIL: rel 2.56e-4 vs 1e-6 (E 1.4969997611756651 vs 1.496616862422383); extra refine shrinks it to 6.1e-5. Commit 0b44a48.
Task 50: Ruling: spike accepted with verdict FAIL and spec 12's fallback applied: Level-set is the default wall representation for spline walls; Boundary stays available when forced. Tolerance not widened - the plan names this outcome - cost if wrong: Boundary walls are second-class until the refinement placement is solved.
Task 53: Ruling (from Task 50): boundary emission must negate the content integrands relative to the constraint form (BOUNDARY edges are added with inverse orientation), and must solve the angle wrap so new vertices land on the profile (Review Focus 5 "parameters wrap correctly"): either split the closed contact loop so no edge crosses the parameter seam with INTERP_BDRY_PARAM, or document why not - cost if wrong: Boundary walls give wrong volumes or drift under refinement.
Task 54: Ruling (from Task 50): the Exact/Level-set/Boundary 1e-6 row may fail by the Task 50 mechanism; Task 54 records the true numbers, may use a converged schedule (stated before the first run, same for all three forms), and never widens the 1e-6 tolerance without a recorded reason - cost if wrong: an honest FAIL row at Checkpoint R6.
Task 50: review: spec PASS, quality APPROVED (reviewer reproduced both g300 values exactly)
Task 50: minor (deferred): wall labelled BOUNDARY 1 (brief: BOUNDARY 2); 4x-shrink claim compares unconverged runs; 2.56e-4 mixes mesh-path effects with the extrapolation cause.
Task 50: complete (commits 5a1029f..0b44a48, gate FAIL recorded, Level-set default per spec 12)
Task 51: started (base 0b44a48, implementer Sonnet subagent, tier A)
Task 51: implementer DONE_WITH_CONCERNS (commit c4bf28d; chebyshevFits 13, revolvedProfiles 15; rho(s) inversion 8.9e-16)
Task 51: Ruling: the 1e-10 "relative" fit error is normalised by max|f| over the 64 Gauss-Legendre points (pointwise relative error is undefined where f crosses zero) - cost if wrong: a fit could be accepted with large relative error near a zero of f; Task 52's self-check (1e-8 on integrals) is the backstop.
Task 51: review: spec PASS, quality CHANGES (Important: substitution() emits "--" for negative endpoints, untested text; monotoneInS sampled, can miss a double reversal)
Task 51: minor (deferred): vertical piece chosen at a join undocumented; Newton stop near x=1 runs 100 iterations; tests lack a higher G-L moment, maxDegree clamp and >16-degree function; f re-sampled per degree.
Task 51: fix round 1/5 started (FIX_BASE c4bf28d, same implementer)
Task 51: fix round 1/5 (2 addressed pending re-review; commits 41c1c51)
Task 51: fix round 1/5 re-review: 1 addressed, 1 partly (breakpoints miss spline knots: reversal exactly at a knot reported monotone); new Important: same
Task 51: fix round 2/5 started (FIX_BASE 41c1c51, same implementer)
Task 51: fix round 2/5 (1 addressed pending re-review; commits df15936)
Task 51: fix round 2/5 re-review: addressed, no new breakage (commits df15936)
Task 51: minor (deferred): the knot-reversal test also passes on the old code (flat middle piece); a pure knot reversal test (0..3, 3..0, 0..3) would discriminate.
Task 51: complete (commits 0b44a48..df15936, review clean)
Task 52: started (base df15936, implementer Opus subagent, tier C)
User: stop after Task 52 (2026-10-09).
Task 52: implementer DONE_WITH_CONCERNS (commit 328ef7a; splineWallSelfCheck 34, splineWallRefusals 6; unit 75 suites 2498 passed; dev CLI reads the ?: text and matches evaluate)
Task 52: Ruling: a piece whose coefficient does not fit at 1e-10 with degree <= 16 is halved in s up to 5 times, each part still meeting 1e-10 - accuracy is not lowered and RD-11's "fitted per profile piece" allows sub-pieces - cost if wrong: longer field text than a refuse-or-raise-degree approach.
Task 53: Ruling (from Task 52): gravity field text can reach ~52k characters per component; Task 53 must check the emitted datafile loads in the CLI and record the sizes; if a limit bites, emit the fitted coefficients as named parameters or functions instead - cost if wrong: generated datafiles that the engine refuses.
Task 52: review: spec PASS, quality APPROVED
Task 52: minor (deferred): emitted text does not clamp s to the wetted range (evaluate does); high-end A anchor untested; numeric-gravity circulation not compared; comma-expression init at paramwall.cpp:149.
Task 53: Ruling (from Task 52 review): pass only the wetted face's profile to splineRevolutionField; flat end disks and hemispherical (vertical-tangent) ends are modelled as plane/sphere walls, not spline fields; clamp or guard s outside the profile range in emitted text - cost if wrong: refused or extrapolated fields on common tank shapes.
Task 52: complete (commits df15936..328ef7a, review clean)
Stopped after Task 52 at the user's request (2026-10-09). Next: Task 53.
```
