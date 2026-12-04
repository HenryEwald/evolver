# Button roles (D-252): evidence

This folder holds the before and after captures for the button redesign, the
pre-change Design ribbon baselines used by check (e), and the route results in
[checks.txt](checks.txt).

## Environment

Every check here ran on Linux. This is diagnostic evidence, not the native gate.

- Ubuntu Qt 6.4.2 with the scratch shims this repository's Linux stand-in
  needs (Qt version pin, `colorScheme`, announce and a few 6.5+ calls). The
  shims live outside the repository.
- Xvfb with the **xcb** platform and Mesa llvmpipe: a real X window, never the
  offscreen or minimal platform.
- Scale 1 runs at 1600x960. Scale 2 runs use `QT_SCALE_FACTOR=2` on a
  3400x2100 Xvfb screen.
- Every route ran with a fresh `XDG_CONFIG_HOME`, so saved layouts from earlier
  runs could not change what a route sees.
- Routes ran through `planning/gui/validation/run-routes.sh`, one GUI process
  per route, with the same arguments `regressions.ps1` uses.

The native Windows kit (Qt 6.8.3 with MinGW 13.1.0, TDM-GCC 10.3) is not
available here, so `regressions.ps1`, the native builds and the `bin/` copies
are blocked (see "Blocked" below).

## Captures

There are eight surfaces in Dark and Light at scale 1 and 2, named
`<surface>-<scheme>@<scale>.png`. The tutorial footer is cropped from the
whole player, which is also kept as `tutorial-player-*`. On the lesson's first
page the footer holds Start and Close.

| Surface | Before | After |
|---|---|---|
| Evolution panel | [dark@1](before/evolution-panel-dark@1.png) | [dark@1](after/evolution-panel-dark@1.png) |
| Stability › Perturb | [light@1](before/stability-perturb-light@1.png) | [light@1](after/stability-perturb-light@1.png) |
| Design study card | [dark@2](before/design-study-card-dark@2.png) | [dark@2](after/design-study-card-dark@2.png) |
| Tutorial player footer | [dark@2](before/tutorial-footer-dark@2.png) | [dark@2](after/tutorial-footer-dark@2.png) |
| Tutorial player (whole) | [dark@1](before/tutorial-player-dark@1.png) | [dark@1](after/tutorial-player-dark@1.png) |
| Dialog (Display › Show expression) | [light@1](before/dialog-show-expr-light@1.png) | [light@1](after/dialog-show-expr-light@1.png) |
| Editor find bar (Replace shown) | [light@1](before/editor-find-bar-light@1.png) | [light@1](after/editor-find-bar-light@1.png) |
| Design ribbon (reference, unchanged) | [dark@1](before/design-ribbon-dark@1.png) | [dark@1](after/design-ribbon-dark@1.png) |

The table links one variant of each surface. All four variants of each are in
[before/](before/) and [after/](after/).

**How they were made.** Both sets come from one capture block,
`ButtonRoleEvidence` in `gui/verify_visualstyles.cpp`, which runs inside
`--verify-visual-styles`.

- **After** images come from the final build of this branch.
- **Before** images come from the untouched pre-change source. The only
  addition to it was that same capture block, compiled into a scratch build
  that captured and exited. That build was never committed.

Before grabbing, the block floats the Stability dock at 520x640 and the
Tutorial dock at 380x600, so each grab shows the whole panel rather than the
room the window left it. At 380 px the Perturb button row already scrolled
sideways before the change.

**Ribbon baselines.** `baseline/xcb/design-ribbon-{dark,light}@{1,2}.png` are
the pre-change build's Design ribbon captures; they are identical to the
`before/` ribbon images. Check (e) compares against
`baseline/<platform>/`. Only `xcb` has a baseline, so **(e) fails on
Windows until a pre-change `windows` baseline is recorded** with the native
kit.

## The check

`--verify-visual-styles` runs the D-252 check right after "real cube snapshot
ready". It checks:

- **(a)** Every visible QPushButton outside the reference surfaces has a role.
- **(b)** Every enabled role text state is at least 4.5:1 by
  `Theme::contrast`, in Dark and Light.
- **(c)** There is at most one primary per dock or window.
- **(d)** The icon box and the label's ink are 3-8 px apart, and the icon and
  label group is centred within 2 px. Left-aligned list rows are exempt from
  centring. To measure, the check paints the button's own icon geometry solid
  magenta, grabs the button, and finds the icon box and the label ink.
- **(e)** The Design ribbon is pixel-identical to the pre-change capture. The
  one exception is the ink inside the Apply and open Evolve alias button. That
  button's white-on-accent text was 2.9:1 in Dark and now uses the primary ink
  (D-252), so its pixels change. The check also asserts that the alias's box is
  unchanged.

The checks sweep both schemes across:

- each Evolve rail panel;
- every Stability tab;
- the show_expr dialog;
- the tutorial player;
- the Editor, with the find bar open;
- each Design dock.

The run covered 735 visible QPushButtons, 865 role buttons and 791 icon and
label measurements. Per-button measurements are written to
`button-roles-measurements.txt` in the route's output folder.

## Results

Full output is in [checks.txt](checks.txt). Every button-role check passes at
scale 1 and 2. Every other route either passes or fails exactly the checks the
untouched baseline fails in this environment, with the same check names.

| Route | Before (baseline) | After |
|---|---|---|
| visual-styles, scale 1 | n/a (check added here) | 221/234; all 124 button-role checks pass |
| visual-styles, scale 2 | n/a | 221/234; all 124 button-role checks pass |
| visual-fixes | 507/511 | 507/511, same failures |
| usability | 64/68 | 64/68, same failures |
| layout | 12/13 | 12/13, same failure |
| workspace-visual | 219/231 | 219/231, same failures (sizes below) |
| workspace-navigation | 178/178 | 178/178 |
| design-layout | 162/170 | 162/170, same failures |
| critical-point | 64/69 | 64/69, same failures |
| tutorial | 61/61 | 61/61 |
| tutorial-author | 29/29 | 29/29 |
| tutorial-exercise | 64/64 | 64/64 |
| tutorial-practice | 70/70 | 70/70 |
| tutorial-tube | 60/61 | 60/61, same failure |
| qa-forms | 11/11 | 11/11 |
| qa-inventory | 21/21 | 21/21 |
| qa-explore | 9/10 | 9/10, same failure |
| gui-unit | n/a | 301 suites, 10529 passed, 28 failed (see below) |
| engine smoke (`cmake -P scripts/smoke.cmake`) | | passed |

The environmental failures are the same on both builds:

- a native or hardware-GL window;
- the VP1 and background probes;
- hidden-facet fills;
- frame-rate floors;
- the 200% 800x480 window minimums;
- the Design layout at 1.5 and 2;
- the Stability mode checks;
- the CLI reference;
- the qa-explore outside findings;
- the event-loop block probe.

**gui-unit.** The 28 failures are the Windows byte and SHA-256 baselines:

- fluidSiEmissionCompatibility, 13 failures;
- generatorGradient, 14 failures;
- fluidZeroVaneEquivalence, 1 failure.

These are the same 28 recorded in `validation/gui-review/checks.txt` and
`validation/tutorial-practice/checks.txt`. The new `themeButtonRoles` suite
passes (74 checks).

**workspace-visual minimum sizes.** The 200% 800x480 cases already failed on
the baseline, because the window's minimum exceeds the screen. The redesign
leaves them no worse where they fail:

| 200% case | Baseline minimum | After |
|---|---|---|
| Editor | 821x446 | 820x449 |
| Evolve | 605x497 (and 605x488) | 605x495 (and 605x486) |
| Primary panels grow the window to | 800x497 | 800x495 |

The Editor's height is 3 px taller and still fits the 480 px screen. Its width,
which is the dimension that fails, is 1 px narrower. Getting there needed two
fixes:

- Status-bar role buttons drop their minimum height. The bar had grown from
  28 to 33 px, because QStatusBar also sizes itself from hidden permanent
  widgets.
- The Editor's Problems filters and Search scope segments now wrap.

## Blocked here

- **Native Windows builds, `regressions.ps1` and the native real-window
  routes.** The pinned kit is not available in this container. Run them on
  the Windows machine before merging.
- **`bin/` copies.** No Windows executable was built, so nothing in `bin/` was
  updated. The executables there predate D-252.
- **The Windows ribbon baseline for (e).** Record
  `baseline/windows/design-ribbon-*.png` from a pre-change native build. Until
  then (e) fails natively by design.
- **Installer hashes.** The GUI executable changes, so the recorded installer
  package hashes are invalidated and must be regenerated.
