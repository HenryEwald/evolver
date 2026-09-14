# Working on Surface Evolver

Surface Evolver 2.30c is a legacy C application for minimizing constrained surface
energies. This repository builds one executable, not a web application.

## Start here

- Preserve `CLAUDE.md` and any Claude configuration. It remains the detailed
  architecture reference; read the relevant sections for unfamiliar subsystems.
- Before editing a directory, read its `AGENTS.md`: `src/` for C code, `fe/` for
  models and scripts, and `doc/` for the manual.
- Keep changes focused and follow the surrounding legacy style. Avoid sweeping
  formatting, compiler modernization, or parser regeneration in unrelated tasks.
- Search specific source files and HTML manual pages with `rg`. Generated parser
  files and the PDF manual are poor starting points for broad exploration.

## Build and run

Run these commands in a Unix, macOS, WSL, or Cygwin shell at the repository root:

```sh
cmake -S . -B build -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build --parallel 2
export EVOLVERPATH="$PWD/fe:$PWD/doc"
cmake -P scripts/smoke.cmake
```

- Dependencies are a C compiler, CMake, OpenGL, GLUT, and pthreads. METIS is
  optional; inspect `cmake/FindMetis.cmake` when investigating detection/linking.
  On Ubuntu/WSL, install the base tools with
  `sudo apt-get update` followed by
  `sudo apt-get install build-essential cmake freeglut3-dev libgl1-mesa-dev libglu1-mesa-dev`.
- The policy override accommodates the old CMake minimum on CMake 4; it does not
  modernize the build. Older CMake may report the variable as unused.
- The executable always goes in `bin/evolver`, even with an out-of-source build.
  The compilation database goes in `build/compile_commands.json`.
- Native Windows/MSVC is not configured by the current CMake files. In PowerShell,
  use `wsl -d Ubuntu` (or your installed distribution), change to this checkout's
  Linux path, and run the commands there. Do not mix Windows and Linux CMake caches.
  If configuration or compilation fails, capture the actual diagnostic before
  proposing build-system changes; this old code may expose toolchain issues.
- The historical `README` refers to `src/Makefile`, which is absent. Use CMake.

## Validation and completion

- For executable changes, build and run the smoke check, then exercise a sample
  relevant to the changed behavior. There is no comprehensive automated suite.
- The smoke check loads `fe/cube.fe`, evolves, refines, and evolves again. It checks
  successful completion and decreasing positive energy; it is not a numerical
  regression baseline. For numerical changes, compare identical commands and
  settings before/after and report energies, constraint residuals, and tolerances.
- For a custom session: `printf 'g 10\nr\ng 10\nq\nq\n' | bin/evolver -x fe/cube.fe`.
  Send `q` twice: once leaves the surface and once exits the datafile prompt.
  Avoid graphics commands during unattended validation.
- Documentation-only changes need link/path and diff checks, not a rebuild.
- Run `git diff --check`; report what changed, checks actually run, and any missing
  tools or failed checks. Do not describe blocked validation as passing.

## Code review rules

Prioritize numerical correctness, topology/orientation validity, cleanup across
recoverable errors, parser/source consistency, and compatibility with existing
datafiles. See `src/AGENTS.md` for concrete invariants.
