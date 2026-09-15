# Integrated GUI implementation status

Updated: 2026-09-15

## Current state

Phase **04 — Protocol contract and harness** is **complete**; protocol **v1 is
frozen**. Phases 01, 01a, 02 and 03 have passing prerequisite evidence, rechecked
with the retained phase-03 evidence checker. The standalone C codec / mock engine
and Python client fixtures pass two CTest gates on native Windows and WSL,
including 22 adversarial test groups. Framing, schema, limits, IDs, generations,
state transitions, out-of-queue cancellation and disconnect recovery are recorded
in `protocol.md`; cJSON 1.7.19 is vendored with license/hashes.

Native and supported WSL CLI build/smoke/cube checks pass without Qt; numerical
values remain exact at printed precision. A fresh native Qt 6.8.3 / Intel
hardware OpenGL shell verification passes. Console, inspector and scene remain
fixtures; no real engine connection or cancellation safe-point validation is
claimed. See sessions `03.md`, `04.md` and `validation.md` for evidence/limits.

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
| Protocol v1 contract | Frozen; schema and C required fields agree, bounded input/control/geometry, one owner, separate transcripts, cancellation mailbox and fresh-session recovery specified. |
| Phase-04 CLI/GUI revalidation | Pass; native/WSL build/smoke/cube and native hardware OpenGL shell. Real bridge/Stop/graphgen remain future gates. |

## Exact next task

Implement **phase 05 — Real command bridge** using frozen `protocol.md`, the C
codec under `gui/protocol/`, and session `05.md`. Wire the real isolated engine
and Qt lifecycle/dispatcher for startup/load/main input and explicit completion.
Gate: GUI console executes `g 10`, `r`, `g 10` against the real engine and shuts
down cleanly, with matching numerical/CLI checks. No required phase-04
continuation remains. Do not confuse the mock safe point with completed real Stop
(phase 06), or the opaque snapshot fixture with graphgen integration (phase 08).
