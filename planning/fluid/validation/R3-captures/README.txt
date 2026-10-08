R3 review bundle assembled after scoped review of 1177242 (Extra Task 31d)
Current capture review: approved by the user on 2026-10-07.
After the explicit refreshed-capture approval request, the user replied:
"Looks good, what is next?" Approval covers this refreshed R3 capture bundle
with the capture types, provenance and limitations recorded below. Supplemental
compositions retain that label; approval does not make them live screenshots.
This adds no execution evidence and approves no unverified behavior, whole
branch or merge. No image approval is inferred from automated checks.

Current visual review sets
 design-layout/: Browser empty/nonempty/folded/scrolled/restored states,
  origin/axes orbit and zoom, plane picking/hover, Dark/Light/System planes,
  three window sizes, constrained layout and Sketch tab. Nominal scale 1,
  scale-1.5/ and scale-2/ are included.
 design-start/: empty startup window at nominal scale 1. The startup route
  supplies no separate DPI captures; DPI coverage is layout and sketch.
 sketch/: perpendicular, diameter expression and solved diameter, three
  sketch window sizes, CREATE/CONSTRAINTS/DIMENSION menus and popup grabs.
  Nominal scale 1, scale-1.5/ and scale-2/ are included.

Capture types (recorded per file in provenance/copy-sha256.csv)
 Plain PNGs: ordinary unmodified widget/window grabs. Top-level grabs may
  omit GL/QPainter annotations; they do not substitute for raw framebuffers.
 *-viewport.png: ordinary viewport widget grabs.
 *-framebuffer.png: actual raw GL framebuffer, without sibling overlays.
 *-composited.png: SUPPLEMENTAL COMPOSITION of actual framebuffer and sibling
  overlays. These are not ordinary live full-window screen captures.
 usability-popup-*.png: direct QMenu widget grabs.
 No image was generated, edited, resized or recomposited in this assembly.

Provenance: fresh sketch (all three scales)
 Source directories under planning/gui/validation/:
  extra31b-fix1-palette-final/sketch
  extra31b-fix1-palette-scale1.5/sketch
  extra31b-fix1-palette-scale2/sketch
 Tested executable source corresponds to fix commit
  11772425aa3e6a3074ff29187b5c7657b5099824. Exact built worktree delta is
  provenance/palette-built-source.diff against base in palette-base.txt:
  7d246f6dbf54048b1ad9e7e4e48a24af43e72877.
 Delta SHA256: 8FC23675168A02BC7CC88D26113EA91BCB1E208F1331B797604A79764D460E33.
 Snapshot predates only documentation/count/summary edits; no executable
 source changed afterward. See palette-hashes.txt for file hashes.
 GUI SHA256 6AE7F1DF335D5948190F47F61811F99B4B3FC84F0C944E99604D4D753142F9E6
 Unit SHA256 3D00703D88A9FE97F43917DA1C3BC355CA9BFEB2A6094E8A91E50C2CA7027080
 Engine SHA256 AA0608CCA3EAEB00AA0C0B75DD958C0D7842D22C7BDA2ADFBED4B5F855E91FC3
 CLI SHA256 D1F94FFE25383B47891D5894B43EDB96521AE5DB01FD1656F654C4D4A91A44CA
 Actual sketch checks: full 459/459 PASS, focused scale 1.5 261/261 PASS,
  focused scale 2 261/261 PASS; exit 0, no runner retry. Final full units:
  53 suites, 1379 passed, zero failed (existing evidence, not rerun here).
 The final sketch was a new code run after a failed pre-palette batch;
  it is not a silent retry of unchanged failing code.

Provenance: layout and startup (prior-palette code, retained unchanged routes)
 Sources: planning/gui/validation/extra31b-fix1-final/design-layout and
  planning/gui/validation/extra31b-fix1-final/design-start.
 Tested source: provenance/pre-palette-source.diff against 7d246f6 above.
 Delta SHA256: 3F495E8FC1E6E462E667FB1666234133019E601CD6E98ABC998F8B5991A4FA8E.
 GUI SHA256 5B7D94A4FE5FAB037732FDE92FD01E3D67C0450728A59C85149AE87B095FF499
 Unit SHA256 58118615512292ABB9AA1F84D590E35A1EC2D6E73F65508A60F162D030BFB4B8
 Engine/CLI hashes are the same as the fresh sketch set; full hashes are
  provenance/pre-palette-binary-hashes.txt.
 Actual layout 163/163 PASS (includes scale 1.5 and 2 children), startup
  10/10 PASS; no retry. This batch's sketch FAILED 430/438. Failed checks
  are retained in historical/extra31b-fix1-pre-palette-failed-sketch-checks.txt;
  full raw failure tree remains at its source, untouched. Layout/startup
  do not exercise the palette callback subsequently changed and were not
  repeated; these are not final-palette test claims.

Fresh hardware for both sets: RTX 4080 SUPER / OpenGL 4.6.0 NVIDIA 591.86,
Windows, real exposed windows off desktop, no offscreen/minimal/software GL.
All existing commands/results are in the copied provenance summaries and
checks.txt files. No build, test or route was rerun for this documentation task.

Historical checkpoint (not current revision captures)
 historical/task30-final/design-layout and design-start preserve all 26
  former same-name files before replacement. Original paths were
  build-21-gui/task30-final/design-layout and design-start. Reported original
  checks were 84/84 and 10/10; no retry in that final run.
 design-datafile/ is unchanged historical Task 30 review fix 1 evidence at
  revision 33c7785 (66/66 PASS without retry). Original directory was
  build-21-gui/task30-review-fix1/design-datafile.
 Hardware: historical RTX 5070 Laptop / OpenGL 4.6.0 NVIDIA 592.01.
 Original build directories are absent in this checkout. Historical binary
  hashes and exact task30-final source revision are not recovered; the R3
  report's original copy-match statement is historical, not a fresh claim.
 Retained historical files are hashed against the committed checkpoint
  at 1177242. No new datafile, numerical or CLI rerun is claimed.
 Original Task 31a report/brief and original Task 31b report/brief and user
  capture approval are unavailable. The Task 31b recovery metadata and scoped
  fix review do not establish whole-branch acceptance. Earlier failures in
  planning/gui/validation/extra31b-before, extra31b-iteration3/4 and
  extra31b-final-regressions (layout focus failure) remain untouched.

Copy verification
 provenance/copy-sha256.csv lists every copied/retained evidence file, source,
  type and destination SHA256. All 209 new copies were compared to their
  sources immediately after copying; all 24 historical datafile files retain
  their committed bytes. Historical archived files retain committed bytes.
 Copy verification describes evidence integrity; the user capture approval
 recorded above is separate from automated checks.
 Standard git diff --cached --check flags inherited trailing spaces and blank
 EOF lines in raw logs/source snapshots. They are retained byte-identical;
 core.whitespace=-blank-at-eol,-blank-at-eof distinguishes these from other
 diff defects.
