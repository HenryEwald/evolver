# Visual audit handoff: Design and Explore / Evolve

Fixed by D-211 (visual audit fix plan); see VF1-VF6 receipts.

Audit date: 2026-10-18. Baseline: `zero-vanes` at `1443092d`, initially clean.
Scope is the native Qt **Design** and **Explore / Evolve** workspaces, including
Design sketching. The **Author** workspace is excluded. This is an audit and
proposal set; no product fixes or new accepted design decisions were made.

## Open the deliverables

- [Illustrated review document](../../../../build-visual-audit-20261018/visual-audit.html):
  21 findings, 34 embedded evidence images, filters, click-to-enlarge screenshots,
  reproduction steps, fix directions and acceptance criteria. The finding
  evidence is self-contained, so this HTML can be shared on its own.
- [Full text report](REPORT.md): all observations and limits, about 5,900 words.
- [Screenshot gallery](../../../../build-visual-audit-20261018/gallery.html):
  245 PNGs, including scale repetitions and detail crops. Keep the capture folder
  beside the gallery when sharing it.
- [Collection receipt](../../validation/visual-audit-20261018/checks.txt).

## Read the smallest useful context

Start with this file, then open only the issue notes in the selected row below.
Each note is independent and includes its evidence filenames, source entry
points and acceptance criteria. Do not load the full report, raw manifests,
all screenshots or historical planning logs into the next implementation
session. Open one screenshot showing the defect and its comparison image when
needed. Paths in issue notes are repository-relative; line numbers are audit-time
navigation hints, not verified root causes unless the note says so.

Read `gui/AGENTS.md` and the relevant architecture/decision sections before
implementing. Preserve D-003 engine authority, the shared dispatcher, Design
Undo, the local Design camera, the accepted ribbon/Browser overlay structure
(D-174/D-176), and D-207/D-208 vane/sweep provenance rules. Recommendations here
do not supersede those decisions.

| Batch | Load these small issue notes | Concrete outcome |
| --- | --- | --- |
| A: report ownership | [VA-01](issues/VA-01.md), [VA-04](issues/VA-04.md), [VA-15](issues/VA-15.md) | New documents cannot inherit an apparently current report/status; applied-model values are named. |
| B: readable forms | [VA-02](issues/VA-02.md), [VA-07](issues/VA-07.md), [VA-08](issues/VA-08.md), [VA-12](issues/VA-12.md) | Gas fields, report units, Fluid setup and derived constraints fit the normal dock. |
| C: Apply framing | [VA-03](issues/VA-03.md) | Apply preserves a visible local Design scene; Fit is no longer a recovery step. |
| D: canvas context | [VA-13](issues/VA-13.md), [VA-14](issues/VA-14.md), [VA-21](issues/VA-21.md) | Sketch context is explicit; Browser, palette, hints, Section and HUD avoid collisions. |
| E: theme/chrome | [VA-05](issues/VA-05.md), [VA-06](issues/VA-06.md), [VA-19](issues/VA-19.md) | Light icons refresh; selected history labels have contrast; Search has spacing. |
| F: Explore layout | [VA-09](issues/VA-09.md), [VA-10](issues/VA-10.md) | Core task controls are visible and explanations fit without two-axis scrolling. |
| G: workflow polish | [VA-11](issues/VA-11.md), [VA-16](issues/VA-16.md), [VA-17](issues/VA-17.md), [VA-18](issues/VA-18.md), [VA-20](issues/VA-20.md) | Resolve task-tab/panel semantics and agree small vocabulary/hierarchy changes before broad restyling. |

Do A, B's VA-02, and C first. Those are the three P1 findings. There are also
13 P2 and five P3 findings. Sixteen findings are screenshot-confirmed;
five are explicitly labelled design recommendations. Resolve shared causes
together, but validate each affected surface.

## Essential reproduction facts

The most consequential sequence is: open sessile-drop template, save, Apply,
short Solve, Update report, then open the zero-vane template **without Apply**.
The report retains Drop/Plate rows, its displayed lengths change with the new
unit context, Study retains the old solve message, and the footer shows the old
applied model's values. Historical numbers need explicit provenance; this audit
does not establish a new physical calculation or a solver error.

For framing: Fit a drop, save and Apply. Geometry disappears while the Browser
still counts 4108 display triangles. Fit restores it. The focused before/after/
recovery screenshots are in VA-03; do not assume the camera mutation site is
already proven.

Environment: Windows, Qt 6.8.3, existing pinned MinGW GUI objects, real native
engine, NVIDIA RTX 4080 SUPER. Review sizes are logical pixels: 1280x800,
1600x960, Design compact 1000x768. Windows display scale is 150%; requested Qt
factors 1 and 2 produce **actual DPR 1.5 and 3**. Do not call these DPR 1 and 2.
The unmodified startup capture is separate from the forced-size review states.

## Continue and verify

For a fix, follow the normal GUI build/real-window/regression requirements in
`gui/AGENTS.md`; an audit capture succeeding is not a functional acceptance gate.
Use the existing design layout/commands/start, results/templates/vanes,
chrome/layout, section/sketch, and affected Explore routes as appropriate.
Keep exact engine numbers and CSV precision even if display formatting changes.
Do not trigger recomputation merely to refresh a UI.

Raw captures and the disposable audit driver are untracked under
`build-visual-audit-20261018/`. The driver was linked from a **copied** object
archive; the normal executable and source were untouched. Its reused
`--verify-design-layout` entry is a capture-only harness, not the production
design-layout regression. `scale1/`, `scale2/`, `focus/` each contain a manifest
and log. The unmodified `--verify-design-start` route passed separately.

Remaining audit gaps: full seed-sweep progress/Stop and populated sweep tables,
all templates, cold Light launch, clean-settings startup sizing, monitor moves,
keyboard/accessibility and long/error/prompt states. The unusually tall startup
capture and `Input needed (file_name)` footer need independent reproduction
before being promoted to confirmed defects. No full numerical suite or release
package validation was performed for this documentation task.
