# Settings overhaul final validation (D-275, Task 34)

Date: 2026-12-14. Branch `settings-overhaul` at 96517395 (Tasks 1-33).
GUI build tree `build-settings` (Qt 6.8.3, MinGW-w64 GCC 13.1.0).
Route evidence stays in the ignored build trees; this file records the result.

## Unit tests

- The 12 settings suites pass.
- Full `evolver-gui-unit.exe` (no arguments): 416 suites, 13888 passed, 0 failed.

## Full regression batch

A full batch (181 routes) takes over 2 hours, so it ran in two parts.
All windows were placed off the desktop (`-qwindowgeometry ...+-4000+-4000`).

- Part 1, `build-settings/routes-final/`: the run was stopped by the 2-hour
  shell limit at route 150, so it printed no summary. The checks were scored
  per route from each `checks.txt`: 106 of 149 routes clean, 43 with FAIL
  lines, and `fluid-vanes` with 167 passes and no end line (timeout).
- Part 2, `build-settings/routes-final2/`: the 27 routes part 1 did not reach,
  with `qa-pairwise`. 21 PASS, 6 FAIL (`channel-authoring`, `evolve-drop`,
  `evolve-start`, `visual-overhaul`, `workspace-visual`, `qa-pairwise` 1 of 262
  cases).
- The routes this plan owns are clean: `settings` 173/173, `usability` 70/70,
  `numeric-settings` 218/218.

## Pre-existing or new

Each of the 50 failing routes was run again with a GUI built at the
merge-base 36138779 (= `main`), from a `git archive` of that commit so the
route expectations match the base. A FAIL line that also appears on the base
is pre-existing. Lines that differ only in a measured count, time or
temporary path were compared by hand.

Result: no failure is caused by the settings work.

- Same FAIL lines on the base (pre-existing): cad-convert, constraint-surfaces,
  design-interaction, design-layout, display, display-entry, evolution,
  external-io, fluid-walls, ide-port-arrays, ide-port-file-commands,
  ide-port-output, model, motion, section, session, tutorial, visual-styles,
  evolve-drop, evolve-start, workspace-visual, channel-physics, ui-sweep,
  qa-pairwise, channel-authoring, fluid-multiphase, sketch.
- More failures on the base than on this branch (the same checks with worse
  counts): ide-port-attributes, ide-port-debugger, ide-port-element-flags,
  ide-port-element-ops, ide-port-element-values, ide-port-integrands,
  ide-port-physical-settings, ide-port-quantity-methods, ide-port-references,
  ide-port-selectors, ide-port-strings, ide-port-targets, optional-builds,
  startup, second-order, memory-diagnostics.
- `fluid-vanes` reaches the 30-minute route timeout on both builds.
- Failed only in the loaded full batch and passed when run again with this
  branch's build: agent-attach 73/73, mcp-capture 73/73, research-ui 27/27
  (part 1 ran before `evolver-mcp.exe` was built in `build-settings`),
  critical-fill 39/39, visual-overhaul 69/69, presentation 1345/1345.

Known pre-existing failures already in the fix ledger: FIX-097 (visual-styles),
FIX-098 (ide-editor fold), FIX-099 (evolution), FIX-100 (motion). No new
ledger entry was needed.

## Package

`packaging/windows/stage.ps1 -GuiBuild build-settings -EngineBuild
..\evolver\build-native -Out build-settings/package -NoCad` succeeded:
`SurfaceEvolver-2.70a-win64-setup.exe`, 37294808 bytes, sha256
ec838e6240e3f757f4efbb27ab19cd1118b751668a4eb4f9c1054d58aad3d19c; 213 staged
files. The engine and CLI come from the main checkout's `build-native`
(TDM-GCC 10.3); this branch does not change them. The CAD component was not
staged (no OCCT helper in `build-settings`).

The installer selftest was skipped: an existing per-user install on this
computer blocks it, and installing over it is not done unattended.

## Numerics

Skipped. `24-numerical.py` needs Python, which is not installed. This branch
changes no engine, CLI or protocol source
(`git diff 36138779..HEAD -- src gui/protocol` is empty), so engine numbers
cannot differ.

## Executables

`bin/evolver-gui.exe`, `bin/evolver-gui-unit.exe` and `bin/evolver-mcp.exe`
match `build-settings/gui/bin/` (checked with `cmp`).
