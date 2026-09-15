# Integrated GUI implementation status

Updated: 2026-09-15

## Current state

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

The model tree, inspector and scene remain labeled fixtures. Nested modes and
cooperative Stop remain phase 06; authoritative properties and real model
geometry remain phases 07/08. See [session 05](sessions/05.md),
[validation](validation.md) and [coverage](../../gui/bridge-coverage.csv).

Repository baseline: `fefab06e250a6cf7f359af7e47152dabb0f53368`
(`fefab06`). Pre-existing untracked GUI planning files and Claude configuration
were preserved.

## Gate summary

| Gate item | Result |
| --- | --- |
| Phase-01 supported baseline | Pass after 01a; preserved binary and two raw runs of all seven fixtures are recorded. `simplex3` reproducibly exits 139 after its load capture and is explicitly retained as a baseline defect. |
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
| Protocol v1 contract | Frozen; schema and C required fields agree, bounded input/control/geometry, one owner, separate transcripts, cancellation mailbox and fresh-session recovery specified. |
| Phase-04 CLI/GUI revalidation | Pass; native/WSL build/smoke/cube and native hardware OpenGL shell. Real bridge/Stop/graphgen remain future gates. |

## Exact next task

Implement **phase 06 - Input modes, errors, and Stop** using frozen `protocol.md`
and [session 06](sessions/06.md). Audit every continuation/nested/value/file/help/
graphics context and C recovery path; add an out-of-queue cancellation mailbox
observed only by the engine owner at verified cooperative checks. Distinguish
graphics q from surface q, test long-running Stop and usable GUI crash/startup
failure recovery. No required phase-05 continuation remains. Do not claim the
headless display adapter/GPU fixture implements model geometry (phase 08).
