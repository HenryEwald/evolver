# Open issues relay

Status: Ready to run. Suggested relay name is `open-issues`. Run it before the
[final release relay](2026-12-29-final-release-prompts.md), which certifies the result.

Copy the text between the two lines into the relay goal. The issue groups below it stay in
this file, and every session reads its group from here.

---

Resolve every open entry of `planning/gui/fix-ledger.md` in the Surface Evolver repository. The work is grouped in `planning/development/2026-12-30-open-issues-prompts.md` ("Issue groups"): 168 entries in 25 groups that share source files and a reproduction method. Work through the groups in order, across as many sessions as needed.

## Done means

Every listed entry ends in one of these states, with evidence linked from its Status line:

- **Verified**: the reproduction failed on the baseline build and passes on the fixed build, a neighboring case passes, and a permanent check covers it where practical.
- **Invalid** or **Duplicate**: a run or a cited source shows that the present behavior is right, or names the canonical entry.
- **Blocked**: only the user can move it. State the exact decision or resource needed. A difficult fix is not a blocker.

The relay is done when all groups are closed, the closing checks pass on a clean build of the final commit, and the summary is written. It is blocked only when every remaining entry is Blocked.

## Setup, first session only

1. Run `tools/development/session-start.ps1`. Create branch `claude/open-issues` from current `main` in a new worktree `../evolver-open-issues`. Work, build and commit only there. Other worktrees may belong to the user or another relay.
2. Build the engine and CLI (TDM-GCC, `build-native`) and the GUI, unit and MCP targets (Qt kit, `build-gui` with `EVOLVER_BUILD_MCP=ON`) using the commands in `AGENTS.md` and `gui/README.md`. Copy the Qt and MinGW runtime files into the worktree's `bin/`.
3. Keep a frozen copy of the unfixed engine, CLI, GUI and MCP server in the ignored `build-baseline/`. Never rebuild or replace it. Every reproduction and numerical comparison uses it.
4. Recount the open entries. On 2026-12-30 FIX-632 to FIX-640 were still uncommitted in the main checkout, where another session was adding to the ledger. If `main` lacks them, copy those entries into this branch and leave the main checkout alone. Add any that are new since 2026-12-30 to the closest group and drop any already fixed. Add owners for the unassigned open entries to `tools/development/ownership.json`, using the groups here.
5. Do group 1 (shared checks) before any fix.

`.relay/issue-ledger-fixes/` in the main checkout has helper scripts from the previous ledger relay. They contain fixed paths to the old worktree, so copy and adapt them.

## Working through a group

1. Read the ledger entries of the group and the source ranges they cite. Line numbers date from 85ecd5f9, so find the code by function name.
2. Write the reproductions for the whole group first and run them together on the baseline. FIX-513 to FIX-628 and FIX-632 to FIX-640 come from reading the source, and none has been run. Treat each as a claim: confirm it or mark it Invalid with the evidence.
3. Fix one cause at a time, with one commit per cause. Entries with the same cause share the commit. Name the FIX numbers in the message.
4. Close the group with one build, its checks from the table, the change-specific checks that `AGENTS.md` lists for the touched files, and the affected GUI routes from `tools/regression/check.ps1 -Plan`.
5. Update the ledger statuses, put compact evidence in `planning/gui/validation/open-issues/<group>/checks.txt`, copy the changed executables to the worktree's `bin/`, and rewrite the handoff.

Run independent reproductions and checks at the same time, at most eight processes, each engine with `-p1`. Run timing measurements and routes that need the keyboard alone. Send long output to a log in an ignored build folder and read only the errors and the last lines.

## Rules

- Accuracy comes first. Where a fix changes a number, show which value is right: an exact solution, a finite difference of the energy, or an independent calculation. Agreement between two builds is not proof. Report energies and constraint residuals before and after with identical commands.
- Results must not change for models that do not touch the defect. Compare the CLI samples with the baseline, and require the same digits at every thread count.
- If code and manual disagree, find out which is intended before changing either. Changing the meaning of a documented method, a default or a file format needs the user: record both options and a recommendation, mark the entry Blocked and go on.
- Never loosen a tolerance, remove an assertion or accept a new baseline to make a check pass. For an intermittent failure, find the cause. A passing retry is not a fix.
- Generated files `lexyy.c` and `ytab.c` are edited together with their sources. A new datafile or setting must also be dumped and reloaded.
- Record new defects in the ledger. Fix one here if it is in the group's files or blocks an entry. Otherwise add it to the closest group.
- GUI test runs must not take over the cursor or the screen. Leave the installed Surface Evolver alone. Do not run `packaging/windows/selftest.ps1` on this PC, because it installs and removes the same application.
- After two failed attempts at one entry, return to the last good commit, record what was tried, continue with the rest of the group, and come back once with a smaller reproduction before calling it Blocked.
- Merging to `main`, pushing, packaging, publishing and installing belong to the user.

## Session handoff

Record the branch and commit, groups closed, the entry in progress with its reproduction command, decisions with reasons, entries blocked on the user, and the next exact command. Run `git diff --check` and `tools/development/session-close.ps1` before ending. Leave the tree committed.

## Closing checks

On a clean build of the final commit run the CLI smoke check, the threaded Hessian check, thread determinism, `scripts/perf/gate.ps1 -Level phase`, all unit suites, MCP conformance, `consistency.ps1`, `layout.ps1` and all GUI routes that need no permission. Compare every failure with the baseline. Write `planning/gui/validation/open-issues/summary.md` with the counts per state, each number that changed and why, blocked entries with the decision needed, and the checks not run. Then set the relay status to done.

---

## Issue groups

Groups are ordered by shared tools first, then crashes and lost data, then wrong numbers, then
the desktop application. Groups in one row of "Can run beside" touch different files.
Close documentation entries with the code of their group, so the manual describes the fixed behavior.

### Engine

| # | Group | Entries (FIX-) | Main files | Check |
|---|---|---|---|---|
| 1 | Shared checks | none | new `scripts/method-check.py` | See "Shared checks" below |
| 2 | Crashes and memory | 466 470 471 512 473 | `trirevis.c` `hessian.c` `fixvol.c` `solve.c` `lexinit.c` | One small model per crash, plus `solve-check`, `hessian-check` |
| 3 | Dump and reload | 526 568 603 604 | `dump.c` `evalmore.c` `lexinit.c` `lexinit2.c` | `dump-check`, `settings-check` |
| 4 | Phases and tensions | 606 607 608 609 | `lexinit.c` `lexinit2.c` `evalmore.c` `storage.c` | Two files loaded in sequence, `settings-check` |
| 5 | Film popping: lost or wrong topology | 613 614 617 618 620 621 622 624 | `popfilm.c` | Mesh consistency after each pop, `meshcache-check` |
| 6 | Film popping: choice, counts and energy | 610 611 612 615 616 619 626 708 709 710 | `popfilm.c` `verpopst.c` `command.c` `evalmore.c` | Rotated copies of one film, counters against the mesh |
| 7 | Lagrange control points | 625 627 628 711 712 713 714 | `model.c` `storage.c` `popfilm.c` | `simplex-check`, order changes with fixed corners and constraints |
| 8 | Gravity quantities and moduli | 513 514 515 516 517 703 706 | `quantity.c` `method3.c` `lexinit2.c` `evalmore.c` | `method-check` |
| 9 | Constraint residuals and current values | 518 519 520 521 485 506 467 700 701 715 720 722 729 733 737 | `calcforc.c` `quantity.c` `iterate.c` `bridge.c` | `iterate-check`, `content-check`, published state against `print` |
| 10 | Torus, pair and scalar methods | 522 523 524 525 527 | `quantity.c` `method1.c` `method4.c` | `method-check` in a skewed cell |
| 11 | Functions and constraint Hessian | 528 545 546 468 718 719 | `eval_all.c` `eval_sec.c` `evaltree.c` `evalfast.c` `hessian3.c` | `formula-check`, `inverse-check`, `hessian-check` |
| 12 | General integrals and attributes | 632 633 634 635 636 637 638 639 640 702 704 707 721 726 727 738 | `method1.c` `method3.c` `stringl.c` `quantity.c` `eval_all.c` `eval_sec.c` | `method-check` in 3D, 4D and 5D, both orientations |
| 13 | Knot energies: edges and vertices | 529 530 531 532 535 536 537 538 539 542 543 716 717 723 724 739 | `knot1.c` `knot2.c` `knot3.c` `quantity.c` | `method-check` with dilation |
| 14 | Knot energies: facets and pairs | 533 534 540 541 544 725 | `knot1.c` | `method-check` with dilation |
| 15 | Elastic methods | 547 548 549 550 551 552 553 554 555 556 557 558 559 705 | `method3.c` `method4.c` `method5.c` `modify.c` | `method-check`, `orientation-check` |
| 16 | Klein and metric models | 560 561 562 563 564 565 566 567 576 577 578 579 728 | `klein.c` `metric.c` `filml.c` `lexinit2.c` | Exact hyperbolic lengths and areas, thread determinism |
| 17 | Wulff shapes and lens | 569 570 571 572 573 574 575 730 731 | `wulff.c` `filml.c` | Two files loaded in sequence, exact cap energies |
| 18 | Symmetry groups and wraps | 580 581 582 583 584 585 586 587 588 589 732 734 | `quotient.c` `dodecGroup.c` `khyp.c` `quantity.c` `registry.c` | Group identities, `method-check` across a wrap |
| 19 | String curvature and torsion | 590 591 592 593 594 595 596 597 598 599 600 601 602 605 623 735 736 | `sqcurve.c` `sqcurve2.c` `knot2.c` `quantity.c` | `curvature-check`, `method-check` on open, closed and periodic strings |

### Physics, application and tests

| # | Group | Entries (FIX-) | Start in | Check |
|---|---|---|---|---|
| 20 | Fluid solves | 488 509 631 475 740 741 | `gui/fluid/generator.cpp`, the inclined drop, corner and circle cases | `fluid-physics`, `channel-physics` by group, `tutorial-p5` |
| 21 | Design workspace and export | 481 503 507 508 510 480 | `gui/fluid/`, `datafiledoc.cpp`, `sweeppanel.cpp` | `design-workspace`, `fluid-walls`, `fluid-sweep`, `stl-export` |
| 22 | Evolve panels, settings and sketch | 479 483 484 486 487 630 | `evolution.cpp`, `learnwindow.cpp`, Stability panel | `critical-point`, `evolution`, `settings`, `learn`, `sketch-tools` |
| 23 | Tutorials: coach and maker | 478 482 491 492 500 | `gui/tutorial/` | `tutorial-coach`, `tutorial-practice`, `learn-maker` |
| 24 | Control help and agent tools | 349 477 496 497 498 504 499 502 | help catalog, `gui/mcp/` | `control-help`, `agent-drive`, `agent-attach` |
| 25 | Test tools | 474 489 501 511 629 742 743 744 745 746 | `verify_learnwalk.cpp`, `test_mcppool.cpp`, method catalog | Each failing check 10 times, alone and under load |

### Can run beside

The relay works in one tree, so run groups in order. If you split the work into several
worktrees, these sets do not share main files:

- 5, 13 and 17
- 6, 15 and 18
- 14, 19 and 23
- 21, 22 and 24

Never run two groups that both list `quantity.c` side by side.

## Shared checks

Most entries of groups 8 to 19 are one of a few faults. Write one script,
`scripts/method-check.py <evolver>`, that takes a small datafile and tests:

1. **Same value in every pass.** A quantity reads the same after a value, force and Hessian pass.
2. **Force against energy.** Central differences of the energy at two step sizes match the force.
3. **Hessian against force.** Differences of the force match the Hessian, and the matrix is symmetric.
4. **Modulus.** Doubling the method modulus or the quantity modulus doubles the contribution, and zero removes it.
5. **Conversion.** `convert_to_quantities` and the inline and named declarations give the same result.
6. **Symmetry.** Translation, rotation and element reversal leave the energy unchanged, and dilation scales it by the documented power.
7. **Reload.** A dump loaded into a new process, and into one that held another model, gives the same value.
8. **Threads.** `-p1`, `-p2` and `-p8` give the same digits.

First run it on methods without open entries, such as `edge_length`, `facet_area` and
`gravity_method` declared inline, to show that the script itself is right. Then confirm that it fails
on the baseline for FIX-516 and FIX-536. Each group adds its own models to it. The whole script
should finish in about a minute, so it can run after every engine change.

## Notes on single entries

- **FIX-468**: `edge_content_hessian()` in the same file has the term that is missing here.
- **FIX-485 and FIX-506**: both are published values that are old but shown as current. Decide one rule for when `bridge.c` may call a value current.
- **FIX-488**: when it is fixed, take the step `rim` out of the tutorial `pendant`.
- **FIX-501 and FIX-511**: probably one cause. The walk goes on after any finished command, not after its own.
- **FIX-509**: `gui/tutorials/corner/corner.fe` shows the workaround with two constraints for each corner vertex.
- **FIX-565**: compare thread counts under load. A single passing run does not disprove a race.
- **FIX-629**: check that the new Hessian entry of `gap_energy` is right before generating the catalog again.
- **FIX-631 and FIX-475**: test the engine from before the speed work (`d6a13771`) to learn whether that work caused them. Both need a cause, not a new reference value.
