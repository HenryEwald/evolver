# Task 63a: dialog gizmo release gate

Base: `a3ee02996c999feba46fa41a8ea997f98328192f`. Only the Design workspace verifier changes; product code, engine/CLI, protocol, schema and templates are unchanged. RD-3 and redesign section 7 govern the Move/Rotate gizmo: release previews; OK/Enter commits one Undo; Cancel/Escape restores the document.

The old release-commit assumption caused Move/Rotate failures. It also made Ctrl+Z undo contact-angle setup, corrupting the later saved baseline. The expression refusal was attempted with a stale Move dialog open, although that refusal belongs to the no-dialog fallback. The revised route retains the natural fallback refusal, adds expression-preserving dialog preview/commit/Undo, and preserves independent geometry, keyboard Undo/Redo, expected document, save/reload, overwrite protection, contact/mesh, camera and History checks. Rotate starts from typed zero before the real quarter-turn gesture; the original 2-degree angular bound remains.

Final native gate (Windows 11, Qt 6.8.3/GCC 13.1.0, separate TDM-GCC 10.3 engine, exposed off desktop, NVIDIA hardware OpenGL):

| Route/check | Result |
| --- | --- |
| design-workspace | 127/127, exit 0 |
| design-commands | 285/285, exit 0 |
| design-layout | 163/163, exit 0 |
| design-datafile | 70/70, exit 0 |
| Full units, once | 90 suites, 2805 passed, 0 failed; CTest exit 0 |
| Native smoke | 6 -> 4.90465376266204, exit 0 |

The final four-route batch uses `-Parallel 1 -Retry 0`; no FAIL or retries. See `final-with-metadata-summary.txt` and `final-with-metadata-run.txt` for actual exits; `final/` contains raw files copied unchanged, including nested scale captures. Default Design workspace window/viewport DPR is 1.5, recorded in its checks. An independent 50 logical px Z displacement is 0.29661015046375833 mm; quarter-turn pixel quantization gives 90.300765991210938 degrees around positive Z. Added render/projection checks fix `1e-9 m`/`1e-6 mm` bounds before the first run; document comparisons remain byte-exact.

`original-a3ee029/` preserves the original 51 PASS/5 FAIL route and failed 26/27 focus partition unchanged. `attempt1/` (97/127) and `attempt2/` (121/127) retain failing development runs: camera framing/exposure, then Fit-before-view orientation and a fresh baseline save path were corrected. `attempt3/` is the first 127/127 pass. `final-summary.txt` is the successful batch before final self-review added DPR labels, cleared stale save diagnostics and tightened zero X/Y axis checks; the final-code batch is `final-with-metadata-summary.txt`.

`binaries-final.json` records final hashes; engine, CLI and unit hashes match `original-a3ee029/binaries.json` exactly. `original-hashes.json`, `artifact-hashes.json` and `copy-integrity.txt` record raw evidence integrity. Transcript whitespace is retained, including the smoke prompt's trailing space. Evidence is staged with command-local `core.autocrlf=false` to preserve raw bytes without changing repository settings. Route/explanation whitespace checks are reported separately from raw transcript whitespace.

No product defect or unresolved concern was established. No full release matrix, physics acceptance or packaging step was run; Task 63 consumes the reviewed correction and hashes.
