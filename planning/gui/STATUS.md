# Integrated GUI implementation status

Updated: 2026-09-17

## Current state

Phase **08 - Geometry capture** is **complete**. The real engine captures one
complete display snapshot through the existing `graphgen()` pipeline
(`src/geomsnap.c`) and publishes it as the frozen `evolver-primitives-v1`
encoding at the same `READY_MAIN`/`NO_MODEL` owner boundary as the state
snapshot, directly after it. Coordinates are in model display space - after
every model-dependent step graphgen performs, including torus wrapping or
clipping, symmetry copy expansion, slice and clip planes, tessellation and the
homogeneous normalization, and before the interactive camera the device
backends apply themselves - so clipping, wrapping, symmetry and projection have
exactly one audited boundary and the GUI repeats none of them. Every primitive
carries its packed oriented source element ID, its corners' packed vertex IDs
and the `view_transforms[]` copy index; a non-finite coordinate drops the
primitive and is counted. The manifest declares the primitives a rendering
approximation, so authoritative numbers stay on the phase-07 state route.
`graphgen`'s device callbacks now live on a shared balanced stack that
`kb_error`'s recovery targets unwind, which both makes a partial capture
unpublishable and fixes a real pre-existing CLI defect where a recoverable
error left an exporter installed as the screen device. The geometry payload is
frozen in [protocol.md](protocol.md) and
[schema.json](../../gui/protocol/schema.json) as D-026 to D-028; the v1
envelope is unchanged and `opaque-v1` stays fixture-only. The Qt client
validates and retains the transaction but renders nothing: the viewport scene
and the model tree remain labeled fixtures. See [session 08](sessions/08.md).

Phase **07 - Authoritative state** is **complete**. The real engine publishes a
complete `state_snapshot` at its `READY_MAIN`/`NO_MODEL` owner boundaries and in
answer to a safe-boundary `query_state`: element counts, energy, area, scale,
per-body volume/pressure/target, parameter and named-quantity metadata, and
capability enablement derived from `web` and the compiled options. Every
authoritative REAL is a round-trippable decimal string with `real_format`
metadata and explicit `nan`/`+inf`/`-inf` spellings. The snapshot path reads
`web` through the ordinary accessors and never calls `recalc()` or
`calc_content()`; stale stored values are reported, not repaired. The state
payload is frozen in [protocol.md](protocol.md) and
[schema.json](../../gui/protocol/schema.json) as D-025; the v1 envelope is
unchanged. The Qt inspector now shows published values and marks unapplied edits
pending; four menu actions are enabled strictly from the published capability
map. The model tree and the central scene remain labeled fixtures. See
[session 07](sessions/07.md).

The earlier blocked attempt at phase 08 and
[its prerequisite check](validation/08-prerequisite-07.txt) are retained in
[session 08](sessions/08.md).

Phase **06 - Input modes, errors, and Stop** is **complete**. Real native Qt
and native/WSL engine checks cover continuation, value, graphics and nested
subshell prompts, nested READ, recoverable errors, Stop during a long run or
pending prompt, crash restart, and startup failure. Stop acknowledgment and
cancelled completion are distinct. See [session 06](sessions/06.md).

Phase **05 - Real command bridge** is **complete**. The native Qt console
executes startup/load, `g 10`, `r`, `g 10` through the real isolated C interpreter,
receives completion at verified owner boundaries and closes with acknowledged
engine exit. Three real Windows/Intel hardware OpenGL runs pass: supplied model,
NO_MODEL filename reply, and a Unicode working directory/model/search path.
Protocol v1 remains frozen; phases 01 through 04 retain passing evidence.

Native and supported WSL CLI build/smoke/cube checks pass without Qt. Energies,
counts, body volume and pressure match the retained p1 baseline at printed
precision. Real-engine harnesses pass multiline/chunk/MOREIN, READ, redirection,
error recovery, load, q boundaries and disconnect checks. A native LOAD recovery
crash was reproduced in the CLI and repaired within its pure C main boundary.
Actual forced GUI-parent termination also passes Windows engine job cleanup.

The model tree and scene remain labeled fixtures; the inspector now shows
authoritative published state (phase 07). Real model geometry arrived in phase 08.
See [session 05](sessions/05.md), [validation](validation.md) and
[coverage](../../gui/bridge-coverage.csv).

Repository baseline: `fefab06e250a6cf7f359af7e47152dabb0f53368`
(`fefab06`). Pre-existing untracked GUI planning files and Claude configuration
were preserved.

## Gate summary

| Gate item | Result |
| --- | --- |
| Phase-01 supported baseline | Pass after 01a; preserved binary and two raw runs of all seven fixtures are recorded. `simplex3` reproducibly exits 139 after its load capture and is explicitly retained as a baseline defect. Phase 07 loaded and evolved `simplex3.fe` cleanly on the native CLI and native engine, so that defect did not reproduce there; the phase-01 entry is retained as recorded and was not re-audited. |
| Pre-change native diagnostics | Pass; missing GLUT include/library and obsolete `alloc.h` were captured before edits. |
| Native headless build | Pass; TDM-GCC 10.3.0, `x86_64-w64-mingw32`, default `REAL=double` and 32-bit element IDs, no METIS. |
| Native cube load/evolve/refine | Pass; energies, counts, consistency checks, volume and pressure match the single-thread WSL baseline at printed precision. |
| Native dump/reload | Pass; reload energy differs from pre-dump by `5.3e-15`, below the `1e-12` absolute/relative tolerance; counts and body values match. |
| Headless dependency boundary | Pass; `nulgraph.c` supplies the only externally used GLUT-object symbols (`display`, `graph_new_surface`); the executable imports no GLUT/OpenGL DLL. |
| Native worker threading | Pass; a `-p2` cube run created two Win32 workers and completed checks. Its refined energy differs from `-p1` by `2.9e-12`, within the informational `1e-11` threaded tolerance. |
| Supported Unix CLI | Pass; clean GCC 13.3 build, smoke and cube sample pass without compatibility flags. |
| Whitespace/diff checks | Pass; see `validation.md`. |
| Phase-03 native shell | Pass; Qt 6.8.3, GCC 13.1.0, real Qt docks/input/focus and Intel hardware GL 4.6. |
| Phase-03 DPI and capture | Pass; native 150%, controlled 100%/225%, whole-window work-area fitting. See `validation/03-native/`, `03-100percent/`, `03-scaled/`. Mixed-monitor transitions unavailable. |
| Phase-04 native/WSL transport | Pass; direct C binary codec gate and 22 adversarial test groups on both platforms, no hangs. Raw CTest and fixture logs are under `validation/04-*`. |
| Phase-05 real console | Pass; three actual native Qt/Intel GL console runs, real startup/load/evolve/refine, structured completion and clean window/child close. |
| Phase-05 real interpreter semantics | Pass on native/WSL; multiline and 20 KiB MOREIN/chunks, READ, Unicode paths, redirection, syntax recovery, LOAD, two q boundaries, disconnect. |
| Phase-05 child cleanup | Pass; real GUI parent force-kill terminates its engine via the Windows job. |
| Phase-06 native/WSL input and Stop | Pass; real interpreter harnesses cover exact prompt contexts, nested error recovery, old-reply invalidation, safe Stop, source-tail discard, EOF/disconnect and a later valid command. |
| Phase-06 native GUI | Pass; actual Qt/Intel OpenGL console checks cover syntax recovery, prompt-looking output, graphics/subshell q, Stop/ack/completion, and command afterward. Separate forced worker crash/restart and startup-failure windows pass. |
| Protocol v1 contract | Frozen; schema and C required fields agree, bounded input/control/geometry, one owner, separate transcripts, cancellation mailbox and fresh-session recovery specified. |
| Phase-04 CLI/GUI revalidation | Pass; native/WSL build/smoke/cube and native hardware OpenGL shell. Real bridge/Stop/graphgen remain future gates. |
| Phase-07 authoritative state | Pass; 19 real-engine harness groups on native and WSL, and a real native Qt / Intel OpenGL run with 37 checks. Published counts, energies, body values, parameters and model type reconcile exactly (zero difference on the decimal strings) with the same commands in the CLI on `cube.fe`, `mound.fe`, `twointor.fe`, `simplex3.fe`, `slidestr.fe` and `cube.fe` + `quadratic`. |
| Phase-07 query inertness | Pass; a safe-boundary `query_state` repeats the same values, leaves `state_revision` unchanged and changes no printed energy. It is refused with a non-fatal `protocol_error` while executing, at a pending `NO_MODEL` prompt, and for a stale request or generation, and the session keeps working. |
| Phase-07 precision and pending edits | Pass; `real_format` declares `double`/8 bytes/17 digits/radix 2. Resubmitting a published decimal string is exact on the wire, and committing an unedited inspector field sends no command at all. Unapplied edits stay marked pending. |
| Phase-08 geometry capture | Pass; nine new real-engine harness groups on native and WSL cover cube, string, periodic, curved, simplex and transformed-copy samples, multi-chunk byte accounting, an induced mid-capture failure and model replacement. A real native Qt / Intel OpenGL `--verify-geometry` run passes 28 checks. |
| Phase-08 cleanup across recoverable errors | Pass; a show expression dividing by zero on facet 3 raises a recoverable error inside `graphgen()` after primitives are buffered. No `geometry_begin` is emitted, no transaction is left pending, `postscript` afterwards still writes a real `%!PS` file, and the next capture succeeds with a higher `geometry_revision`. The same check passes on the legacy CLI on both platforms. |
| Phase-08 regression of earlier phases | Pass; the phase-06 `--verify-bridge` (48 checks) and phase-07 `--verify-state` (36 checks) Qt acceptance runs both pass against the phase-08 engine. The first phase-08 Qt run failed and exposed a real client defect, which was repaired (D-028). |

## Exact next task

Start **phase 09**. Geometry now reaches the client as validated, immutable
`evolver-primitives-v1` snapshots carrying source element IDs, per-corner vertex
IDs and copy indices, alongside the phase-07 authoritative state. Phase 09
builds the viewport on those snapshots and freezes and tests the selection
payload, which the v1 envelope still leaves open. Do not re-derive coordinates
in the GUI, and do not repeat a transformation the manifest says `graphgen`
already applied. Synthetic primitives have no editable identity. The model tree
stays a fixture until its own phase. See [session 08](sessions/08.md).
