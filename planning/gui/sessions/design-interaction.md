# Design interaction additions after R7 approval

Requested 2026-10-11; decision D-179. Scope: keep finished sketches visible
in the 3D viewport, start a sketch by clicking a planar solid face, and add
draggable command-preview arrows to Extrude, Revolve and primitive dimensions.
The user explicitly confirmed planar support faces.

Implementation uses the existing Sketch face references, Design visibility,
CommandSession, previewDesign and applyDesignEdit. No engine, protocol, solver
or datafile format change. Every commit remains one Design Undo entry.

Required checks: pinned GUI and native build, gui-unit, real-window
design-interaction and affected sketch/Design routes, native CLI smoke,
window captures at requested factors 1/1.5/2, diff checks and a matching local
package. Keep failed first attempts. Final R7 release/branch acceptance remains
separate from these additions. See ../validation/design-interaction/checks.txt
for measured outcomes.

Completed 2026-10-11: 92 unit suites/2904 checks; nine affected native routes
1545/1545 with no retries; new interaction route 110/110 at each requested
factor 1/1.5/2; native build and CLI smoke; coverage 202/202 operational and
80/80 authoring; documentation, paths and diff checks. Captures include all
seven interaction states as unchanged originals and composited counterparts.
The matching package has 185/185 manifest entries and a passing 22/22 staged
runtime gate (actual GUI exit 0, Windows-only PATH). Installer selftest exits 1
at the existing-installation guard; install/uninstall and clean-machine checks
were NOT RUN. Existing installation untouched.

Current inventory is 114 routes; the complete final R7 matrix/branch check
remains pending. The prior approved 113-route packet is historical evidence,
not acceptance of this new binary.
