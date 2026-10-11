# GUI validation evidence

> **Evidence pruned.** Most files under `validation/`, `sessions/` and the
> fluid/viewport `validation/` directories that this page links to were removed
> in the repository cleanup. Only the regression runner, route list,
> `24-numerical.py`, `V14-coverage.py`, the inputs verify routes still read and
> the per-phase summaries remain. Treat the links below as history: recover a
> file with `git show 257c2a93:planning/gui/validation/<path>`.

## Phase 24 final audit (2026-10-04): complete on the selected matrix

The final rebuilt native Qt/NVIDIA matrix passes **94/94 routes**, zero FAIL,
no retries or expected-failure whitelist. Three isolated output-settings gates
pass 197/197 and usability passes 68/68 each. Heavy-output gaps are
71.91/73.25/65.09 ms against the unchanged under-100-ms target; exact final
console blocks and DPI 1/1.5/2 pass. Full-matrix output gap is 55.83 ms.

Rebuilt numerical fixtures match at 17 digits, tolerance zero (nine fixtures,
body values, ambient coordinates and consistency counts). Protocol 47 groups,
CTest 2/2, V01 1277/1277, CLI smoke and fresh coverage inventories pass.
Matching candidate installer: Unicode 14/14, ASCII 17/17 including CLI,
installed GUI 22/22 each, all 183 manifest hashes match. Local links/anchors
and git diff --check pass. D-140 developer-machine acceptance is retained;
no independent clean-machine result or broader platform coverage is claimed.

The Windows verbose diagnostic heap walk and console insertion are fixed;
no numerical method, parser or protocol change. The verifier waits through
final stdout drain, records component timings and asserts exact console tail.
[Detailed fixes and measurements](validation/24-fixed/summary.md),
[full matrix](validation/24-native/regressions-complete.txt),
[matching build and hashes](validation/24-native/fixed-package-build.txt),
[release checklist](release-checklist.md). No checklist blockers remain before
the final build; distribution has not been published.

## Initial phase 24 release audit (2026-10-04): open gates, superseded above

The full exposed native NVIDIA/Qt matrix passes 91 of 94 routes initially.
Output-settings stalls during verbose-on g 3; r; g 2 in both the batch and
an isolated run; both attempts were explicitly terminated after repeated
timeout checks. Usability passes 67/68 twice, with heavy-output event-loop
maxima 117.50/119.72 ms against the under-100-ms target. Original checks
and measurements are retained under validation/24-native/initial and isolated.

Nine fresh p1 CLI/bridge numerical fixtures pass exact energy/count/body/all
coordinate comparison at 17 digits, consistency counts zero. Protocol 47
groups, CTest 2/2, CLI smoke and V01 1277/1277 pass. Round-trip assertions
now honor CRLF and a canonical new-block separator preserves the source
newline convention. The guide, terminal reference and release checklist
are written. Installation is accepted under D-140 only; other gates remain
required. [Checklist](release-checklist.md), [24a](sessions/24a.md),
[24b](sessions/24b.md). Phase 24 is not complete.

## Phase 23 accepted closure (2026-10-04, D-140)

The user accepted the submitted install result as a pass and waived the
separate clean-machine run. Phase 23 is closed by acceptance. Submitted
results are 14/14 (GUI 22/22), with matching installer hash; the earlier
spaces-only pre-check is 17/17 including CLI. The raw evidence continues
to identify a developer-machine pre-check. No clean-machine measurement
is claimed. Phase 24 is next; its other release gates remain required.
This supersedes the prerequisite blocker recorded below.

## Phase 24 prerequisite check (2026-10-04): release gate not run

Phase 23 lacks its clean-machine result, so phase 24 has not started.
Current checks against existing native binaries pass: real-engine protocol
47 groups, CTest 2/2, CLI smoke, V01 1277/1277 and V14 coverage operational
196/196 and visual authoring 80/80. The prior phase-23 corpus tally is reused.
These checks do not substitute for the phase-24 matrix or the install gate.
[Summary and commands](validation/24-prerequisite/summary.txt),
[handoff](sessions/24.md). Next: the phase-23 clean-machine gate.

Updated: 2026-10-04 (phase 21, card 21ar). Values below are measured unless
explicitly labeled as a target. Raw stdout and stderr are retained; no mock
substitutes for engine or graphics results.

## 21ah - Display entry and shown-element predicates (2026-10-03, D-107)

[Gate](validation/21ah-display-entry/checks.txt): **89/89** in an exposed
off-desktop Qt/GPU window. Five named Display controls with reachable manual
anchors, exact previews and production forms. Six show/show_expr/default cases
match an independent typed engine's snapshot bytes, SHA-256 and primitive
counts. Their shown-element reports equal a plain CLI's; visible facet IDs and
GPU triangle buffers omit hidden facets, and framebuffer pixels change.
Bare show equals built-in s, including graphics prompt and publication after q
returns to main; show_expr with autodisplay off publishes nothing. All controls
leave energy and topology unchanged and disable at NO_MODEL.

[64-route batch](validation/21ah-native/regressions.txt): acceptance's 110.6 ms
retry FAIL is retained (146.4 ms concurrent). Separate minimized
[acceptance](validation/21ah-acceptance/checks.txt) passes **48/48 at 81.7 ms**
without code/threshold changes. Every other route passes or retains roundtrip's
11 known CRLF checks; source passes 27/27 in the short evidence path.
V01 **1291/1291**, current-tally V14, protocol **44 groups**, CTest **2/2**, native
builds, CLI smoke and diff checks pass. The initial publication-wait and
contract-card-list failures remain in the [summary](validation/21ah-native/summary.txt).
Operational **158/196**, visual **80/80**. Parent 21ah stays open; remaining
families are [21ah1](sessions/21ah1.md) and [21ah2](sessions/21ah2.md).

## Phase 21 - Coverage closure: coordinator and card V13a

Date: 2026-09-23. Phase 21 is **in progress**; card V13a passed its gate.
Build `build-21-gui` (MinGW 13.1, Qt 6.8.3, Release) with the unchanged
engine `bin/evolver-engine.exe`. Windows ran off the desktop, and the models
route ran minimized (it hangs off the desktop, as in V14).

| Check | Result |
| --- | --- |
| `--verify-analysis` (V13a gate) | **40/40**; the histogram form sends `histogram(edges,length)`, bins are in the transcript, `area` over edges is refused before sending |
| CLI scope audit | [V13a-cli-scope.txt](validation/21-native/V13a-cli-scope.txt): 8 registry numbers are evaluated per element; `vertex[1].x := x` gives error 1896 |
| Other routes | 28 routes pass (bridge 48, state 36, geometry 28, viewport 46, actions 70, selection 84, evolution 97, mesh 101, model 100, display 74, source 27, files 84, checkpoints 113, authoring 99, expressions 68, constraints 74, quantities 62, periodic 65, simplex 51, programs 41, control 56, procedures 63, integration 50, acceptance 42, workflow 62, shell 24, models 68 minimized, roundtrip 69) |
| Roundtrip in this CRLF checkout | 58/69; the same 11 failures V14 recorded |
| First bridge run | 8 failures of "output preserves input focus" (window focus); the rerun passes |
| Smoke (native) | pass, energy 6 -> 4.90465376266204 |
| `V14-coverage.py`, `V01-check-contracts.py` | pass; 1314/1314 |
| `git diff --check` | clean |

Not run: WSL build, smoke and harness, and ctest, because `src/` and
`gui/protocol/` are unchanged since the V14 evidence. Summary:
[21-native/checks.txt](validation/21-native/checks.txt).

## Phase V14 - Authoring acceptance and gaps

Phase V14 is **complete** (decision D-077). The native `--verify-acceptance`
route:
1. builds a cube from New empty with the Author and Constraints docks
   (parameter `side`, constraint `z = 0`, typed coordinate expressions,
   edges, facets, body, assignment), compares it with the handwritten
   `planning/gui/fixtures/authoring/v14-blank-cube.fe` in separate real
   engines, and records the inward-body gap before Reverse body;
2. builds a string from New empty and previews it in a disposable engine;
3. builds a program from New program with the Program dock (procedure,
   function, for, if/else, while, printf), Checks, Applies and Runs it, types
   commands, saves for the CLI and replays the session in `bin/evolver.exe -p1`;
4. reloads and edits the program, re-imports and patches the model and
   loads the patch in a real engine; records that the Author dock has no Open;
5. imports every `fe/*.fe`, read section and `fe/*.cmd` and the four lexer
   catalogs, tallies source-only text by coverage row and fails if an
   implemented row keeps any;
6. times imports, Check, Apply, a one-block patch, Author gestures and a
   long formula.

Evidence is in [`V14-native`](validation/V14-native/checks.txt).
`V14-coverage.py` writes [coverage-authoring.md](coverage-authoring.md) and
[coverage-operational.md](coverage-operational.md).

```powershell
# engine and CLI: bin/ from build-v14-native (src/ unchanged since V13)
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
cmake -S . -B build-v14-native -G 'MinGW Makefiles' '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' `
  '-DCMAKE_BUILD_TYPE=Release' '-DEVOLVER_HEADLESS=ON' '-DEVOLVER_BUILD_GUI=OFF' '-DEVOLVER_BUILD_ENGINE=ON'
cmake --build build-v14-native --parallel 12
cmake -S . -B build-v14-gui -G 'MinGW Makefiles' -DEVOLVER_BUILD_CLI=OFF -DEVOLVER_BUILD_GUI=ON `
  '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' -DCMAKE_BUILD_TYPE=Release '-DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/mingw_64'
cmake --build build-v14-gui --parallel 12
planning/gui/validation/V14-native/gate.ps1 5                  # five gate runs, minimized -> gate-runs.txt
planning/gui/validation/V14-native/regressions.ps1             # 26 routes, workflow, shell; windows off the desktop
planning/gui/validation/V14-native/regressions.ps1 -Minimized -Routes models
py -3 planning/gui/validation/V14-coverage.py                   # the two coverage reports
py -3 gui/protocol/test_real_engine.py bin/evolver-engine.exe
ctest --test-dir build-protocol
cmake "-DEVOLVER_EXECUTABLE=$PWD/bin/evolver.exe" -P scripts/smoke.cmake
py -3 planning/gui/validation/V01-check-contracts.py
git diff --check
```

| Check | Result |
| --- | --- |
| native V14 gate | **42/42**, exit 0, five consecutive runs ([runs](validation/V14-native/gate-runs.txt)) |
| blank cube vs handwritten | inward as built (volume -1, energy 11.60 vs 5.11 after g 10; card 21k); after Reverse body within 9.99e-16 relative on load, g 10, r, g 10 |
| blank program, CLI replay | 21 lines identical with `-p1` |
| coverage | authoring 19/80 visual; operational 140/196 implemented; disjoint; 61 outstanding authoring rows on cards 21a-21ac |
| corpus | datafiles 25 (18 valid); programs 73 (61 valid, 13 entirely visual, 61/61 byte-exact); 10 valid sample programs refused (card 21v) |
| performance | imports <= 173 ms; Check 130-133 ms; Apply 104-119 ms; one-block patch 373-394 ms (**misses** 100 ms, card 21ab); gesture 12.6 ms at 600 vertices; 400-term formula 1.7-2.0 ms |
| regressions | 26 routes, workflow and shell pass; `--verify-analysis` keeps its 2 V13a failures |
| roundtrip and line endings | 68/68 with the fixtures' committed LF bytes; 11 failures with this checkout's CRLF working copies (`core.autocrlf=true`, [record](validation/V14-roundtrip/checks-crlf-worktree.txt)) |
| real-engine harness / ctest / smoke | 41/41 native / 2/2 native / pass native |
| V01 inventory | 986/986 |

GUI windows: the gate runs minimized; the regressions run with the window
placed off the desktop (`-qwindowgeometry 1400x900+-4000+-4000`) because a
minimized window is not exposed; the models route hangs off the desktop and
passes minimized. WSL was not run (`src/` unchanged since V13).

## Phase V13 - Author/run integration

Phase V13 is **complete** (decision D-076). The native `--verify-integration`
route:
1. builds a closed cube with the Author dock's widgets, checks the unsaved
   guard, saves it as `v13-model.fe` and applies it;
2. builds a procedure-based program with the Program dock's widgets and
   Checks it; Run is refused before Apply;
3. stops a long iteration inside a Run taken after a pre-run checkpoint, and
   measures the Stop rule in the V13 and pre-V13 engines;
4. restores the checkpoint and checks the snapshot refusals;
5. maps a Run error, a problem-list click and a typed call's error to block
   2.1 and its text line;
6. re-applies the model, runs the program, types commands, imports History
   and runs the edited program;
7. checks the unsaved-program guard, saves `.fe`/`.cmd`/session and replays
   the session in the native CLI (`-p1` and unthreaded).

Evidence is in [`V13-native`](validation/V13-native/checks.txt).

```powershell
# engine and CLI: bin/ from build-v10-native, rebuilt with the V13 src/ change
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
cmake --build build-v10-native --parallel 4
cmake -S . -B build-v13-gui -G 'MinGW Makefiles' -DEVOLVER_BUILD_CLI=OFF `
  -DEVOLVER_BUILD_GUI=ON '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' -DCMAKE_BUILD_TYPE=Release
cmake --build build-v13-gui --parallel 16
$env:EVOLVER_PRE_V13_ENGINE='<copy of bin/evolver-engine.exe built at 945a047>'   # optional
planning/gui/validation/V13-native/gate.ps1 5              # five gate runs -> gate-runs.txt
planning/gui/validation/V13-native/regressions.ps1         # 25 routes, workflow, shell
wsl -d Ubuntu -- sh planning/gui/validation/V13-native/wsl.sh   # Linux build, smoke, harness, ctest, CLI replay
py -3 planning/gui/validation/V13-native/compare.py         # CLI replays vs GUI session
py -3 gui/protocol/test_real_engine.py bin/evolver-engine.exe
ctest --test-dir build-v10-protocol
cmake "-DEVOLVER_EXECUTABLE=$PWD/bin/evolver.exe" -P scripts/smoke.cmake
py -3 planning/gui/validation/V01-check-contracts.py
git diff --check
```

| Check | Result |
| --- | --- |
| native V13 gate | **51/51**, exit 0, five consecutive runs ([runs](validation/V13-native/gate-runs.txt)) |
| Stop in a command file | V13 engine: 2073, the next line does not run; pre-V13 engine: the next line ran |
| CLI replay of the saved session (36 lines) | native `-p1` identical; native unthreaded, WSL `-p1`, WSL unthreaded: same lines, energies within 3.09e-11 relative ([compare](validation/V13-native/cli-compare.txt)) |
| regressions | 25 routes, workflow and shell pass; `--verify-analysis` fails 2 histogram checks, the same at HEAD before V13 (card V13a) |
| real-engine harness / ctest / smoke | 41/41 native and WSL / 2/2 native and WSL / pass native and WSL |
| V01 inventory | 727/727 |

## Phase V12 - Program text round trip

Phase V12 is **complete** (decision D-075). The native `--verify-roundtrip`
route works as follows:
1. It opens the V09, V10, V11 and V12 handwritten scripts with Open .cmd
   text, checks the kept bytes and the blocks, formats each to canonical
   text and compares original and canonical text in separate real engines.
2. It reads the V11 generated file back with its AuthorIds.
3. It makes seven block edits on the commented V12 script and checks the
   exact resulting text of each, runs the edited text in the active engine
   against its canonical form in a separate engine, and undoes all seven.
4. It types two text edits and applies them, keeping AuthorIds.
5. It types six invalid texts, checks that each is refused and kept, saves
   each byte for byte and confirms it in a fresh real engine.
6. It builds redefinitions, a command with a repeat count and a letter
   redefinition with dock gestures and runs them.
7. It imports the opaque fixtures, audits their coverage rows and cards, and
   runs the opaque fixture against its canonical text.
8. It imports fe/cube.fe's read section and Checks it.
9. It maps a runtime error in applied handwritten text to its inner block.

Evidence is in [`V12-native`](validation/V12-native/checks.txt).

```powershell
# engine and CLI: bin/ from build-v10-native (src/ unchanged since)
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
cmake -S . -B build-v12-gui -G 'MinGW Makefiles' -DEVOLVER_BUILD_CLI=OFF `
  -DEVOLVER_BUILD_GUI=ON '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' -DCMAKE_BUILD_TYPE=Release
cmake --build build-v12-gui --parallel 16
Start-Process -Wait -FilePath build-v12-gui/gui/bin/evolver-gui.exe -ArgumentList `
  '--engine',"$PWD\bin\evolver-engine.exe",'--model','fe/cube.fe','--directory','.', `
  '--verify-roundtrip','planning/gui/validation/V12-native'
planning/gui/validation/V12-native/regressions.ps1          # 13 routes into V12-<route>, then V12-shell
sh planning/gui/validation/V12-native/cli.sh bin/evolver.exe native     # Git Bash, after the gate
wsl -d Ubuntu -- sh planning/gui/validation/V12-native/cli.sh build-wsl/bin/evolver wsl
py -3 planning/gui/validation/V12-native/cross-platform.py
sh planning/gui/validation/V12-native/engine-rules.sh                   # 46 measured probes
```

| Check | Result |
| --- | --- |
| native V12 gate | **68/68**, exit 0, five consecutive runs; real Qt widgets, active, separate and fresh real engines |
| handwritten V09/V10/V11/V12 vs canonical text of their blocks | 23, 25, 16 and 18 output lines identical ([table](validation/V12-native/output-compare.txt)) |
| seven block edits on commented text | each changes only its expected bytes; the edited text Run equals its canonical form (19 lines); Undo restores the bytes |
| invalid text | 6/6 refused and kept; fresh engines 2333, 2334, 2335, 2333, 3988; the unclosed string measured to wait for input and not sent |
| redefinitions and commands | Run prints `V12 pr1 1`, `V12 pr2 20`, `V12 cm` twice, `V12 letter`; 3704 and 2623 confirmed |
| opaque constructs | 13 kept forms, each on an outstanding row with card V10a, V11a or V12a ([audit](validation/V12-native/opaque-audit.txt)) |
| native / WSL CLI, unthreaded, `-p1`, `-p2` | original = canonical in all 36 pairs ([native](validation/V12-native/cli-compare-native.txt), [WSL](validation/V12-native/cli-compare-wsl.txt)) |
| native vs WSL | 28/36 identical; 8 threaded V09/V10 runs differ in numbers only, at most 1.8e-4 relative on report lines ([summary](validation/V12-native/cli-native-wsl.txt)) |
| regressions | procedures 63, control 56, programs 41, actions 70, authoring 99, expressions 68, constraints 74, quantities 62, models 68, periodic 65, simplex 51, viewport 46, selection 84, shell 24 - all pass |
| smoke / ctest / V01 | pass / 2/2 / 711/711 |

## Phase V11 - Procedures, functions and data

Phase V11 is **complete** (decision D-074). The native `--verify-procedures`
route works as follows:
1. It builds a 13-block program through the real Program dock, its callable
   browser and the Expression builder on `fe/cube.fe`:
   - a global and a global array;
   - `procedure fill_vals ( real base, integer nvals )` with a local loop that
     assigns array elements;
   - `function real sum_vals ( integer upto )` with a shadowing local, a local
     array and a return value;
   - call blocks, and function calls placed with builder gestures.
2. It checks explicit bindings, emission, spans, JSON, scope-aware renames and
   Undo.
3. It makes nine invalid bindings with dock gestures and checks that each is
   explained. A fresh real engine confirms each one on the emitted text.
4. It runs the program in the active engine and the handwritten
   `v11-procedures-handwritten.cmd` in a separate engine, then runs the
   read-section Check.
5. It maps a runtime error inside a procedure body to the inner block.

Evidence is in [`V11-native`](validation/V11-native/checks.txt).

```powershell
# engine and CLI: bin/ from build-v10-native (src/ unchanged since)
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
cmake -S . -B build-v11-gui -G 'MinGW Makefiles' -DEVOLVER_BUILD_CLI=OFF `
  -DEVOLVER_BUILD_GUI=ON '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' -DCMAKE_BUILD_TYPE=Release
cmake --build build-v11-gui --parallel 16
Start-Process -Wait -FilePath build-v11-gui/gui/bin/evolver-gui.exe -ArgumentList `
  '--engine',"$PWD\bin\evolver-engine.exe",'--model','fe/cube.fe','--directory','.', `
  '--verify-procedures','planning/gui/validation/V11-native'
# regressions: --verify-control, --verify-programs, ... --verify-selection into V11-<route>;
# evolver-gui.exe --verify planning/gui/validation/V11-shell
sh planning/gui/validation/V11-native/cli.sh bin/evolver.exe native     # Git Bash
wsl -d Ubuntu -- sh planning/gui/validation/V11-native/cli.sh build-wsl/bin/evolver wsl
sh planning/gui/validation/V11-native/engine-rules.sh                   # 48 measured probes
```

| Check | Result |
| --- | --- |
| native V11 gate | **63/63**, exit 0, five consecutive runs; real Qt widgets, active, separate and fresh real engines |
| generated Run vs handwritten file | **16/16** output lines identical and in order ([table](validation/V11-native/output-compare.txt)); prompt echo removed, heap number masked |
| read-section Check | accepted; the same 16 lines end its output |
| native / WSL CLI, unthreaded, `-p1`, `-p2` | generated = handwritten = read section in all six ([cli-compare](validation/V11-native/cli-compare.txt)); native = WSL byte-identical |
| GUI engine vs native CLI `-p1` | identical; `V11 final 32.5 100 6` |
| invalid bindings | 9/9 explained before any engine; fresh engines give 2380, 2623, 2620, 2381, 3267, 2046 (local array size), 3893 (procedure in printf), and the measured silent effects (global changed to 0; undefined return `3.4584595208887258e-323`) |
| runtime error in a procedure body | 2046 reported after the call, body line in the message, mapped to block 2.2 in Run and in Check |
| regressions | control 56, programs 41, actions 70, authoring 99, expressions 68, constraints 74, quantities 62, models 68, periodic 65, simplex 51, viewport 46, selection 84, shell 24 - all pass |
| smoke / ctest / V01 | pass (`6 -> 4.90465376266204`) / 2/2 / 707/707 |

## Phase V10 - Control flow and selectors

Phase V10 is **complete** (decision D-073). The native `--verify-control` route
works as follows:
1. It builds a 16-block nested program through the real Program dock on
   `fe/cube.fe`: a repeated block, if/else, while with break, do-while, for
   with continue, a foreach editing each selected vertex, a nested foreach
   over `ff.vertex` with break 2, and set/refine/fix/unfix over generators.
2. It checks nested emission, spans, JSON and Undo.
3. It makes nine invalid nestings and bindings with dock gestures, checks
   that each is explained, and confirms each cited error on the emitted text
   in a real engine.
4. It runs the program in the active engine and the handwritten
   `v10-control-handwritten.cmd` in a separate engine, then runs the
   read-section Check.
5. It maps a runtime error inside a nested block to the inner block.

Evidence is in [`V10-native`](validation/V10-native/checks.txt).

```powershell
# engine and CLI from current src/ (the old build-native/build-protocol trees name a moved checkout)
$env:PATH='C:\TDM-GCC-64\bin;'+$env:PATH
cmake -S . -B build-v10-native -G 'MinGW Makefiles' '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' `
  '-DCMAKE_BUILD_TYPE=Release' '-DEVOLVER_HEADLESS=ON' '-DEVOLVER_BUILD_ENGINE=ON' '-DEVOLVER_BUILD_GUI=OFF'
cmake --build build-v10-native --parallel 16          # writes bin/evolver.exe, bin/evolver-engine.exe
cmake -S gui/protocol -B build-v10-protocol -G 'MinGW Makefiles' -DCMAKE_BUILD_TYPE=Release
cmake --build build-v10-protocol; ctest --test-dir build-v10-protocol --output-on-failure
# GUI (Qt kit on PATH instead)
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
cmake -S . -B build-v10-gui -G 'MinGW Makefiles' -DEVOLVER_BUILD_CLI=OFF `
  -DEVOLVER_BUILD_GUI=ON '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' -DCMAKE_BUILD_TYPE=Release
cmake --build build-v10-gui --parallel 16
Start-Process -Wait -FilePath build-v10-gui/gui/bin/evolver-gui.exe -ArgumentList `
  '--engine',"$PWD\bin\evolver-engine.exe",'--model','fe/cube.fe','--directory','.', `
  '--verify-control','planning/gui/validation/V10-native'
# regressions: --verify-programs, --verify-actions, ... --verify-selection into V10-<route>;
# evolver-gui.exe --verify planning/gui/validation/V10-shell
sh planning/gui/validation/V10-native/cli.sh bin/evolver.exe native     # Git Bash
wsl -d Ubuntu -- sh planning/gui/validation/V10-native/cli.sh build-wsl/bin/evolver wsl
sh planning/gui/validation/V10-native/engine-rules.sh                   # measured element rules
```

| Check | Result |
| --- | --- |
| native V10 gate | **56/56**, exit 0, five consecutive runs; real Qt widgets, active, separate and disposable real engines |
| generated Run vs handwritten file | **25/25** output lines identical and in order ([table](validation/V10-native/output-compare.txt)); prompt echo removed, heap number masked |
| read-section Check | accepted; the same 25 lines end its output |
| native / WSL CLI, unthreaded, `-p1`, `-p2` | generated = handwritten = read section in all six ([cli-compare](validation/V10-native/cli-compare.txt)) |
| GUI engine vs native CLI `-p1` | identical; `V10 final 5.4816333544676423 18 48 32` |
| native vs WSL final energy | unthreaded 0, `-p1` 1.6e-16, `-p2` 3.5e-14 relative |
| invalid nesting/bindings | 9/9 explained before any engine; the engine gives the cited error for each: 1388, 1389, 1388, 2404, 2381, 1893, 3988, 1487, 1241 |
| nested runtime error | 1200 reported after the whole command (line 10), inner line 6 in the message, mapped to block 1.1.1 in Run and in Check |
| measured element rules | 52 accepted / 52 refused combinations ([engine-rules](validation/V10-native/engine-rules.txt)); nesting probes ([engine-nesting](validation/V10-native/engine-nesting.txt)) |
| regressions | programs **41/41**, actions **70/70**, authoring **99/99**, expressions **67/67**, constraints **74/74**, quantities **62/62**, models **68/68**, periodic **65/65**, simplex **51/51**, viewport **46/46**, selection **84/84**, shell **24/24** |
| real-engine harness / protocol / smoke | pass; 2/2; pass |
| keyword and method catalogs / V01 inventory | 539 and 123 rows match source; **707/707** |

Failures along the way, all fixed:
- Simplex 45/51 on the stale `bin/` binaries, which predated the V08-04
  thread fix.
- The V09 gate crashed after 41/41 (dangling reference).
- The control gate failed 1 check, from Undo corruption and a focus-driven
  selection jump.

The last dock fix changed only `gui/programs.cpp`. The control and programs
routes were rerun on the final build. The other routes ran on the build just
before that fix.

## Phase V09 - Program IR and emitter

Phase V09 is **complete** (decision D-072). The native `--verify-programs`
route builds a ten-block evolve/refine/report program through the real
Program dock. It then checks emission, the source map, JSON persistence and
the refusals, runs the program in the active engine and a handwritten file in
a separate engine, runs the read-section Check in a disposable engine, and
maps engine errors to blocks. Evidence is in
[`V09-native`](validation/V09-native/checks.txt).

```powershell
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
cmake -S . -B build-v09-gui -G 'MinGW Makefiles' -DEVOLVER_BUILD_CLI=OFF `
  -DEVOLVER_BUILD_GUI=ON '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' -DCMAKE_BUILD_TYPE=Release
cmake --build build-v09-gui --parallel 16
Start-Process -Wait -FilePath build-v09-gui/gui/bin/evolver-gui.exe -ArgumentList `
  '--engine',"$PWD\bin\evolver-engine.exe",'--model','fe/cube.fe','--directory','.', `
  '--verify-programs','planning/gui/validation/V09-native'
# regressions: --verify-actions, --verify-authoring, --verify-expressions,
# --verify-constraints, --verify-quantities, --verify-models, --verify-periodic,
# --verify-simplex, --verify-viewport, --verify-selection into V09-<route>;
# evolver-gui.exe --verify planning/gui/validation/V09-shell
sh planning/gui/validation/V09-native/cli.sh bin/evolver.exe native     # Git Bash
wsl -d Ubuntu -- sh planning/gui/validation/V09-native/cli.sh build-wsl/bin/evolver wsl
cmake -DEVOLVER_EXECUTABLE:FILEPATH="$PWD/bin/evolver.exe" -P scripts/smoke.cmake
py -3 gui/protocol/test_real_engine.py bin/evolver-engine.exe
ctest --test-dir build-protocol --output-on-failure
py -3 gui/authoring/generate_keyword_catalog.py --check
py -3 gui/authoring/generate_method_catalog.py --check
py -3 planning/gui/validation/V01-check-contracts.py
```

| Check | Result |
| --- | --- |
| native V09 gate | **41/41**, exit 0; real Qt widgets, active, separate and disposable real engines |
| generated Run vs handwritten file | **23/23** output lines identical and in order ([table](validation/V09-native/output-compare.txt)); prompt echo removed, heap number masked |
| read-section Check | accepted; the same 23 lines end its output |
| native / WSL CLI, unthreaded, `-p1`, `-p2` | generated = handwritten = read section in all six ([cli-compare](validation/V09-native/cli-compare.txt)) |
| GUI engine vs native CLI `-p1` | identical; final energy `4.9046161934329264` |
| thread settings | unthreaded `4.9046161950138272`, `-p1` `4.9046161934329264`, `-p2` `4.9046537626644362` natively; native vs WSL 0, 3.6e-15, 7.7e-6 relative; each repeatable |
| diagnostics | 1200 at the line after block 2 maps to block 2 (Run and Check); syntax 2408 and its 2381 explanation map to block 2 |
| regressions | actions **70/70**, authoring **99/99**, expressions **67/67**, constraints **74/74**, quantities **62/62**, models **68/68**, periodic **65/65**, simplex **51/51**, viewport **46/46**, selection **84/84**, shell **24/24** |
| real-engine harness / protocol / smoke | pass; 2/2; pass |
| keyword and method catalogs / V01 inventory | 539 and 123 rows match source; **701/701** |

## Phase V08 - Quantities and advanced models (family V08-04 and phase gate)

Phase V08 is **complete**: V08-01, V08-02, V08-03 and V08-04 have passed, and
the V08 phase gate reran all four representative routes on one build
(decision D-071). The native `--verify-simplex` route re-reads the V08-03
evidence. It then works as follows:
1. It imports and re-emits `fe/simplex3.fe`.
2. It builds a bipyramid in R^4 through the real Author and Model settings
   widgets: 6 vertices, 8 tetrahedral facets as ordered vertex lists and a body
   of volume 5/3.
3. It previews that model, applies it to the active simulation and compares it
   with a handwritten datafile in a separate real engine.
4. It compares the original and re-emitted simplex3 the same way.

The same route checks the projection, the exact x4 edit and the refusals before
any engine. Evidence is in
[`V08-04-native`](validation/V08-04-native/checks.txt).

```powershell
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
cmake --build build-v08-native --parallel 16      # bin/evolver.exe, bin/evolver-engine.exe (src/tmain.c fix)
cmake --build build-v08-gui --parallel 16
Start-Process -Wait -FilePath build-v08-gui/gui/bin/evolver-gui.exe -ArgumentList `
  '--engine',"$PWD\bin\evolver-engine.exe",'--model','fe/cube.fe','--directory','.', `
  '--verify-simplex','planning/gui/validation/V08-04-native'
# phase gate and regressions: --verify-quantities, --verify-models, --verify-periodic,
# --verify-authoring, --verify-expressions, --verify-constraints, --verify-actions,
# --verify-viewport, --verify-selection into V08-04-<route>;
# evolver-gui.exe --verify planning/gui/validation/V08-04-shell
sh planning/gui/validation/V08-04-native/cli.sh bin/evolver.exe native     # Git Bash
wsl -d Ubuntu -- sh planning/gui/validation/V08-04-native/cli.sh build-wsl/bin/evolver wsl
cmake -DEVOLVER_EXECUTABLE:FILEPATH="$PWD/bin/evolver.exe" -P scripts/smoke.cmake
py -3 gui/protocol/test_real_engine.py bin/evolver-engine.exe
ctest --test-dir build-protocol --output-on-failure
py -3 gui/authoring/generate_method_catalog.py --check
py -3 planning/gui/validation/V01-check-contracts.py
```

| Check | Result |
| --- | --- |
| native V08-04 gate | **51/51**, exit 0; real Qt widgets, active and separate real engines |
| bipyramid generated vs handwritten | **12/12** identical `%.17g` ([table](validation/V08-04-native/simplex.txt)); energy `12.757019150440028 -> 10.012776732209588`, volume `1.666666163293208` (5/3 within 1e-6) |
| simplex3 original vs re-emitted | **12/12** identical; energy `0.99999999999999989 -> 0.635944689476862`, volume `0.040000000219216146` (.04 within 1e-8) |
| published state | representation `simplex`, space dimension 4, surface dimension 3, model type and counts identical |
| native CLI, unthreaded / `-p1` / `-p2` | generated = handwritten, re-emitted = original; native CLI = GUI engine 12/12 + 12/12 |
| WSL CLI, unthreaded / `-p1` / `-p2` | the same equalities; WSL = native 12/12 + 12/12 identical strings |
| `src/tmain.c` thread fix | old `-p1` simplex3 `g 1`: SIGSEGV; new: runs; cube, mound, twointor, quad identical old vs new in all three thread settings ([thread-fix](validation/V08-04-native/thread-fix.txt)) |
| V08 phase gate | V08-01 **62/62**, V08-02 **68/68**, V08-03 **65/65**, V08-04 **51/51** |
| authoring / expressions / constraints | **99/99**, **67/67**, **74/74** |
| actions / viewport / selection / shell | **70/70**, **46/46**, **84/84**, **24/24** |
| real-engine harness / protocol / smoke | 41 groups; 2/2; `6 -> 4.90465376266204` |
| method catalog / V01 inventory | 123 rows; **698/698** |

## Phase V08 - Quantities and advanced models (family V08-03)

Phase V08 remains **incomplete**: V08-01, V08-02 and V08-03 have passed; V08-04
is open. The native `--verify-periodic` route re-reads the V08-02 evidence and
compares the symmetry-group chooser with `src/registry.c` `sym_register[]`
(11 rows, names and flags). Through the real Author and Model settings widgets
it builds a square tube in a 1 x 1 x 1.2 torus: 8 vertices, 24 edges with 20
cell crossings set by the wrap controls, 16 triangles and a body of volume
0.192. It checks the wrap/crossing tables, unwrapped normals, the viewport's
period copies, display periods, the refusals and the source maps, and imports
[`v08-periodic-handwritten.fe`](fixtures/authoring/v08-periodic-handwritten.fe).
Then it previews and applies the tube, loads the handwritten file in a
separate real engine and runs
[`v08-periodic.cmd`](fixtures/authoring/v08-periodic.cmd) in both. The same is
done for `fe/twointor.fe` and its canonical re-emission. The route also
authors `symmetry_group "rotate"` with `rotation_order = 6` and imports
`fe/symtest.fe` and `fe/100grain.fe`. The transcript, value table, source map,
generated sources, author JSON, CLI transcripts, V01 output and screenshots are
in [`V08-03-native`](validation/V08-03-native/checks.txt).

Commands run from the repository root. `src/` and protocol v1 are unchanged;
the engine binaries are the V08 rebuild (`build-v08-native`).

```powershell
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
cmake --build build-v08-gui --parallel 16
Start-Process -Wait -FilePath build-v08-gui/gui/bin/evolver-gui.exe -ArgumentList `
  '--engine','bin/evolver-engine.exe','--model','fe/cube.fe','--directory','.', `
  '--verify-periodic','planning/gui/validation/V08-03-native'
# regressions: --verify-models, --verify-quantities, --verify-authoring,
# --verify-expressions, --verify-constraints, --verify-actions, --verify-viewport,
# --verify-selection into V08-03-<route>; --verify planning/gui/validation/V08-03-shell
cmake -DEVOLVER_EXECUTABLE:FILEPATH="$PWD/bin/evolver.exe" -P scripts/smoke.cmake
py -3 gui/protocol/test_real_engine.py bin/evolver-engine.exe
ctest --test-dir build-protocol --output-on-failure
py -3 gui/authoring/generate_method_catalog.py --check
py -3 planning/gui/validation/V01-check-contracts.py
git diff --check
```

```sh
# Git Bash (native): each file with the shared script plus its extra line
V=planning/gui/validation/V08-03-native
bin/evolver.exe -p1 -x $V/v08-periodic-generated.fe < $V/v08-cli-tube.cmd
bin/evolver.exe -p1 -x planning/gui/fixtures/authoring/v08-periodic-handwritten.fe < $V/v08-cli-tube.cmd
bin/evolver.exe -p1 -x fe/twointor.fe < $V/v08-cli-twointor.cmd
bin/evolver.exe -p1 -x $V/twointor-reemitted.fe < $V/v08-cli-twointor.cmd
wsl -d Ubuntu -- sh planning/gui/validation/V08-03-native/wsl-cli.sh
```

| Check | Result |
| --- | --- |
| native V08-03 gate | **65/65**, exit 0; real Qt widgets, active and separate real engines |
| registry | 11/11 `sym_register[]` rows equal to the chooser at run time |
| tube generated vs handwritten | **22/22** identical `%.17g` ([table](validation/V08-03-native/periodic.txt)); energy `1.9199999999999997 -> 1.7475450645589505`, volume `0.19199999999999995` (threshold 1e-8) |
| twointor original vs re-emitted | **22/22** identical; energy `3.3480762113533178 -> 3.3442984393093984`, volumes 0.5 |
| published state | `torus`, `symmetry_group`, `torus_duplication`, representation, model type, dimension and counts identical; periods printed by the script (not in the snapshot) |
| native CLI | generated = handwritten = GUI engine and original = re-emitted = GUI engine, 22/22 each |
| WSL CLI | generated = handwritten, original = re-emitted; 20/22 and 21/22 equal to native, worst 2.3e-15 relative |
| V08-02 / V08-01 / authoring / expressions / constraints | **68/68**, **62/62**, **99/99**, **67/67**, **74/74** |
| actions / viewport / selection / shell | **70/70**, **46/46**, **84/84**, **24/24** |
| real-engine harness / protocol / smoke | 41 groups; 2/2; `6 -> 4.90465376266204` |
| method catalog / V01 inventory | 123 rows; **695/695** |

## Phase V08 - Quantities and advanced models (family V08-02)

Phase V08 remains **incomplete**: V08-01 and V08-02 have passed, V08-03 and
V08-04 are open. The native `--verify-models` route re-reads the V08-01
evidence, then builds two representatives through the real Author, Model
settings, Constraints-and-boundaries and Quantities-and-methods widgets: the
fe/cube.fe film in the quadratic model with `integral_order_2d 6` and 12
generated chord midpoints (plus an explicit curved midpoint that is undone),
and a closed string in R^2 with a face, a body, `integral_order_1d 3`,
`TARGETAREA = 1` and the fixed quantity `enclosed` (global `edge_area`). It
checks the refusals, source maps and imports (the generated sources, the
handwritten references, `fe/quad.fe`, `fe/slidestr.fe` and a Lagrange header),
then previews and applies each model, loads
[`v08-quadratic-cube-handwritten.fe`](fixtures/authoring/v08-quadratic-cube-handwritten.fe)
and [`v08-string-handwritten.fe`](fixtures/authoring/v08-string-handwritten.fe)
in separate real engines, runs [`v08-models.cmd`](fixtures/authoring/v08-models.cmd)
plus one representative value in both, and compares every printed value. The
68-check transcript, value table, source map, generated sources, author JSON,
CLI transcripts, V01 output and screenshot are in
[`V08-02-native`](validation/V08-02-native/checks.txt).

Commands run from the repository root. `src/` is unchanged; `bin/` holds the
V08 rebuild of the unchanged source.

```powershell
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
cmake -S . -B build-v08-gui -G 'MinGW Makefiles' -DEVOLVER_BUILD_CLI=OFF `
  -DEVOLVER_BUILD_GUI=ON '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' -DCMAKE_BUILD_TYPE=Release
cmake --build build-v08-gui --parallel 8 --clean-first
& build-v08-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-models planning/gui/validation/V08-02-native
# regressions: --verify-quantities, --verify-authoring, --verify-expressions,
# --verify-constraints, --verify-actions, --verify-viewport, --verify-selection
# into V08-02-<route>; --verify planning/gui/validation/V08-02-shell
cmake -DEVOLVER_EXECUTABLE:FILEPATH="$PWD/bin/evolver.exe" -P scripts/smoke.cmake
py -3 gui/protocol/test_real_engine.py bin/evolver-engine.exe
ctest --test-dir build-protocol --output-on-failure
py -3 gui/authoring/generate_method_catalog.py --check
py -3 planning/gui/validation/V01-check-contracts.py
git diff --check
```

```sh
# Git Bash (native); WSL runs validation/V08-02-native/wsl-cli.sh from the root
V=planning/gui/validation/V08-02-native; F=planning/gui/fixtures/authoring
bin/evolver.exe -p1 -x $V/v08-quadratic-generated.fe < $V/v08-02-cube.cmd
bin/evolver.exe -p1 -x $F/v08-quadratic-cube-handwritten.fe < $V/v08-02-cube.cmd
bin/evolver.exe -p1 -x $V/v08-string-generated.fe < $V/v08-02-string.cmd
bin/evolver.exe -p1 -x $F/v08-string-handwritten.fe < $V/v08-02-string.cmd
wsl -d Ubuntu -- sh planning/gui/validation/V08-02-native/wsl-cli.sh
py -3 planning/gui/validation/V08-02-native/compare-cli.py
```

| Check | Result |
| --- | --- |
| native V08-02 gate | **68/68**, exit 0; real Qt widgets, active and separate real engines |
| published settings | `soapfilm`/`quadratic`/`lagrange_order` 2/dimension 3 and `string`/`linear`/1/2; counts and quantities identical JSON in both engines |
| generated vs handwritten in the engine | cube **13/13**, string **13/13** identical `%.17g` strings over load, `g 5`, `r; g 10` ([table](validation/V08-02-native/models.txt)) |
| quadratic cube | energy `5.9999999999999769 -> 4.8371633567188965`, 50 -> 194 vertices, volume `0.99999999938681172` (threshold 1e-8) |
| string | length `4 -> 3.6407188844978187`, enclosed area `1` (threshold 1e-8) |
| native CLI | generated = handwritten = GUI engine, 13/13 for both ([comparison](validation/V08-02-native/cli-compare.txt)) |
| WSL CLI | generated = handwritten 13/13 for both; cube 11/13 equal to native, worst 1.1e-15 relative; string 13/13 |
| V08-01 / authoring / expressions / constraints regressions | **62/62**, **99/99**, **67/67**, **74/74** |
| actions / viewport / selection / shell | **70/70**, **46/46**, **84/84**, **24/24** (NVIDIA RTX 4080 SUPER, OpenGL 4.6) |
| real-engine harness / protocol / smoke | 41 groups; 2/2; `6 -> 4.90465376266204` |
| V01 inventory | **692/692**; 78 rows, 26 families, 14 continuation cards ([output](validation/V08-02-native/v01-contracts.txt)) |
| numerical tolerance | exact strings within a platform; 1e-12 relative across platforms (measured 1.1e-15) |

Not yet run, because their cards are open: the V08 phase gate's periodic
(V08-03) and simplex (V08-04) representatives, and the Lagrange point-list
representatives of V08-02a.

## Phase V08 - Quantities and advanced models (family V08-01)

Phase V08 is **incomplete**: of its four family cards only V08-01 (named
quantities and method instances) has run. The native `--verify-quantities`
route re-reads `src/quantity.c` and compares all 123 `basic_gen_methods[]`
rows with the browser. From the Cube wireframe template it builds, through the
real Author, Constraints-and-boundaries, Quantities-and-methods and Expression
builder widgets, a film with `GRAV = 0.5`, `TARGETVOL = 1`, the named instance
`cvol` (global `facet_vector_integral`, q3 = `z`), `vol fixed = TARGETVOL
tolerance 1e-9 method cvol`, `pot energy modulus GRAV` (inline global
`facet_vector_integral`, q3 = `z ^ 2 / 2`), `flux info_only`
(`facet_2form_integral` x, y, z), `toplen` (`edge_scalar_integral 1`) on the
top edges and `zsum` (`vertex_scalar_integral z`) on the top vertices. It
checks the refusals, the generated and imported source maps, imports of the
handwritten reference, `fe/qmound.fe` and `fe/knotty.fe`, then previews and
applies the model, loads
[`v08-quantities-handwritten.fe`](fixtures/authoring/v08-quantities-handwritten.fe)
in a separate real engine, runs
[`v08-quantities.cmd`](fixtures/authoring/v08-quantities.cmd) in both, and
compares every printed value. The 62-check transcript, value table, source map,
generated source, author JSON, CLI transcripts, V01 output and screenshot are in
[`V08-native`](validation/V08-native/checks.txt).

Commands run from the repository root. `src/` is unchanged; `bin/` had lost its
engine, so the headless CLI and `evolver-engine` were rebuilt from the
unchanged source ([build log](validation/V08-native/engine-build.txt)):

```powershell
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
cmake -S . -B build-v08-native -G 'MinGW Makefiles' -DEVOLVER_BUILD_CLI=ON `
  -DEVOLVER_HEADLESS=ON -DEVOLVER_BUILD_ENGINE=ON -DCMAKE_BUILD_TYPE=Release `
  '-DCMAKE_POLICY_VERSION_MINIMUM=3.5'
cmake --build build-v08-native --parallel 8
cmake -S . -B build-v08-gui -G 'MinGW Makefiles' -DEVOLVER_BUILD_CLI=OFF `
  -DEVOLVER_BUILD_GUI=ON '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' -DCMAKE_BUILD_TYPE=Release
cmake --build build-v08-gui --parallel 8
& build-v08-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-quantities planning/gui/validation/V08-native
# regressions: --verify-authoring, --verify-expressions, --verify-constraints,
# --verify-actions, --verify-viewport, --verify-selection into V08-<route>;
# --verify planning/gui/validation/V08-shell
cmake -DEVOLVER_EXECUTABLE:FILEPATH="$PWD/bin/evolver.exe" -P scripts/smoke.cmake
py -3 gui/protocol/test_real_engine.py bin/evolver-engine.exe
ctest --test-dir build-protocol --output-on-failure
py -3 gui/authoring/generate_method_catalog.py --check
py -3 planning/gui/validation/V01-check-contracts.py
git diff --check
```

```sh
# Git Bash (native); WSL runs validation/V08-native/wsl-cli.sh from the root
V=planning/gui/validation/V08-native
bin/evolver.exe -p1 -x $V/v08-generated.fe < $V/v08-cli.cmd
bin/evolver.exe -p1 -x planning/gui/fixtures/authoring/v08-quantities-handwritten.fe < $V/v08-cli.cmd
wsl -d Ubuntu -- sh planning/gui/validation/V08-native/wsl-cli.sh
```

| Check | Result |
| --- | --- |
| native V08-01 gate | **62/62**, exit 0; real Qt widgets, active and separate real engines |
| method catalog | 123/123 rows equal to `src/quantity.c` at run time; generator `--check` passes |
| generated vs handwritten in the engine | **44/44** identical `%.17g` strings over 4 stages ([table](validation/V08-native/quantities.txt)) |
| published quantities | `quantities` and `counts` identical JSON in both engines |
| fixed volume | worst deviation `1.0654677140564672e-10`; threshold 1e-8 |
| energy | `6.2499999999999991` at load, `4.9889975661045138` after `r; g 10; r; g 10` |
| IR round trips | generated-source import and handwritten import both equal the visual IR |
| native CLI | generated = handwritten = GUI engine, 44/44 ([generated](validation/V08-native/cli-native-v08-generated.txt), [handwritten](validation/V08-native/cli-native-v08-handwritten.txt)) |
| WSL CLI | generated = handwritten 44/44; 19/44 equal to native, worst 4.3e-14 relative ([transcript](validation/V08-native/cli-wsl-v08-generated.txt)) |
| authoring / expressions / constraints regressions | **99/99**, **67/67**, **74/74** |
| actions / viewport / selection / shell | **70/70**, **46/46**, **84/84**, **24/24** (NVIDIA OpenGL) |
| real-engine harness / protocol / smoke | 41 groups; 2/2; `6 -> 4.90465376266204` |
| V01 inventory | **687/687**; 78 rows, 26 families, 13 continuation cards ([output](validation/V08-native/v01-contracts.txt)) |
| numerical tolerance | exact strings within a platform; 1e-12 relative across platforms (measured 4.3e-14) |

Not yet run, because their cards are open: the V08 phase gate's higher-order
(V08-02), periodic (V08-03) and simplex (V08-04) representatives.

## Phase V07 - Constraints and boundaries authoring

The native `--verify-constraints` route starts a **New empty** soap-film
document in R^3 and builds a constrained, parameterized model through the real
Author, Constraints-and-boundaries and Expression builder widgets: parameters
`RMAX = 1` and `ZMAX = RMAX / 2`, constraints `z = ZMAX` and
`x^2 + y^2 = RMAX^2`, a one-parameter boundary `x1: RMAX * cos(p1)`,
`x2: RMAX * sin(p1)`, `x3: -ZMAX`, 12 vertices (6 on both constraints, 6 on the
boundary by their `p1` values), 18 edges with the same assignments and 6 oriented
quads. It checks the refusals of invalid names, values, formulas, components and
assignments, the generated and imported source maps, and imports of the
handwritten reference, `fe/cat.fe` and `fe/mound.fe`. Then it previews and
applies the model, loads
[`v07-catenoid-handwritten.fe`](fixtures/authoring/v07-catenoid-handwritten.fe)
in a separate real engine, runs
[`v07-residuals.cmd`](fixtures/authoring/v07-residuals.cmd) in both, and compares
every printed value. The **74-check** transcript, residual table, source map,
generated source, author JSON, CLI transcripts and screenshot are in
[`V07-native`](validation/V07-native/checks.txt).

Commands run from the repository root (`bin/` and `build-v05-wsl/` hold the V05
engine builds; `src/` is unchanged):

```powershell
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
cmake -S . -B build-v07-gui -G 'MinGW Makefiles' -DEVOLVER_BUILD_CLI=OFF `
  -DEVOLVER_BUILD_GUI=ON '-DCMAKE_POLICY_VERSION_MINIMUM=3.5'
cmake --build build-v07-gui --parallel 8
& build-v07-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-constraints planning/gui/validation/V07-native
& build-v07-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-authoring planning/gui/validation/V07-authoring
& build-v07-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-expressions planning/gui/validation/V07-expressions
& build-v07-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-actions planning/gui/validation/V07-actions
& build-v07-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-viewport planning/gui/validation/V07-viewport
& build-v07-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-selection planning/gui/validation/V07-selection
& build-v07-gui/gui/bin/evolver-gui.exe --verify planning/gui/validation/V07-shell
cmake -DEVOLVER_EXECUTABLE:FILEPATH="$PWD/bin/evolver.exe" -P scripts/smoke.cmake
py -3 gui/protocol/test_real_engine.py bin/evolver-engine.exe
ctest --test-dir build-v05-protocol --output-on-failure
py -3 planning/gui/validation/V01-check-contracts.py
git diff --check
```

```sh
# Git Bash (native) and WSL; shell redirection, not a PowerShell pipe
V=planning/gui/validation/V07-native
bin/evolver.exe -p1 -x $V/v07-generated.fe < $V/v07-cli.cmd
bin/evolver.exe -p1 -x planning/gui/fixtures/authoring/v07-catenoid-handwritten.fe < $V/v07-cli.cmd
EVOLVERPATH="$PWD/fe:$PWD/doc" build-v05-wsl/bin/evolver -p1 -x $V/v07-generated.fe < $V/v07-cli.cmd
EVOLVERPATH="$PWD/fe:$PWD/doc" build-v05-wsl/bin/evolver -p1 -x \
  planning/gui/fixtures/authoring/v07-catenoid-handwritten.fe < $V/v07-cli.cmd
```

| Check | Result |
| --- | --- |
| native V07 gate | **74/74**, exit 0; real Qt widgets, active and separate real engines |
| generated vs handwritten in the engine | **44/44** identical `%.17g` strings over 4 stages ([table](validation/V07-native/residuals.txt)) |
| published declarations | `constraints`, `boundaries` and `counts` identical JSON in both engines |
| residuals | c1 `0`, b1 `0`, c2 at most `5.1070259132757201e-15`; threshold 1e-12 absolute |
| energy | `6` at load, `5.9667262782435158` after `r; g 10`, `5.9831309474453516` after `r; g 20` |
| IR round trips | generated-source import and handwritten import both equal the visual IR by label |
| native CLI | generated = handwritten = GUI engine, 44/44 ([generated](validation/V07-native/cli-native-v07-generated.txt), [handwritten](validation/V07-native/cli-native-v07-catenoid-handwritten.txt)) |
| WSL CLI | generated = handwritten 44/44; 41/44 equal to native, last `r2g20` energy 2.1e-15 relative and c2 residual differ ([transcript](validation/V07-native/cli-wsl-v07-generated.txt)) |
| V02-V05 authoring regression | **99/99** (the unparsable-value check is split; see session V07) |
| V06 expressions / actions / viewport / selection / shell | **67/67**, **70/70**, **46/46**, **84/84**, **24/24** |
| real-engine harness / protocol / smoke | 41 groups; 2/2; `6 -> 4.90465376266204` |
| V01 inventory | **672/672**; 78 rows, 26 families, 9 continuation cards ([output](validation/V07-native/v01-contracts.txt)) |
| numerical tolerance | exact strings within a platform; 1e-12 relative across platforms (measured 2.1e-15) |

The engine and protocol v1 were not changed, so no engine rebuild is claimed.
The recorded engine-lookahead finding (a syntax error reported on the next line)
and the `fe/mound.fe` content-closed body are described in
[session V07](sessions/V07.md); the latter is card [V07a](sessions/V07a.md).

## Phase V06 - Visual expressions

The native `--verify-expressions` route drives the real Expression builder
widgets in the Author workspace and a separate real isolated engine. First it
compares the function catalog with `mathfunc_keywords`/`mathfunc2_keywords` in
`src/datafile.lex` and the emitter's precedence ladder with `src/command.yac`.
Then it builds and commits the parameter `side = (3 + 2) / 4` and the body target
volume `side ^ 3 / 1.953125` through the widgets, and builds arithmetic,
attribute, aggregate and boolean expressions the same way. It adds a text import
and 56 Builder/constructor cases. It writes the generated model and a `.cmd`
fixture that prints each generated expression next to handwritten text. Then it
loads that model in the separate engine and compares the printed values. The
**67-check** transcript, the per-case table (`expressions.txt`), node trees,
fixtures, CLI transcripts and screenshot are in
[`V06-native`](validation/V06-native/checks.txt).

Commands run from the repository root (`bin/` and `build-v05-wsl/` hold the fresh
V05 engine builds; `src/` is unchanged):

```powershell
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
cmake -S . -B build-v06-gui -G 'MinGW Makefiles' -DEVOLVER_BUILD_CLI=OFF `
  -DEVOLVER_BUILD_GUI=ON '-DCMAKE_POLICY_VERSION_MINIMUM=3.5'
cmake --build build-v06-gui --parallel 8
& build-v06-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-expressions planning/gui/validation/V06-native
& build-v06-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-authoring planning/gui/validation/V06-authoring
& build-v06-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-actions planning/gui/validation/V06-actions
& build-v06-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-viewport planning/gui/validation/V06-viewport
& build-v06-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-selection planning/gui/validation/V06-selection
& build-v06-gui/gui/bin/evolver-gui.exe --verify planning/gui/validation/V06-shell
cmake -DEVOLVER_EXECUTABLE:FILEPATH="$PWD/bin/evolver.exe" -P scripts/smoke.cmake
py -3 gui/protocol/test_real_engine.py bin/evolver-engine.exe
ctest --test-dir build-v05-protocol --output-on-failure
py -3 planning/gui/validation/V01-check-contracts.py
git diff --check
```

```sh
# Git Bash (native) and WSL; shell redirection, not a PowerShell pipe
bin/evolver.exe -p1 -x planning/gui/validation/V06-native/v06-expressions.fe \
  < planning/gui/validation/V06-native/v06-expressions.cmd
EVOLVERPATH="$PWD/fe:$PWD/doc" build-v05-wsl/bin/evolver -p1 -x \
  planning/gui/validation/V06-native/v06-expressions.fe \
  < planning/gui/validation/V06-native/v06-expressions.cmd
```

| Check | Result |
| --- | --- |
| native V06 gate | **67/67**, exit 0; real Qt widgets and isolated engine |
| generated vs handwritten in the engine | **63/63** identical `%.17g` strings; 26/26 recorded values |
| grouping proofs | `-2 ^ 2`=-4 / `(-2) ^ 2`=4; `1 < 2 < 3`=0 / `(1 < 2) < 3`=1; `2 ^ 3 ^ 2`=64 / `2 ^ (3 ^ 2)`=512; `!(0 == 2)`=1 / `(!0) == 2`=0 |
| visually built model values | parameter `side` **1.25**, body target **1** |
| native CLI reproduction | 63/63 identical to handwritten and to GUI-engine values ([transcript](validation/V06-native/cli-native.txt)) |
| WSL CLI reproduction | 63/63 identical to handwritten; 62/63 equal to native ([transcript](validation/V06-native/cli-wsl.txt)) |
| platform finding | `1.5D+2`: **150** native, **1.5** glibc (`atof`); lexeme kept, portability warning added |
| catalog / grammar | 22 unary + 7 binary functions exact; precedence and associativity rows match |
| V02-V05 authoring regression | **98/98** |
| actions regression | 69/70 then **70/70** x3 after waiting for transcript output (pre-existing flake reproduced on the V05 build) |
| viewport / selection / shell | **46/46**, **84/84**, **24/24** |
| real-engine harness / protocol / smoke | 41 groups; 2/2; `6 -> 4.90465376266204` |
| V01 inventory | **668/668**; 78 rows, 26 families, 8 continuation cards |
| numerical tolerance | none needed: values are compared as exact engine-printed strings |

The engine and protocol v1 were not changed, so no engine rebuild is claimed.
A PowerShell pipe into `evolver.exe` prepends a byte-order mark and fails with
`ERROR 3658`; that attempt is not counted, and the recorded CLI runs use `<`.

## Phase V05 - Facet and body tools

The native `--verify-authoring` route now runs V02-V05 in one real Qt window.
Starting from the visually built V04 wireframe, it detects a deliberately broken
edge loop without starting an engine, constructs and reverses six oriented
facets, checks their normals, assembles one consistently oriented body, assigns
target volume 1, and detects one deliberately reversed body incidence. It then
previews in a disposable real engine, explicitly applies through the ordinary
active-engine load route, evolves, refines, and proves the author source and
history remain unchanged. The **98-check** transcript, generated source and real
OpenGL overlay image are in [`V05-native`](validation/V05-native/checks.txt).

Commands run from the repository root (fresh directories were used because the
older caches name a previous checkout path):

```powershell
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
cmake -S . -B build-v05-gui -G 'MinGW Makefiles' -DEVOLVER_BUILD_CLI=OFF `
  -DEVOLVER_BUILD_GUI=ON '-DCMAKE_POLICY_VERSION_MINIMUM=3.5'
cmake --build build-v05-gui --parallel 2
cmake -S . -B build-v05-native -G 'MinGW Makefiles' -DEVOLVER_BUILD_CLI=ON `
  -DEVOLVER_BUILD_ENGINE=ON -DEVOLVER_BUILD_GUI=OFF -DEVOLVER_HEADLESS=ON `
  '-DCMAKE_POLICY_VERSION_MINIMUM=3.5'
cmake --build build-v05-native --parallel 2
& build-v05-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-authoring planning/gui/validation/V05-native
Get-Content planning/gui/fixtures/authoring/v05-cube-check.cmd | `
  & bin/evolver.exe -p1 -x planning/gui/validation/V05-native/v05-authored-cube.fe
cmake -DEVOLVER_EXECUTABLE:FILEPATH="$PWD/bin/evolver.exe" -P scripts/smoke.cmake
py -3 gui/protocol/test_real_engine.py bin/evolver-engine.exe
py -3 planning/gui/validation/V01-check-contracts.py
ctest --test-dir build-v05-protocol --output-on-failure
& build-v05-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-viewport planning/gui/validation/V05-viewport
& build-v05-gui/gui/bin/evolver-gui.exe --engine bin/evolver-engine.exe `
  --model fe/cube.fe --directory . --verify-selection planning/gui/validation/V05-selection
& build-v05-gui/gui/bin/evolver-gui.exe --verify planning/gui/validation/V05-shell
git diff --check
```

```sh
cmake -S . -B build-v05-wsl -DEVOLVER_BUILD_CLI=ON -DEVOLVER_BUILD_ENGINE=ON \
  -DEVOLVER_BUILD_GUI=OFF -DEVOLVER_OUTPUT_DIRECTORY="$PWD/build-v05-wsl/bin"
cmake --build build-v05-wsl --parallel 2
EVOLVERPATH="$PWD/fe:$PWD/doc" cmake \
  -DEVOLVER_EXECUTABLE="$PWD/build-v05-wsl/bin/evolver" -P scripts/smoke.cmake
EVOLVERPATH="$PWD/fe:$PWD/doc" build-v05-wsl/bin/evolver -p1 -x \
  planning/gui/validation/V05-native/v05-authored-cube.fe \
  < planning/gui/fixtures/authoring/v05-cube-check.cmd
python3 gui/protocol/test_real_engine.py build-v05-wsl/bin/evolver-engine
ctest --test-dir build-v05-wsl-protocol --output-on-failure
```

| Check | Result |
| --- | --- |
| native combined V02-V05 gate | **98/98**, exit 0; real Qt window, OpenGL and isolated engines |
| invalid author topology | broken loop and reversed body incidence detected before simulation; Preview/Apply blocked |
| closed cube preview/apply | author V/E/F/B **8/12/6/1**; engine V/E/F/B **14/36/24/1**, target and initial volume **1** |
| evolve and volume | energy **6 -> 5.1124931277273982**; native volume **1**, absolute threshold **1e-10** |
| WSL CLI reproduction | energy **6 -> 5.1124931277273973**; volume **0.99999999999999978** |
| runtime/author separation | runtime refine **50/144/96/1**; author source/history remain exact |
| native and WSL fresh legacy build | pass; existing compiler warnings only |
| native and WSL real-engine harness | pass, **41 groups** each |
| native and WSL protocol | pass, **2/2** each |
| native and WSL legacy smoke | pass; energy **6 -> 4.90465376266204** |
| native viewport / selection / shell regressions | **46/46**, **84/84**, **24/24**; Intel Graphics OpenGL **4.6.0** |
| V01 authoring inventory | **661/661**, 78 rows and 25 grammar families |
| graphics | real Windows OpenGL author overlay inspected; normals and oriented faces visible |
| protocol / engine source | unchanged; only the Qt client records the executable path needed for disposable preview |
| paths / whitespace / diff | evidence links pass V01 audit; untracked V05 files have no trailing whitespace; `git diff --check` exit 0 with LF/CRLF advisories only |

The first attempts to reuse `build-gui`, `build-protocol`, and `build-wsl` failed
because their CMake caches refer to `C:/Users/Henry/Documents/evolver`, not this
checkout. No result from those failed cache checks is represented as a passing
test; the fresh V05 directories above are the recorded passes.

## Phase V04 - Vertex and edge tools

The native `--verify-authoring` route now runs the V02/V03 gates and the V04
editor gate in one real Qt window. It constructs a string and cube wireframe from
empty documents through placement/connection operations, tests exact coordinate
and higher-dimensional entry, exercises deletion and exact undo/redo, validates
both emitted files in disposable isolated engines, and confirms the active
simulation identity and revision never move. The **76-check** transcript,
generated models, author workplane screenshot, and preserved V02/V03 artifacts
are in [`V04-native`](validation/V04-native/checks.txt).

Commands run from the repository root:

```powershell
py -3 planning/gui/validation/V01-check-contracts.py
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
cmake --build build-gui --parallel 2
cmake --build build-native --parallel 2
$p=Start-Process build-gui/gui/bin/evolver-gui.exe -ArgumentList @(
  '--engine', (Resolve-Path build-native/bin/evolver-engine.exe),
  '--model', (Resolve-Path fe/cube.fe), '--directory', (Resolve-Path .),
  '--verify-authoring', (Resolve-Path planning/gui/validation/V04-native)) `
  -PassThru -Wait
cmake -DEVOLVER_EXECUTABLE:FILEPATH="$((Resolve-Path `
  'build-native/bin/evolver.exe').Path)" -P scripts/smoke.cmake
ctest --test-dir build-protocol --output-on-failure
git diff --check
```

```sh
cmake --build build-wsl --parallel 2
EVOLVERPATH="$PWD/fe:$PWD/doc" \
  cmake -DEVOLVER_EXECUTABLE="$PWD/build-wsl/bin/evolver" -P scripts/smoke.cmake
build-wsl/bin/evolver -p1 -x planning/gui/validation/V04-native/v04-string.fe \
  < planning/gui/fixtures/authoring/v04-wire-check.cmd
build-wsl/bin/evolver -p1 -x planning/gui/validation/V04-native/v04-cube-wireframe.fe \
  < planning/gui/fixtures/authoring/v04-wire-check.cmd
ctest --test-dir build-wsl-protocol --output-on-failure
```

Results:

| Check | Result |
| --- | --- |
| V03 prerequisite | complete, prior real-engine **59/59** evidence inspected |
| V01 inventory after coverage update | **661/661**, exit 0; 78 rows and 25 grammar families |
| native combined V02-V04 gate | **76/76**, exit 0 |
| string visual construction | real engine V/E/F/B **2/1/0/0**, energy **1** |
| cube-wireframe visual construction | real engine V/E/F/B **8/12/0/0**, energy **0**; expected no-facet notices |
| exact document undo | JSON, canonical source, AuthorIds, topology, values, and selection compare exactly; no tolerance |
| active simulation isolation | PID, session, generation, and revision compare exactly before/after |
| higher-dimensional coordinates | five expressions retained exactly; no binary64 conversion |
| native GUI and engine build | pass, Qt 6.8.3 / MinGW-w64 GCC 13.1.0 |
| native graphics regressions | viewport **46/46**, shared selection **84/84**, shell **24/24**; real OpenGL |
| native and WSL protocol | **2/2** on each platform |
| native and cached-WSL legacy build/smoke | pass; energy **6 -> 4.90465376266204** on both |
| native and WSL CLI generated-model sample | exact printed string/cube counts and energies above; exit 0 |
| protocol / engine source | unchanged; no new message or numerical path |
| whitespace/path/diff | `git diff --check` exit 0; only Git's LF-to-CRLF checkout advisories |

The author overlay image was visually inspected. It is the separate X/Y
workplane, not an engine snapshot, while the exact coordinate table remains the
authority for Z and higher dimensions. No headless result substitutes for the
real-window checks.

## Phase V03 - Source import foundation

The native acceptance route remains `evolver-gui --verify-authoring`; it first
reruns all V02 document/emitter checks, then imports the lossless V03 fixture,
patches one coordinate, validates the byte-preserved result in a fresh real
engine, and exercises invalid-source retention. Raw edited/invalid source and the
**59-check** transcript are in [`V03-native`](validation/V03-native/checks.txt).

Commands run from the repository root:

```powershell
py -3 planning/gui/validation/V01-check-contracts.py
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
cmake --build build-gui --parallel 2
cmake --build build-native --parallel 2
$p=Start-Process build-gui/gui/bin/evolver-gui.exe -ArgumentList @(
  '--engine', (Resolve-Path build-native/bin/evolver-engine.exe),
  '--model', (Resolve-Path fe/cube.fe), '--verify-authoring',
  (Join-Path (Get-Location) 'planning/gui/validation/V03-native')) `
  -WorkingDirectory (Get-Location) -WindowStyle Hidden -PassThru -Wait
Get-Content planning/gui/fixtures/authoring/v02-cube-check.cmd |
  build-native/bin/evolver.exe -p1 -x `
  planning/gui/validation/V03-native/lossless-edited.fe
cmake -DEVOLVER_EXECUTABLE:FILEPATH="$((Resolve-Path `
  'build-native/bin/evolver.exe').Path)" -P scripts/smoke.cmake
```

The equivalent cached WSL smoke and original-CLI fixture load were also run with
`EVOLVERPATH="$PWD/fe:$PWD/doc"`; commands and measured results are recorded in the
session evidence below after the final validation run.

Results:

| Check | Result |
| --- | --- |
| V01 prerequisite | **661/661**, exit 0; 78 coverage rows and 25 grammar families |
| native combined V02/V03 gate | **59/59**, exit 0; real native `evolver-engine.exe` |
| preserving edit | exactly one coordinate token changed; all comments, spacing, include spelling and opaque read bytes identical |
| invalid transition | invalid bytes saved identically; complete eight-vertex last-valid IR retained; visual patch refused |
| real-engine imported fixture | accepted without diagnostics in a disposable worker |
| active simulation isolation | PID, session ID, model generation and state revision unchanged |
| native GUI build | pass, Qt 6.8.3 / MinGW-w64 GCC 13.1.0 |
| native engine/CLI build | pass; both `evolver.exe` and `evolver-engine.exe` relinked |
| native and cached-WSL original CLI | edited fixture exit 0; energy **5.8808348113526536**, V/E/F/B **14/36/24/1** on both; exact printed agreement |
| native and cached-WSL smoke | pass; energy **6 -> 4.90465376266204** on both |
| clean WSL build | not repeated: no C engine source changed; V02's retained GCC 15.2 incompatibility remains the recorded unavailable check |
| graphics | no viewport/rendering code changed; existing real-window gates remain the prerequisite, not replaced by this hidden authoring run |
| paths/whitespace/diff | all V03 fixture/evidence links exist; no trailing whitespace in changed V03 sources/docs; `git diff --check` exit 0 with only existing LF/CRLF advisories |

## Phase V02 - Model document and serialization

The native acceptance route is `evolver-gui --verify-authoring`. It constructs a
typed cube with fixed AuthorIds, checks invalid incidence locally, round-trips the
versioned author JSON, and starts separate real engine workers for generated,
handwritten, basic-declaration and engine-invalid candidates. Raw generated
source, JSON and the 33-check transcript are in
[`V02-native`](validation/V02-native/checks.txt).

Commands run from the repository root:

```powershell
py -3 planning/gui/validation/V01-check-contracts.py
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
cmake --build build-gui --parallel 2
cmake --build build-native --parallel 2
$p=Start-Process build-gui/gui/bin/evolver-gui.exe -ArgumentList @(
  '--engine', (Resolve-Path build-native/bin/evolver-engine.exe),
  '--model', (Resolve-Path fe/cube.fe), '--verify-authoring',
  (Join-Path (Get-Location) 'planning/gui/validation/V02-native')) `
  -WorkingDirectory (Get-Location) -WindowStyle Hidden -PassThru -Wait
Get-Content planning/gui/fixtures/authoring/v02-cube-check.cmd |
  build-native/bin/evolver.exe -p1 -x `
  planning/gui/validation/V02-native/cube-generated.fe
cmake -DEVOLVER_EXECUTABLE:FILEPATH="$((Resolve-Path `
  'build-native/bin/evolver.exe').Path)" -P scripts/smoke.cmake
```

```sh
# The first configured build-wsl cache has a deliberately redirected output;
# point smoke at that existing executable.
cmake -DEVOLVER_EXECUTABLE="$PWD/build-wsl/bin/evolver" -P scripts/smoke.cmake
build-wsl/bin/evolver -p1 -x \
  planning/gui/validation/V02-native/cube-generated.fe \
  < planning/gui/fixtures/authoring/v02-cube-check.cmd

# Clean GCC 15.2 diagnostic run (failed in legacy code as recorded below).
cmake -S . -B build-wsl-v02 -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build-wsl-v02 --parallel 2
```

Results:

| Check | Result |
| --- | --- |
| V01 prerequisite | **654/654**, exit 0 |
| native V02 gate | **33/33**, exit 0 |
| generated/handwritten state | V/E/F/B **14/36/24/1**; energy **6/6**, absolute tolerance **1e-15**; identical body state |
| isolation | active PID/session/model generation/state revision unchanged |
| native GUI build | pass with pinned Qt 6.8.3 / MinGW GCC 13.1.0 |
| native engine build | pass; CLI and bridge engine relinked |
| native and WSL original CLI | generated cube exit 0; `V02 GENERATED 6 14 36 24 1` |
| native and cached WSL smoke | pass; energy **6 -> 4.90465376266204** on both |
| clean WSL build | failed under GCC 15.2: first `wait()` had no declaration in `evalmore.c`; enabling its already-present system include exposed conflicting `knot_thickness_id` declarations in `knot1.c`; diagnostic edit reverted |
| graphics | no viewport/rendering code changed; existing real-window gates remain the prerequisite, not replaced by this hidden authoring run |

The clean WSL failure is retained as unavailable validation, not called a pass.
It is a legacy GCC-15 compatibility batch beyond V02; the cached WSL and freshly
rebuilt native executables both pass the phase's runtime sample.

## Phase V01 - Authoring contracts

V01 is a documentation/contract phase and changes no C/C++ executable, protocol
schema or action registry. Its prerequisite is the complete phase-20 gate directly
below: 113 native checkpoint checks, all earlier real Qt/engine/graphics journeys,
both 41-group real-engine harnesses and protocol suites, and native/WSL legacy
smoke. Those results were inspected before V01 work started.

The phase gate is the committed static audit
[`V01-check-contracts.py`](validation/V01-check-contracts.py). It reads the real
lexer/grammar and both coverage inventories rather than a copied keyword list.

Commands run from the repository root:

```powershell
# `python` is the disabled Microsoft Store alias on this machine; the installed
# Python launcher is the working command.
python planning/gui/validation/V01-check-contracts.py
py -3 planning/gui/validation/V01-check-contracts.py

# documentation/path/whitespace checks
py -3 planning/gui/validation/V01-check-contracts.py
$files = @('gui/authoring/README.md', 'planning/gui/sessions/V01.md',
  'planning/gui/sessions/V06a.md', 'planning/gui/sessions/V08a.md',
  'planning/gui/sessions/V08b.md', 'planning/gui/sessions/V08c.md',
  'planning/gui/sessions/V10a.md', 'planning/gui/sessions/V11a.md',
  'planning/gui/sessions/V12a.md', 'gui/authoring/fixtures.csv',
  'gui/authoring/grammar-families.csv',
  'planning/gui/validation/V01-check-contracts.py')
Select-String -Path $files -Pattern '[ \t]+$'
Test-Path gui/authoring/README.md,planning/gui/sessions/V01.md,
  planning/gui/validation/V01-check-contracts.py,
  planning/gui/validation/V01-contracts.txt
git diff --check
git status --short
```

Results:

| Check | Result |
| --- | --- |
| `python ...` | unavailable: Microsoft Store alias reported Python was not found |
| `py -3 ...` | **654/654 checks, exit 0** |
| inventory | 77 authoring rows; 25 grammar families; accepted action inventory 200 unique rows |
| live lexer audit | datafile 179; command 270; toggles 115; internal variables 104; unary/binary math 22/7; colors 22 |
| grammar audit | 76 nonterminals; required sequence/expression/array/selector/set/unset families present |
| continuation audit | V06a, V08a, V08b, V08c, V10a, V11a and V12a all have bounded scope, gate and copy/paste prompt |
| link/path check | all four new Markdown link targets and all fixture/source paths exist |
| whitespace check | no trailing whitespace in new V01 files; `git diff --check` exit 0 with only pre-existing LF/CRLF advisories |
| executable validation | not applicable: no executable or protocol source changed; phase-20 real-engine/graphics/smoke evidence remains the prerequisite |

The gate also checks that every coverage row has exactly one concrete fixture
mapping, every mapped path exists, every family points to known coverage and
fixture IDs, and the required model/program IR, identity, runtime binding, source
map, lossless source, transition, undo, engine-authority and action-registry
contracts exist. Raw output is retained in
[`V01-contracts.txt`](validation/V01-contracts.txt).

## Phase 20 - Checkpoints and recovery

The native `--verify-checkpoints` real-window gate passes **113 checks,
exit 0** on an NVIDIA GeForce RTX 4080 SUPER against the real isolated engine,
including a real `TerminateProcess` crash of the engine process and a plain
command-line Evolver reading the checkpoint's own dump. Evidence:
[20-native-checkpoints](validation/20-native-checkpoints/checks.txt), with the
checkpoint store, the deliberately damaged copies and the CLI transcript
retained beside it, and the committed CLI fixture in
[20-cli-checkpoints](validation/20-cli-checkpoints/fixture.txt).

Commands, run from the repository root:

```powershell
$env:Path = "C:\Program Files\CMake\bin;C:\Qt\6.8.3\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;$env:Path"
cmake --build build-gui --parallel 4
$env:EVOLVERPATH = "$PWD\fe;$PWD\doc"

# phase-20 acceptance gate (real window, real engine, real crash, real CLI)
build-gui/gui/bin/evolver-gui.exe --engine <repo>/build-gui/gui/bin/evolver-engine.exe `
  --directory <repo> --model <repo>/fe/cube.fe `
  --verify-checkpoints planning/gui/validation/20-native-checkpoints

# regressions of every earlier acceptance run against this build
build-gui/gui/bin/evolver-gui.exe ... --verify-<name> planning/gui/validation/20-regress-<name>
build-gui/gui/bin/evolver-gui.exe --verify           planning/gui/validation/20-regress-shell
# note: --verify-workflow asserts the no-model startup prompt, so it is run
# without --model.

# the committed CLI fixture, in a scratch directory
build-native/bin/evolver.exe -p1 -x -f planning/gui/fixtures/commands/checkpoints.cmd <repo>/fe/cube.fe
build-native/bin/evolver.exe -p1 -x -f planning/gui/fixtures/commands/checkpoints-restore.cmd checkpoint-fixture.dmp

# engine, protocol and legacy checks
py -3 gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe
wsl -d Ubuntu -- python3 gui/protocol/test_real_engine.py build-wsl/bin/evolver-engine
ctest --test-dir build-protocol --output-on-failure
wsl -d Ubuntu -- ctest --test-dir build-wsl-protocol --output-on-failure
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
wsl -d Ubuntu -- cmake -DEVOLVER_EXECUTABLE=$PWD/build-wsl/bin/evolver -P scripts/smoke.cmake
git diff --check
```

No engine source changed in this phase: protocol v1 is untouched and `src/` is
unmodified, so the legacy and harness checks are regressions rather than
verification of new engine behaviour. No new registry entry was needed: a
checkpoint is `file.dump` and a restore is `startup.load`.

### Results

| Check | Result |
| --- | --- |
| `--verify-checkpoints` (real window, real engine, real crash, real CLI) | **113 checks, exit 0** |
| earlier GUI regressions | bridge 48, state 36, geometry 28, viewport 46, workflow 62, actions 70, selection 84, evolution 97, mesh 101, model 100, analysis 34, display 74, source 27, files 84, shell 24 - all 0 failures |
| native / WSL real-engine harness | 41 groups each, exit 0 |
| native / WSL protocol CTest | 2/2 each |
| native / WSL legacy smoke | `Smoke energy: 6 -> 4.90465376266204` both |
| `git diff --check` | clean; pre-existing LF/CRLF advisories only |

### Restore fidelity, measured

`fe/cube.fe`, then `g 10`, `r`, `g 10`; checkpoint; `g 20` to move the surface
away; restore.

| Value | Checkpointed | Restored | Difference |
| --- | --- | --- | --- |
| total energy | `4.9046537626615123` | `4.9046537626615176` | relative **1.09e-15** |
| element counts V/E/F/B | `50 144 96 1` | `50 144 96 1` | identical |
| energy the surface had been moved to | `4.9021109307453123` | - | the restore really moved it back |
| post-crash restore into a fresh engine | - | - | relative **1.45e-15** |
| plain CLI loading the same dump | - | `4.9046537626615176` | relative **1.09e-15** vs the manifest |

The asserted bound is **1e-12 relative** and the measured figure is 1.09e-15,
the same dump/reload bound phase 19 audited: `src/dump.c` writes a coordinate
as `%17.15g`, 15 significant digits where a double needs 17. The gate asserts
counts identical *and* energy within the bound; a restore outside it is
reported as not within fidelity rather than as a success.

The committed CLI fixture prints the same two numbers in two plain processes:
`CHECKPOINT 4.9046537626615123`, `RESTORED 4.9046537626615176`, counts
`50 144 96 1` in both, exit 0 in both.

### Corrupt and incomplete checkpoints

Each damaged copy is made from the good checkpoint, rejected by reading its
own files, and shown to have moved no engine state (`state_revision` and the
published energy are unchanged after each refusal).

| Damage | Reason the manifest gives |
| --- | --- |
| dump truncated to half its size | "it is truncated or was replaced", with both sizes |
| one byte of the dump changed, size unchanged | "the dump's SHA-256 does not match the manifest: the checkpoint is corrupt" |
| dump deleted | "the checkpoint's dump ... is missing" |
| manifest overwritten with non-JSON | "the manifest is not valid JSON (...)" |
| `checkpoint_version` set to 99 | "checkpoint version 99 is not one this build reads" |
| data file replaced by a workspace, with matching size and SHA-256 | "the checkpoint's data file is a GUI workspace, not an engine dump" |

A damaged checkpoint left in the live store is listed as **REJECTED** with its
reason rather than hidden.

### External side effects, and what a restore does not put back

The gate writes a file outside the store, restores, and finds the file still
there; the transcript says a restore "reverses nothing outside it"; neither
"Undo" nor "undone" appears anywhere in the session transcript. The panel's
limits list is asserted to name the file, random-stream and optimizer limits.

The random claim was measured rather than reasoned. `random` draws from
`kb_drand()`, whose Mersenne-Twister state is a static in `src/utility.c`;
no dump writes it and `initialize()` does not reset it - `src/lexinit.c`
re-seeds only `srand`/`srand48`. Two restores of the same checkpoint produced
`0.973821102381653` and `0.886940507336422`, so the stream is **not** put back,
and the panel, the manifest and the gate all now say so.

### Bounded autosave

With autosave off and the model changed, nothing at all was written. With the
interval at 1 s and the bound at 2, five one-iteration runs produced autosaves
and **2 of a bound of 2** were kept; every kept autosave validated like a
manual checkpoint; the user-labelled checkpoint survived rotation; and the
number of `.dmp` files in the store equalled the number of manifests, so no
dump was orphaned by rotation.

### Crash restart

The engine process was terminated with a real `TerminateProcess`. The window
stayed usable, recovery choices appeared rather than an automatic restore, the
offer said "Nothing has been restored" and that restarting "does not undo
anything this session wrote", and the on-disk recovery record was still marked
unclean and named the newest valid checkpoint of that session. Choosing the
restore started a fresh isolated engine, restored the pre-crash checkpoint
within the bound (1.45e-15), and the recovered session answered
`print 98760` normally. A record written as clean is not offered as a crash on
the next scan.

### Not exercised, recorded not hidden

- The checkpoint store defaults to the per-user application data directory;
  the gate points it at its own evidence directory, so the default location is
  not exercised.
- Only `fe/cube.fe` is checkpointed. The fidelity bound comes from
  `src/dump.c`'s format rather than from the model, but no second model was
  measured.
- The refusal to restore into an engine with a different `real_kind`,
  `max_coordinates` or `element_id_bits` is implemented and read from the
  manifest, but this build has one engine configuration, so it was not
  exercised against a genuinely different build.
- A full second process start of the GUI after a crash is not part of the
  gate; the recovery record's lifecycle is exercised by writing another
  session's record and rescanning.
- Autosave was measured at a 1 s interval and a bound of 2, not at the
  defaults of 120 s and 5.

## Phase 19 - Files, exports and reproducibility

The native `--verify-files` real-window gate passes **84 checks, exit 0** on an
NVIDIA GeForce RTX 4080 SUPER against the real isolated engine, and the plain
CLI reproduces the session's energy **digit for digit** (`5.1124931277273973`
both, relative difference **0**). Evidence:
[19-native-files](validation/19-native-files/checks.txt), with every file it
wrote retained beside it, the CLI replay transcript in
`19-native-files/cli-replay/cli.txt`, the committed CLI fixture run in
[19-cli-files](validation/19-cli-files/fixture.txt) and the dump/reload audit in
[19-dump-reload](validation/19-dump-reload/audit.txt).

Commands, run from the repository root:

```powershell
$env:Path = "C:\Program Files\CMake\bin;C:\Qt\6.8.3\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;$env:Path"
cmake --build build-gui --parallel 4
Copy-Item build-native/bin/evolver-engine.exe build-gui/gui/bin/evolver-engine.exe -Force
$env:EVOLVERPATH = "$PWD\fe;$PWD\doc"

# phase-19 acceptance gate (real window, real engine, real plain-CLI replay)
build-gui/gui/bin/evolver-gui.exe --engine <abs>/build-gui/gui/bin/evolver-engine.exe `
  --directory <repo> --model <repo>/fe/cube.fe `
  --verify-files planning/gui/validation/19-native-files

# regressions of every earlier acceptance run against this build
build-gui/gui/bin/evolver-gui.exe ... --verify-<name> planning/gui/validation/19-regress-<name>
build-gui/gui/bin/evolver-gui.exe --verify           planning/gui/validation/19-regress-shell

# the committed CLI fixture for the export forms
build-native/bin/evolver.exe -p1 -x -f planning/gui/fixtures/commands/files.cmd fe/cube.fe

# engine, protocol and legacy checks
py -3 gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe
wsl -d Ubuntu -- python3 gui/protocol/test_real_engine.py build-wsl/bin/evolver-engine
ctest --test-dir build-protocol --output-on-failure
wsl -d Ubuntu -- ctest --test-dir build-wsl-protocol --output-on-failure
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
wsl -d Ubuntu -- cmake -DEVOLVER_EXECUTABLE=/mnt/c/.../build-wsl/bin/evolver -P scripts/smoke.cmake
git diff --check
```

No engine source changed in this phase: protocol v1 is untouched and `src/` is
unmodified, so the legacy checks are regressions rather than verification of a
new engine behaviour.

### Results

| Check | Result |
| --- | --- |
| `--verify-files` (real window, real engine, real CLI replay) | **84 checks, exit 0** |
| GUI energy vs plain-CLI replay of the exported history script | `5.1124931277273973` vs `5.1124931277273973`, relative difference **0** |
| committed CLI fixture `files.cmd` | `FILES 5.1124931277273973`, exit 0, five files written |
| earlier GUI regressions | bridge 48, state 36, geometry 28, viewport 46, actions 70, selection 84, evolution 97, mesh 101, model 100, analysis 34, display 74, source 27, workflow 62, shell 24 - all exit 0 |
| native / WSL real-engine harness | 41 groups each, exit 0 |
| native / WSL protocol CTest | 2/2 each |
| native / WSL legacy smoke | `Smoke energy: 6 -> 4.90465376266204` both |
| `git diff --check` | clean; pre-existing LF/CRLF advisories only |

### The export forms, checked as formats

Each export is read back and parsed, not merely found on disk.

| Form | Command actually sent | Checked |
| --- | --- | --- |
| PostScript | `postscript "<path>"` | `%!PS-Adobe` magic and a real `%%BoundingBox` (`29 29 547 547` at camera A, `61 31 515 545` at camera B) |
| OOGL / Pixar | `ooglfile "<path>"` | the engine writes `<path>.quad`; `CPOLY`/`CNPOLY` header |
| binary OFF | `binary_off_file "<path>"` | `OFF BINARY (by Surface Evolver, for evmovie)` magic |
| OFF | `'P'`, then `6`, then the file name | magic, counts, every coordinate triple, every face index in range; **24 faces = the engine's own published facet count**, 14 vertices |
| triangle | `'P'`, then `4`, then the file name | every one of 24 lines is exactly ten numbers |
| Softimage | `'P'`, then `5`, then the base name | both `.mdl` and `.def` written, `SOFTIMAGE` header |

### Dump/reload fidelity (the phase-20 checkpoint bound)

`fe/cube.fe`, `g 10; r; g 10`, runtime settings applied, `dump`, then the dump
reloaded in a fresh process; both runs exit 0 and `check_count` is 0.

| Value | Before | After reload | Difference |
| --- | --- | --- | --- |
| total energy / area | `4.9046537626615123` | `4.9046537626615176` | relative 1.09e-15 |
| body volume | `1.0000000042951509` | `1.0000000042951545` | relative 3.55e-15 |
| body pressure | `3.2708937381290375` | `3.2708937381290402` | relative 8.15e-16 |
| `vertex[1].x` | `0.12370932023428094` | `0.12370932023428099` | relative 4.49e-16 |
| counts V/E/F/B | `50 144 96 1` | `50 144 96 1` | identical |
| target volume, `scale`, `scale_limit`, `gravity_constant` | | | identical |
| `view_matrix[1][4]`, `view_matrix[2][2]`, `check_increase` | | | identical |

The cause is `src/dump.c`: a coordinate is written `%17.15g`, 15 significant
digits, where a double needs 17. Structure, topology and settings round-trip
exactly; geometry and every number derived from it round-trip to about 1e-15
relative. Phase 20 must state that bound rather than claim an exact restore
(D-010, D-059).

### Failures found and repaired

1. **The Softimage export hung the session.** `src/softimag.c` reads the
   answered base name into `char name[100]`; the first acceptance path was
   longer, so `getstring()` marked the line as continued and the engine asked
   for more input at a prompt the plan did not recognise. The export now
   refuses a path longer than the engine's own buffer and names the limit, and
   the gate asserts both the refusal and its wording.
2. **A committed camera could not be restored.** `Viewport::commitCamera()`
   compared the wanted camera only against the last *published* matrix. Since
   assigning `view_matrix[][]` causes no redisplay, restoring a workspace whose
   camera equalled the published one was treated as "the engine already holds
   this" and nothing was sent - while the engine actually held the camera
   committed after it. It now compares against whichever of the committed and
   published matrices is newer.
3. **The camera was an invisible side channel.** Camera commits went straight to
   `Engine::submit`, so they appeared in neither History nor an exported script.
   They now go through `Shell::dispatch` like every other control.
4. **A workspace was not recognised as one.** `fileKind` searched the first 4 KB
   for the `kind` field, but `QJsonDocument` writes keys in alphabetical order,
   so `kind` can fall past that window; a history script then overwrote a
   workspace instead of refusing it. A JSON candidate is now parsed.
5. **The gate's own CLI replay proved nothing at first.** It passed the command
   file by a relative path from a different working directory
   (`ERROR 1355: Cannot open ...`), and its energy regex matched the echoed
   `printf` format string rather than the printed number. Both are fixed, and
   the run now records the CLI exit code and stderr.

### Not exercised, recorded not hidden

- **The plain CLI and non-ASCII paths.** The bridge engine writes and reads
  spaced, non-ASCII paths (its own section of the gate does exactly that), but
  the plain CLI opens files through the Windows ANSI codepage, which CLAUDE.md
  records as deliberately unchanged. The replayed part of the gate therefore
  uses ASCII paths, and a Unicode `-f` path is *not* claimed to work.
- **`logfile`, `keylogfile` and `chdir`** are registry entries with validation,
  previews and manual links, but the acceptance run does not start an engine log
  or move the engine's working directory.
- **The geomview pipe menu choices** (`8`, `9`, `A`, `B`, `C`) need a geomview
  reader and are not driven; `gv_binary` likewise. They stay phase 21.
- **Pixar (menu choice 1)** falls through to the same OOGL writer in
  `src/display.c`, so it is covered by `ooglfile` rather than offered twice.
- **`-x`, `-w`, `-q` and `-a`** are recorded in a workspace's launch profile and
  replayed on restart, but no control composes them yet; only `-p1 -i` is
  exercised, by the profile restart the gate performs.
- **One flaky assertion.** The phase-11 actions regression failed once on "the
  redefinition's own output arrived instead", a transcript-timing check
  unrelated to this phase's changes, and passed on two immediate reruns
  (70 checks, exit 0). Recorded rather than hidden.

## Phase 18 - Source editor and procedures

The native `--verify-source` real-window gate passes **27 checks, exit 0** on
an NVIDIA GeForce RTX 4080 SUPER, OpenGL `4.6.0 NVIDIA 591.86`, against the
real isolated engine. Evidence:
[18-native-source](validation/18-native-source/checks.txt), with the command
fixtures it writes retained under `18-native-source/source-work/`, and the
plain-CLI reproduction of the same fixtures in
[18-cli-source.txt](validation/18-cli-source.txt).

Commands, run from the repository root:

```powershell
$env:Path = "C:\Program Files\CMake\bin;C:\Users\Henry\TDM-GCC-64\bin;$env:Path"
cmake --build build-native --parallel 4
$env:Path = "C:\Program Files\CMake\bin;C:\Qt\6.8.3\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;$env:Path"
cmake --build build-gui --parallel 4
Copy-Item build-native/bin/evolver-engine.exe build-gui/gui/bin/evolver-engine.exe -Force
$env:EVOLVERPATH = "$PWD\fe;$PWD\doc"

# phase-18 acceptance gate (real window, real engine, real nested READ)
build-gui/gui/bin/evolver-gui.exe --engine <abs>/build-gui/gui/bin/evolver-engine.exe `
  --directory <repo> --model <repo>/fe/cube.fe `
  --verify-source planning/gui/validation/18-native-source

# regressions of every earlier acceptance run against this build
build-gui/gui/bin/evolver-gui.exe ... --verify-<name> planning/gui/validation/18-regress-<name>
build-gui/gui/bin/evolver-gui.exe --verify           planning/gui/validation/18-regress-shell

# plain-CLI reproduction of the same nested command files
cd planning/gui/validation/18-native-source/source-work
evolver.exe -p1 -f <repo>/planning/gui/fixtures/commands/source.cmd <repo>/fe/cube.fe

# engine, protocol and legacy checks
py -3 gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe
wsl -d Ubuntu -- python3 gui/protocol/test_real_engine.py build-wsl/bin/evolver-engine
ctest --test-dir build-protocol --output-on-failure
wsl -d Ubuntu -- ctest --test-dir build-wsl-protocol --output-on-failure
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
wsl -d Ubuntu -- cmake -DEVOLVER_EXECUTABLE=$PWD/build-wsl/bin/evolver -P scripts/smoke.cmake
build-native/bin/evolver.exe -p1 -x -f planning/gui/fixtures/commands/display.cmd fe/cube.fe
git diff --check
```

The workflow regression is launched **with no `--model`**, and the shell
regression takes `--verify <dir>` alone, because both assert what the session
does before an engine is attached.

### Results

| Check | Result |
| --- | --- |
| `--verify-source` (real window, real engine) | 27 checks, exit 0 |
| earlier GUI regressions | bridge 48, state 36, geometry 28, viewport 46, actions 70, selection 84, evolution 97, mesh 101, model 100, analysis 34, display 74, workflow 62, shell 24 - all exit 0 |
| native real-engine harness | 41 groups, exit 0 (one new phase-18 group) |
| WSL real-engine harness | 41 groups, exit 0 |
| native protocol CTest | 2/2 passed |
| WSL protocol CTest | 2/2 passed |
| native legacy smoke | `Smoke energy: 6 -> 4.90465376266204` |
| WSL legacy smoke | `Smoke energy: 6 -> 4.90465376266204` |
| CLI display fixture (phase-17 regression) | `TOLERANCE 20`, `THICKNESS 0.002`, exit 0 |
| plain-CLI source reproduction | `PHASE18 2.5`, `bad.cmd Line 2: syntax error`, `PHASE18-AFTER 2.5`, exit 0 |
| `git diff --check` | clean, pre-existing LF/CRLF advisories only |

### Measured behaviour

| Property | Measurement |
| --- | --- |
| **Nested READ resolves from the command file, not the GUI** | `main.cmd` reads `helper.cmd` by the bare relative name. Run file sets the working directory to the file's own directory, the engine's file stack does the rest, and `phase18_value` becomes 1 with no path rewriting by the GUI. |
| **The same source runs identically in the plain CLI** | Run file in the GUI and `evolver -p1 -f source.cmd` from the same directory both execute `main.cmd` -> `helper.cmd`, both call `phase18_set(2.5)`, and both print `PHASE18 2.5`. The CLI and the editor route are the same interpreter path. |
| **A diagnostic names the included file, not the outermost one** | `bad-main.cmd` reads `bad.cmd`, whose line 2 is `phase18_value := ;`. The structured diagnostic carries `source_file` ending `bad.cmd`, `line` **2** and `source_kind` `command_file`, and double-clicking it opens `bad.cmd` with line 2 selected. The CLI prints the same location: `bad.cmd Line 2: syntax error`, `called from file bad-main.cmd at line 2`. |
| A follow-up diagnostic is not the located one | The same failure also emits a second, parser-level message (`stdin:7`, `ERROR 2377`). The gate looks the located diagnostic up by its published path and line rather than taking the last message, because the last message is the follow-up. |
| **Unsaved editor text is never engine state** | With the buffer modified, the tab is prefixed `*` and the status line reads "unsaved editor text - engine state and the saved file are unchanged". Run file reads the **saved** file: the buffer is neither written nor discarded, and its text is unchanged after the run. |
| Procedure metadata is the engine's | Declaring `procedure phase18_set(real amount)` publishes one `symbols` row with `kind` `procedure`, `arg_count` `1`, and `arguments` `[{name: amount, type: real}]`. The form's field label and placeholder are those published strings; the preview is the exact call `phase18_set(2.5)`, sent through `Shell::dispatch`. |
| Completion is language words plus live symbols | Ctrl-Space offers the shipped keyword list and every published symbol name; nothing it lists is sent on its own. |
| Local help is a local file | F1 on `procedure` resolves to `doc/commands.htm` on disk and opens it in a `QTextBrowser`; no network path exists. |
| Recovery is the engine's own | In the GUI the failing read returns the session to a ready boundary; in the harness the next `print 1` succeeds, and in the CLI `phase18_value` is still **2.5** after the failed read, so the failure rolled nothing back and corrupted nothing. |

### Defects this gate found and repaired

1. **An acceptance check read the wrong diagnostic.** The first version asserted
   on the *last* diagnostic of the failing run, which is the parser follow-up
   (`stdin:7`), not the located one (`bad.cmd:2`). The navigation it was meant
   to prove had already succeeded. The check now selects the diagnostic by its
   published `source_file`/`line`, which is what the assertion was always about.
2. **The new harness group over-asserted on permanent symbols.** It required at
   least one `permanent` symbol row; the interpreter's permanent globals in this
   build are internal or unused and are deliberately not published, so the
   assertion was wrong, not the engine. It now asserts that the declared symbol
   is published and is *not* permanent.

### Not exercised, recorded not hidden

- **`load`, `permload` and `addload`.** Run file on a `.fe` tab uses the
  phase-11 model route; the other loading spellings of `session.read` are not
  sent from the editor, which is why that coverage row stays
  `implemented_partial`.
- **The engine `help` command.** Source help opens the local `doc/*.htm` page
  directly, so the interpreter's own `help` spelling is still unexercised by
  the GUI (`session.help` remains a phase-11 coverage row).
- **`exec` as a string form.** The procedure form dispatches a plain call; the
  `exec "<text>"` spelling is not sent.
- **Run selection changes the engine working directory.** A selection from a
  saved file is prefixed with one `chdir` to that file's directory so its
  relative reads resolve like the file's own. That `chdir` persists in the
  engine after the run, exactly as a typed `chdir` would; nothing restores it.
- **A `.fe` tab is edited but not re-loaded automatically.** Saving a datafile
  tab does not reload the model; the user runs it to load it.

## Phase 17 - Advanced display fidelity

The native `--verify-display` real-window gate passes **74 checks, exit 0** on
an NVIDIA GeForce RTX 4080 SUPER, OpenGL `4.6.0 NVIDIA 591.86`, against the
real isolated engine. Evidence:
[17-native-display](validation/17-native-display/checks.txt).

Commands, run from the repository root:

```powershell
$env:Path = "C:\Program Files\CMake\bin;C:\Users\Henry\TDM-GCC-64\bin;$env:Path"
cmake --build build-native --parallel 4                 # engine + evolver-engine
$env:Path = "C:\Program Files\CMake\bin;C:\Qt\Tools\mingw1310_64\bin;$env:Path"
cmake --build build-gui --parallel 4                    # Qt GUI
Copy-Item build-native/bin/evolver-engine.exe build-gui/gui/bin/evolver-engine.exe -Force
$env:EVOLVERPATH = "$PWD\fe;$PWD\doc"

# phase-17 acceptance gate (real window, real NVIDIA GL, real engine)
build-gui/gui/bin/evolver-gui.exe --engine <abs>/build-gui/gui/bin/evolver-engine.exe `
  --model fe/cube.fe --directory <repo> `
  --verify-display planning/gui/validation/17-native-display

# regressions of every earlier acceptance run against this build
build-gui/gui/bin/evolver-gui.exe ... --verify-<name> planning/gui/validation/17-regress-<name>
build-gui/gui/bin/evolver-gui.exe --verify           planning/gui/validation/17-regress-shell

# engine, protocol and legacy checks
py -3 gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe
wsl -d Ubuntu -- python3 gui/protocol/test_real_engine.py build-wsl/bin/evolver-engine
ctest --test-dir build-protocol --output-on-failure
wsl -d Ubuntu -- ctest --test-dir build-wsl-protocol --output-on-failure
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
wsl -d Ubuntu -- cmake --build build-wsl --parallel 2   # then the same smoke check
build-native/bin/evolver.exe -p1 -x `
  -f planning/gui/fixtures/commands/display.cmd fe/cube.fe
git diff --check
```

The workflow regression is launched **with no `--model`**, because it asserts
that the session starts at the engine's own file-name prompt.

### Results

| Check | Result |
| --- | --- |
| `--verify-display` (real window, real GPU, real engine) | 74 checks, exit 0 |
| earlier GUI regressions | bridge 48, state 36, geometry 28, viewport 46, actions 70, selection 84, evolution 97, mesh 101, model 100, analysis 34, workflow 62, shell 24 - all exit 0 |
| native real-engine harness | 40 groups, exit 0 |
| WSL real-engine harness | 40 groups, exit 0 |
| native protocol CTest | 2/2 passed |
| WSL protocol CTest | 2/2 passed |
| native legacy smoke | `Smoke energy: 6 -> 4.90465376266204` |
| WSL legacy smoke | `Smoke energy: 6 -> 4.90465376266204` |
| `git diff --check` | clean |

Both smoke energies repeat the recorded phase-01/02 baseline
`4.90465376266204` exactly, so the tolerance for this phase's engine change is
zero difference at printed precision. The phase-17 engine change publishes
state and adds one field to the geometry encoding; it computes no geometry and
no energy, which is what that identity demonstrates.

### What the display gate measured

- **Display state is inert.** A `query_state` repeats the `display` block
  byte-for-byte and leaves `state_revision` unmoved. Publishing calls no
  `graphgen()`, `resize()` or `update_display()`.
- **Clipping happens exactly once.** With `clip_coeff[1][1] := 1`,
  `clip_coeff[1][4] := 0.5` and `clip_view on` on `fe/cube.fe`, the published
  facet count moves 24 -> 28, `transforms_applied` names `clip_view`, and the
  greatest excursion of any published point past the plane is **0**. Consuming
  the same bytes a second time leaves the count at 28, so the client clips
  nothing of its own.
- **Slicing.** `slice_coeff[1] := 1`, `slice_coeff[4] := 0.5`, `slice_view on`:
  `transforms_applied` names `slice_view` and the state block agrees.
- **Labels.** `labelflag on` publishes `labels: id`; the renderer then draws
  **168** labels on `fe/cube.fe` (24 facets), each the interpreter's own
  1-based index, including the facet-count index 24. `labelflag off` leaves
  zero labels.
- **Oriented front and back colours.** On `fe/phelanc.fe`, 276 of 276 visible
  facets carry a back colour distinct from the front, and the renderer paints
  **552 = 276 + 276** triangles: one per side, each in its own colour, the back
  reversed and offset by `thickness`, exactly as `glutgraph.c` Oglz_facet does.
- **Periodic and symmetry copies, expanded once.** `transform_depth := 2;
  transforms on` takes `fe/phelanc.fe` from 276 to 2760 facets for 16
  transforms - an exact multiple of the untransformed count and no more than
  `transform_count` times it - with 10 distinct `view_transforms[]` indices.
  On `fe/twointor.fe`, `transforms_applied` names `torus_wrap`, and switching
  to `clipped_cells` moves 72 -> 136 facets with state and manifest agreeing on
  `clipped`; every wrapped primitive still names its source facet.
- **Source selection survives the copies.** Over a 400-primitive sample of
  picks on the expanded `fe/phelanc.fe`, every pick answered with an element
  the engine published on some primitive, together with that primitive's own
  copy index; one source facet was reached through **6** distinct copy indices,
  and selecting a copy selected the source element while recording the copy.
- **Curved display.** `fe/quad.fe` switched to `quadratic` tessellates 4 -> 16
  facets, every one still naming its source facet; `string_curve_tolerance :=
  20` is published back exactly.
- **Availability is honest.** The periodic-mode control is enabled on
  `fe/twointor.fe` and disabled on `fe/cube.fe` with `torus` named; the panel
  lists the display behavior this renderer does not reproduce.
- **`show_trans` is the engine's own command.** The edge-visibility control
  sends exactly `show_trans "e"`, the engine flips `edgeshow_flag`, the
  published flag and the renderer follow, and a second send restores it.

### Engine-side reconciliation with the native CLI

`planning/gui/fixtures/commands/display.cmd`, run as
`build-native/bin/evolver.exe -p1 -x -f planning/gui/fixtures/commands/display.cmd fe/cube.fe`
([17-cli-display.txt](validation/17-cli-display.txt)):

```
CLIP 1 0.5 VIEW 1
SLICE 1 0.5 VIEW 1
LABELFLAG 1
FACET_COLORS 0
BACKCULL 1
TRANSFORMS 1 COUNT 1
TOLERANCE 20
THICKNESS 0.002
```

Each value is the same one the GUI run reads back from the published `display`
block after sending the same command through the registry, so panel and CLI
agree on every setting that has an interpreter-readable spelling.
`torus_display_mode` and `edgeshow` have no readable expression form in the
command language, so they are reconciled through the published state and the
geometry manifest instead, which the gate checks directly.

### Unsupported or not reproduced, recorded not hidden

Engine display state this renderer reads but deliberately does not reproduce,
listed in the Display panel itself:

- `labelflag original` - the `original` attribute is not carried on a display
  primitive; element-id labels are.
- `colormap` - the engine's colormap file is a backend resource, not published
  state.
- `rgb_colors` alpha - the published colour is an index or an RGBA packing;
  this renderer paints opaque. `set facet opacity` reaches the engine and is
  published, but the picture stays opaque.
- `visibility_test` - a PostScript depth-sort option, not a screen one.
- `gridflag`, `crossingflag`, `ps_colorflag`, `ps_labelflag` - PostScript
  writer options; export is phase 19.
- `thicken` - the back face is offset by `thickness`; solid thickening of the
  whole surface is not drawn.
- `facetshow_flag` - a glutgraph per-thread backend flag. The engine has no
  such state, so there is nothing to publish and nothing to control.

Two further graphics entries stay out of this phase by their coverage rows:
`display.text` (annotations) and `display.backend` (geomview and export
options), both already recorded as inventory rather than planned work.

### Earlier acceptance assertions this phase changed

Three earlier assertions were updated because the behavior they described
changed for a recorded reason, not because they failed:

1. `verify_bridge.cpp` checked the snapshot magic `EVGEOMS1`; the encoding
   revision (D-056) makes it `EVGEOMS2`. The assertion is otherwise identical.
2. `test_real_engine.py` computed the expected snapshot size with a 216-byte
   facet record; it is now 240. The byte accounting it proves is unchanged.
3. `verify_selection.cpp` asserted that a pick at a tessellated primitive's
   centroid answers with that primitive's *facet*. Since a facet-corner segment
   is now the wireframe of a real edge element, a pick on a dense tessellation
   can answer with an edge or a vertex instead. The check now asserts the rule
   that actually matters and that D-056 does not change: the answer is an
   element the engine published on some primitive, it is not synthetic, and it
   resolves to an engine element with an ordinal the engine has. The observed
   pick in this run was edge `939524106`, published and not synthetic.

## Phase 16 - Quantities and advanced analysis

The native `--verify-analysis` real-window gate passes **34 checks, exit 0** on
an NVIDIA GeForce RTX 4080 SUPER, OpenGL `4.6.0 NVIDIA 591.86`. Quantity and
method-instance moduli change 1 -> 2 through registry forms, typed commands and
native CLI. The single-thread `g 5; r; g 5; hessian` workflow ends at exactly
**`4.9073652018126275`** through panel, typed bridge and native CLI. Histogram
bins reach the transcript and `check_count` is 0.

METIS is unavailable on native and WSL; its control is disabled with
`metis_partitioning` named while YSMP/minimal-degree Hessian remains enabled.
Native GUI regressions pass (bridge 48, state 36, geometry 28, viewport 46,
workflow 62, actions 70, selection 84, evolution 97, mesh 101, model 100,
shell 24). Native/WSL engine harnesses pass 38 groups each, protocol CTest 2/2
each, and smoke retains `6 -> 4.90465376266204`.

## Host and toolchains

| Item | Observation |
| --- | --- |
| Repository baseline | `fefab06e250a6cf7f359af7e47152dabb0f53368` |
| Windows | Windows 10 Home build 26200, 64-bit |
| Native tools | CMake 4.3.1; TDM-GCC 10.3.0, target `x86_64-w64-mingw32`; MinGW Makefiles |
| WSL tools | Ubuntu 24.04 WSL2; CMake 3.28.3; GCC 13.3.0, target `x86_64-linux-gnu` |
| Native engine layout | default `REAL=double` (8 bytes), default 32-bit packed element IDs, Win32 worker threads, headless null screen backend |
| Optional libraries | METIS not found on either build |

WSL packages were installed with:

```sh
apt-get update
DEBIAN_FRONTEND=noninteractive apt-get install -y \
  build-essential cmake freeglut3-dev libgl1-mesa-dev libglu1-mesa-dev
```

## Phase-01 baseline completion

The first source-unchanged GCC 13 build compiled but failed to link because
`extern.h` emitted a common `string_curve_tolerance` definition in every object
and `libm` was absent. The preserved baseline used the same source with explicit
compatibility flags:

```sh
cmake -S . -B build-wsl-baseline \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DCMAKE_C_FLAGS=-fcommon \
  -DCMAKE_C_STANDARD_LIBRARIES=-lm
cmake --build build-wsl-baseline --clean-first --parallel 2
export EVOLVERPATH="$PWD/fe:$PWD/doc"
cmake -P scripts/smoke.cmake
```

The smoke check passed. The preserved binary is
`baseline/bin/fefab06-wsl-x86_64/evolver`, SHA-256
`e1b1e1cb4c6fbe9c67b884689e164414b9630366c5bbafa8ec4f8ef6070814d4`.
Each fixture was run twice with `-p1 -x -f`; raw captures are in
`baseline/transcripts/fefab06/`.

| Fixture | Load energy | `g 10` | refine + `g 10` | Both exits |
| --- | ---: | ---: | ---: | --- |
| cube | 6 | 5.1124931277273973 | 4.9046537626615123 | 0 |
| mound | 5 | 4.0379363098257377 | 3.8915064799379633 | 0 |
| knotty | 517.61987638437756 | 563.42743895010585 | 3726.0066512529834 | 0 |
| twointor | 3.3480762113533178 | 3.3480762113533178 | 3.3442984393093997 | 0 |
| quad | 4.4721359549995796 | 4.4721359549995796 | 4.3526132947286058 | 0 |
| simplex3 | 0.99999999999999989 | not observed | not observed | 139 |
| 100grain | 19.783469931165158 | not requested | not requested | 0 |

The six successful fixtures repeated exactly at printed precision, so their
deterministic same-binary baseline tolerance is zero. `simplex3` reproducibly
loaded and reported counts 5/0/5/1/0, then segfaulted during its fixture commands;
both stderr streams were empty. This is retained as explicit pre-change evidence.

## Phase-02 pre-change native diagnostics

Before source changes:

```powershell
cmake -S . -B build-native-pre -G "MinGW Makefiles" `
  "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" "-DCMAKE_BUILD_TYPE=Release"
cmake --build build-native-pre --parallel 2
```

CMake found GCC 10.3, OpenGL and Win32 threads but not GLUT or METIS. Generation
reported `GLUT_INCLUDE_DIR-NOTFOUND`; compilation reported
`src/include.h:456:10: fatal error: alloc.h: No such file or directory`.
After conditional graphics/header changes, the next compiler diagnostic showed
the custom `alloca.c` colliding with MinGW's `alloca` macro. Later diagnostics
identified old Borland `heapcheck`, MSVC-only cycle profiling, and pointer casts
through Win64's 32-bit `unsigned long`. Each was isolated narrowly.

The GLUT boundary audit used `nm -g --defined-only` on `glutgraph.c.o`, then
intersected those definitions with undefined symbols in every other object.
Only `display` and `graph_new_surface` were externally consumed; `nulgraph.c`
provides both.

## Phase-02 final native gate

```powershell
cmake -S . -B build-native -G "MinGW Makefiles" `
  "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" `
  "-DCMAKE_BUILD_TYPE=Release" "-DEVOLVER_HEADLESS=ON" `
  "-DEVOLVER_OUTPUT_DIRECTORY=C:/Users/Henry/Documents/evolver/build-native/bin"
cmake --build build-native --parallel 2
$env:EVOLVERPATH = "$PWD\fe;$PWD\doc"
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" `
  -P scripts/smoke.cmake
build-native/bin/evolver.exe -p1 -x `
  -f planning/gui/fixtures/commands/native_cube_dump.cmd fe/cube.fe
build-native/bin/evolver.exe -p1 -x `
  -f planning/gui/fixtures/commands/native_cube_reload.cmd `
  planning/gui/validation/native-cube.dmp
```

Build, smoke, dump run and reload run passed; both gate sessions exited 0 with
empty stderr. Final executable SHA-256:
`80862c794f81b388da6a6f0dc9a78e2c6e28c101d82e6225ef1350d7aec09254`.

| Stage | Baseline | Native | Difference |
| --- | ---: | ---: | ---: |
| load energy | 6 | 6 | 0 |
| `g 10` energy | 5.1124931277273973 | 5.1124931277273973 | 0 |
| refine + `g 10` energy | 4.9046537626615123 | 4.9046537626615123 | 0 |
| dump reload energy | n/a | 4.9046537626615176 | `5.3e-15` from pre-dump |

Acceptance tolerance was `max(1e-12 absolute, 1e-12 relative)` independently for
energy and body values. Counts matched at load (14 vertices, 36 edges, 24 facets,
1 body, 72 facetedges) and after refine (50/144/96/1/288). All consistency checks
completed. Final target volume was 1, actual volume `1.00000000429515` (residual
`4.29515e-9`), and pressure `3.27089373812904` on both platforms and after reload.

A native `-p2` fixture created two Win32 workers and exited 0. Its refined energy
was `4.9046537626644362`, an absolute difference of `2.9e-12` from `-p1`, below
the stated informational threaded tolerance of `1e-11`.

`objdump -p build-native/bin/evolver.exe` listed only `KERNEL32.dll`,
`msvcrt.dll`, and `USER32.dll`. There is no GLUT/OpenGL/pthread import and no
graphics window was needed. Real legacy GLUT graphics were not invoked in this
headless native gate; the supported WSL GLUT build remains covered by CLI smoke,
not by a real interactive graphics validation.

## Supported CLI preservation

The post-change Unix build used a separate cache and output location, with no
baseline compatibility flags:

```sh
cmake -S . -B build-wsl \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DEVOLVER_OUTPUT_DIRECTORY="$PWD/build-wsl/bin"
cmake --build build-wsl --parallel 2
export EVOLVERPATH="$PWD/fe:$PWD/doc"
cmake -DEVOLVER_EXECUTABLE="$PWD/build-wsl/bin/evolver" -P scripts/smoke.cmake
build-wsl/bin/evolver -p1 -x \
  -f planning/gui/fixtures/commands/cube.cmd fe/cube.fe
```

Build, smoke and sample passed. Current Unix executable SHA-256:
`b4db481dff81455e2dfabfd6cc19bc45d34746b053752925a6eb858b1bd9a349`.
The cube sample remains exact against the preserved baseline.

## Final checks and artifacts

`git diff --check` passed. Targeted trailing-whitespace, path and fixture checks
passed for the new planning/evidence files. Build warnings inherited from the
legacy code remain (primarily format strings and generated parser warnings); the
Win64 pointer-truncation warnings introduced by LLP64 were resolved.

Added evidence includes the preserved baseline executable, fourteen raw baseline
stdout/stderr pairs, native dump/reload/p2/current-WSL transcripts, the native dump
file, two native command fixtures, and the updated phase/session records. Qt,
protocol transport, GUI GPU context, DPI and focus checks remain not applicable
until their owning phases.

Changed tracked implementation files are `.gitignore`, `CMakeLists.txt`,
`src/CMakeLists.txt`, `src/include.h`, `src/extern.h`, `src/tmain.c`,
`src/variable.c`, `src/eval_all.c`, `src/eval_sec.c`, `src/evaltree.c`, and
`src/storage.c`. Updated or added planning files are `STATUS.md`, `DECISIONS.md`,
`validation.md`, sessions `01.md`, `01a.md`, and `02.md`, `fixtures/README.md`,
the two native cube commands, the baseline manifest/binary/transcripts, and the
files under `planning/gui/validation/`.

## Phase-03 desktop feasibility (gate PASS)

Qt **6.8.3 win64_mingw qtbase**, Qt MinGW-w64 **GCC 13.1.0**, CMake 4.3.1,
C++17, separate `build-gui` cache/output. Exact install/configure/build/run and
development deployment commands are in [gui/README.md](../../gui/README.md).
Installation log: `validation/03-aqtinstall.log`. GUI configure/build exit 0;
no legacy C source was edited in this phase. Default CLI-on/GUI-off configuration
does not call find_package(Qt6); GUI-only native configuration disables CLI.

Final GUI SHA-256:
`412396b16bef7c65c22eb58841517a9e391d2256a5e00fe59067a1cc01bf5325`.
Qt's [Windows matrix](https://doc.qt.io/qt-6.8/windows.html) supports the selected
compiler pairing. This does not change phase-02's TDM-GCC engine ABI.

Final native launches used deployed DLLs with PATH containing only Windows
directories, demonstrating that launch does not depend on the Qt/compiler PATH:

```powershell
$env:PATH = 'C:/Windows/system32;C:/Windows'
foreach ($case in @(@('03-native','1'), @('03-100percent','0.6666666667'), @('03-scaled','1.5'))) {
  $env:QT_SCALE_FACTOR = $case[1]
  $p = Start-Process build-gui/gui/bin/evolver-gui.exe `
    -ArgumentList "--verify planning/gui/validation/$($case[0])" -PassThru
  $p.WaitForExit()
  Write-Output "$($case[0]): exit $($p.ExitCode)"
  if ($p.ExitCode -ne 0) { exit $p.ExitCode }
}
```

Each launch exited **0**. Each `checks.txt` reports `RESULT PASS`, Windows
platform, exposed real window, whole frame within desktop work area, valid
OpenGL context, `Intel(R) Graphics` renderer and GL
`4.6.0 - Build 32.0.101.8724`, GPU drawing without error and mouse rotation.
All mouse/key event checks pass: title float/drag/redock, viewport focus, Ctrl+L,
Enter local echo, typing-focus preservation during output and Tab. Actual
QMainWindow docking API relocation/reset and dock visibility/size checks pass.
These are real Qt docks/windows and hardware drawing, not mock/headless tests.

| Capture directory | Measured DPR | Logical client | Screen work area |
| --- | ---: | --- | --- |
| `validation/03-native/` | 1.5 | 1280x800 | 1707x1019 |
| `validation/03-100percent/` | 1 | 1280x800 | 2560x1528 |
| `validation/03-scaled/` | 2.25 | 1098x619 | 1138x679 |

Each set contains `checks.txt`, actual native `window.png`, QWidget `layout.png`,
`floating.png` (parent with inspector detached) and GPU framebuffer `gpu.png`.
Inspected native-window screenshots at all three scales and GPU/floating-layout
captures. The fixture labels, dock layout and input/status are readable.
QWidget grab can omit the OpenGL painter overlay; prefer native `window.png`
for review. Physical monitor-to-monitor DPI transitions and human layout
approval were not checked. The layout remains D-007's working assumption.
225% and 100% are controlled scale tests on this real 150% Windows desktop.

Failures resolved: wrong aqt tool group, configure before compiler extraction,
PowerShell splitting unquoted policy version, floating native title event
mismatch (retained `validation/03-native-title-test-failed.txt`), GPU depth state
after Qt painting, 225% work-area clipping found by screenshot review, and dark
title icon contrast. A stray initial reporting command also failed; final
explicit exit-code launches contain no such command. See session `03.md`.
Qt configuration lacked optional Vulkan headers; deployment warned about missing
translation catalog/DX shader compiler and runtime DLL PATH search fallback.
Hardware desktop OpenGL launches pass despite those optional warnings; no final
installer/translation gate is claimed.

### CLI-without-Qt revalidation

Native configure/build/smoke exited 0 with the existing engine compiler:

```powershell
cmake -S . -B build-native -G 'MinGW Makefiles' `
  '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DCMAKE_BUILD_TYPE=Release' `
  '-DEVOLVER_HEADLESS=ON' '-DEVOLVER_BUILD_GUI=OFF' `
  '-DEVOLVER_OUTPUT_DIRECTORY=C:/Users/Henry/Documents/evolver/build-native/bin'
cmake --build build-native --parallel 2
$env:EVOLVERPATH = "$PWD/fe;$PWD/doc"
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
& build-native/bin/evolver.exe -p1 -x `
  -f planning/gui/fixtures/commands/cube.cmd fe/cube.fe `
  > planning/gui/validation/03-native-cube.stdout.txt `
  2> planning/gui/validation/03-native-cube.stderr.txt
```

Supported WSL commands also exited 0 (run inside Ubuntu from the checkout):

```sh
cmake -S . -B build-wsl -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DEVOLVER_BUILD_GUI=OFF \
  -DEVOLVER_OUTPUT_DIRECTORY="$PWD/build-wsl/bin"
cmake --build build-wsl --parallel 2
export EVOLVERPATH="$PWD/fe:$PWD/doc"
cmake -DEVOLVER_EXECUTABLE="$PWD/build-wsl/bin/evolver" -P scripts/smoke.cmake
build-wsl/bin/evolver -p1 -x -f planning/gui/fixtures/commands/cube.cmd fe/cube.fe \
  > planning/gui/validation/03-wsl-cube.stdout.txt \
  2> planning/gui/validation/03-wsl-cube.stderr.txt
```

Both samples exit 0 with empty stderr. Native PowerShell captures were converted
from UTF-16 to UTF-8 without changing the transcript text. Energies remain
6 -> 5.1124931277273973 -> 4.9046537626615123, counts 50/144/96/1/288,
volume 1.00000000429515, residual 4.29515e-9 and pressure 3.27089373812904;
consistency checks completed. Baseline numerical differences are zero at printed
precision, below retained max(1e-12 absolute, 1e-12 relative) tolerances.
Both smoke checks report 6 -> 4.90465376266204 and pass. Native executable hash
is unchanged from phase 02. No numerical changes or new tolerances introduced.

Final `git diff --check` and new implementation/planning text whitespace,
local link/path, coverage evidence and native check-result checks pass.
The retained artifact checker ran as
`python planning/gui/validation/03-check-evidence.py` and exited 0. Its initial
ad hoc version incorrectly checked inherited root whitespace and parsed C++
lambda syntax as Markdown links; the final checker restricts links to Markdown
and leaves inherited root formatting to `git diff --check`. This checker only
audits existing evidence and is not a substitute for native graphics runs.
Changed files for this phase are root CMake, the new `gui/` shell CMake/C++/
README/coverage files, STATUS/DECISIONS/validation/session 03 and the named
phase-03 validation artifacts. Prior C/build/planning/Claude work is preserved.
Exact next task: **phase 04 — Protocol and state machine**; no required
phase-03 continuation remains.

## Phase-04 protocol v1 (gate PASS)

Protocol v1 is frozen in [protocol.md](protocol.md); control shape is
[schema.json](../../gui/protocol/schema.json). Added a standalone C99 transport
library using unchanged cJSON 1.7.19 (MIT), native C mock engine/direct codec check,
Python standard-library client/mock-output fixtures and
[23-row coverage](../../gui/protocol/coverage.csv). The Qt shell and legacy C
engine implementation are unchanged. Mock inputs are opaque; no interpreter or
production process bridge is implemented.

### Standalone transport commands

Native PowerShell at repository root, using the existing TDM-GCC 10.3.0 PATH:

```powershell
cmake -S gui/protocol -B build-protocol -G 'MinGW Makefiles' '-DCMAKE_BUILD_TYPE=Release'
cmake --build build-protocol --parallel 2
ctest --test-dir build-protocol --output-on-failure
python gui/protocol/test_protocol.py build-protocol/bin/protocol-mock-engine.exe
```

WSL Ubuntu from this checkout (GCC 13.3.0, Python 3.12.3):

```sh
cmake -S gui/protocol -B build-wsl-protocol -DCMAKE_BUILD_TYPE=Release
cmake --build build-wsl-protocol --parallel 2
ctest --test-dir build-wsl-protocol --output-on-failure
python3 gui/protocol/test_protocol.py build-wsl-protocol/bin/protocol-mock-engine
```

All configure/build/run exits were 0. Native Python was 3.14.3. Final CTest runs
pass **2/2** (`protocol-c-codec`, `protocol-v1-adversarial`), native **8.93 s**,
WSL **9.49 s**. Direct runs pass **22 test groups**, native **8.653 s**,
WSL **8.982 s**, no hang. Raw evidence:
[04-ctest-native.txt](validation/04-ctest-native.txt),
[04-ctest-wsl.txt](validation/04-ctest-wsl.txt),
[04-protocol-native.txt](validation/04-protocol-native.txt),
[04-protocol-wsl.txt](validation/04-protocol-wsl.txt).

To retain native logs without PowerShell stderr formatting/UTF-16, the final
run used this exact Python driver, passed on stdin with a PowerShell literal
here-string (`@' ... '@ | python -`):

```python
from pathlib import Path
import subprocess
import sys
runs=[(['ctest','--test-dir','build-protocol','--output-on-failure'],
       'planning/gui/validation/04-ctest-native.txt'),
      ([sys.executable,'gui/protocol/test_protocol.py','build-protocol/bin/protocol-mock-engine.exe'],
       'planning/gui/validation/04-protocol-native.txt')]
for command,path in runs:
    p=subprocess.run(command,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=60)
    Path(path).write_bytes(p.stdout)
    print(path, 'exit',p.returncode)
    if p.returncode: sys.exit(p.returncode)
```

The WSL final runs redirected `> planning/gui/validation/04-ctest-wsl.txt 2>&1`
and `> planning/gui/validation/04-protocol-wsl.txt 2>&1` respectively.

Adversarial coverage includes real loopback fragmented/coalesced C decode/encode,
Unicode/supplementary escaped round trips, exact 65,536-byte control, exact 1 MiB
input / 64 chunks, oversize/invalid/duplicate/trailing JSON, UTF-8 and surrogate
failures, versions/session/sequence/request/prompt IDs, busy rejection, cancellation
while running/waiting, representative native EOF offsets and every client frame
truncation, fresh session recovery, 2-second fixture idle and absolute 5-second
slow-drip deadline, and concurrent stdout/stderr output above each pipe buffer.
Client mock-engine-output tests cover every geometry stream split plus 20 seeded
fragmentation patterns, control interleaving, no partial publication, duplicate /
out-of-order / stale-generation / wrong revision chunks, 10-second transaction
deadline and the full 16 MiB / 256-chunk limit. Both codecs enforce 16 containers
and 2,048 syntax tokens. Direct C checks also test binary framing all splits,
exact maximum chunk, terminal failure and uint64 encoding.

### Native and supported legacy executable checks

The phase-04 real native CLI revalidation used:

```powershell
cmake -S . -B build-native -G 'MinGW Makefiles' `
  '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DCMAKE_BUILD_TYPE=Release' `
  '-DEVOLVER_HEADLESS=ON' '-DEVOLVER_BUILD_GUI=OFF' `
  '-DEVOLVER_OUTPUT_DIRECTORY=C:/Users/Henry/Documents/evolver/build-native/bin'
cmake --build build-native --parallel 2
$env:EVOLVERPATH = "$PWD\fe;$PWD\doc"
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
& build-native/bin/evolver.exe -p1 -x `
  -f planning/gui/fixtures/commands/cube.cmd fe/cube.fe `
  > planning/gui/validation/04-native-cube.stdout.txt `
  2> planning/gui/validation/04-native-cube.stderr.txt
```

Supported Unix/WSL GLUT CLI checks used the separate existing cache:

```sh
cmake -S . -B build-wsl -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DEVOLVER_BUILD_GUI=OFF \
  -DEVOLVER_OUTPUT_DIRECTORY="$PWD/build-wsl/bin"
cmake --build build-wsl --parallel 2
export EVOLVERPATH="$PWD/fe:$PWD/doc"
cmake -DEVOLVER_EXECUTABLE="$PWD/build-wsl/bin/evolver" -P scripts/smoke.cmake
build-wsl/bin/evolver -p1 -x -f planning/gui/fixtures/commands/cube.cmd fe/cube.fe \
  > planning/gui/validation/04-wsl-cube.stdout.txt \
  2> planning/gui/validation/04-wsl-cube.stderr.txt
```

Every configure/build/smoke/sample exited **0**, both sample stderr files are
empty. Native captures were converted from UTF-16 to UTF-8 preserving text.
Both smokes pass **6 ? 4.90465376266204**. Both samples match the preserved
baseline at printed precision:

| Metric | Native and WSL value | Baseline difference |
| --- | --- | --- |
| load energy | 6 | 0 |
| g 10 energy | 5.1124931277273973 | 0 |
| refine + g 10 energy | 4.9046537626615123 | 0 |
| refined counts V/E/F/B/FE | 50/144/96/1/288 | 0 |
| volume / residual from target 1 | 1.00000000429515 / 4.29515e-9 | 0 |
| pressure | 3.27089373812904 | 0 |

All three consistency checks in each fixture complete. Retained numerical
tolerance is max(1e-12 absolute, 1e-12 relative) independently for energy/body
values. No numerical changes or new tolerances. Native CLI SHA-256 remains
`80862c794f81b388da6a6f0dc9a78e2c6e28c101d82e6225ef1350d7aec09254`;
WSL CLI remains `b4db481dff81455e2dfabfd6cc19bc45d34746b053752925a6eb858b1bd9a349`.

### Actual native GUI / GPU revalidation

Using the deployed phase-03 shell, ran:

```powershell
cmake --build build-gui --parallel 2
$env:PATH = 'C:/Windows/system32;C:/Windows'
$p = Start-Process build-gui/gui/bin/evolver-gui.exe `
  -ArgumentList '--verify planning/gui/validation/04-native-shell' -PassThru
$p.WaitForExit()
$p.ExitCode
```

Build/launch exit **0**. Fresh
[checks.txt](validation/04-native-shell/checks.txt) reports RESULT PASS, actual
Windows native exposed window, fit within desktop work area, valid Intel(R)
Graphics OpenGL 4.6.0 / driver 32.0.101.8724 hardware context and drawing,
mouse rotation/focus, Ctrl+L, Enter fixture echo, output-focus preservation,
Tab, title float/drag/redock, dock reset and captures. Logical client 1280x800,
DPR 1.5; screen work area 1707x1019. Retained
[window.png](validation/04-native-shell/window.png),
[layout.png](validation/04-native-shell/layout.png),
[floating.png](validation/04-native-shell/floating.png),
[gpu.png](validation/04-native-shell/gpu.png). Inspected the fresh native window
capture; fixture labels/input/docks remain readable. Qt executable SHA-256 remains
`412396b16bef7c65c22eb58841517a9e391d2256a5e00fe59067a1cc01bf5325`.

### Failures, checks and boundaries

The first native test run had 13 successful groups and one client helper error
(duplicate session keyword). Fixed it and reran. The next boundary pass exposed
GetTickCount64's missing declaration with the old Windows default target; setting
harness-only `_WIN32_WINNT=0x0600` resolved the warning. Final native/WSL protocol
builds have no new compiler warnings. Patch retries for duplicate target/stale
context made no partial changes. Initial legacy WSL reconfigure/build reported
checkout timestamp clock-skew warnings (also briefly seen in the protocol build);
later incremental legacy/protocol builds completed with none.
Inherited CMake deprecation, METIS package-name and Unix OpenGL policy warnings
remain. No build-system modernization or Claude/source edits were performed.

`python planning/gui/validation/03-check-evidence.py` and
`python planning/gui/validation/04-check-evidence.py` exit 0: retained prerequisite
artifacts, fresh numerical/GUI evidence, coverage paths, strict schema/C field
agreement, vendor hashes, local Markdown links and implementation whitespace.
`git diff --check` passes; Git's inherited LF?CRLF notices are not whitespace
failures. The new evidence checker is an artifact audit, not an engine/GPU run.

Real cooperative Stop, longjmp/prompt cleanup, Unicode engine file APIs, production
Qt routing and real graphgen geometry were **not** validated by the mock. They
are explicitly deferred to their owning phases. Native hardware Qt drawing was
actually rerun; legacy interactive GLUT drawing and physical monitor-to-monitor
DPI transitions were not run, and no such pass is claimed. `opaque-v1` geometry
is fixture-only, not an accepted renderer layout. Phase-04 transport gate is
complete without substituting mock results for those future real-engine gates.
Changed files are listed in [session 04](sessions/04.md).
Exact next task: **phase 05 ? Real command bridge**; no required continuation.

Final compatibility review also tested client rejection of a mismatched selected
version, wrong-direction requests and a premature cancel acknowledgment. Startup
NO_MODEL prompt IDs are explicitly distinguished from client requests. Final
raw logs above include these cases. An additional native schema metaschema audit
(using already installed jsonschema 4.26.0; not a harness dependency) exited 0:

```powershell
python -c "import json; from jsonschema import Draft202012Validator; from pathlib import Path; Draft202012Validator.check_schema(json.loads(Path('gui/protocol/schema.json').read_text())); print('PASS JSON Schema draft 2020-12 metaschema')"
```

## Phase-05 real command bridge (gate PASS)

Native GUI acceptance is actual Qt Widgets/keyboard input against the real C
process, with Intel hardware OpenGL fixture drawing; it is not the protocol mock.
Three final runs exit 0: [supplied model checks](validation/05-native-console/checks.txt),
[startup prompt checks](validation/05-native-startup/checks.txt), and
[Unicode directory checks](validation/05-native-unicode/checks.txt).
Each directory retains stdout.txt, stderr.txt, events.jsonl and window.png.
The final captures were inspected. Updated labels distinguish the connected real
console from the fixture tree/inspector/viewport. Each final window-close gate
checks engine acknowledgment, normal child exit and the window closing afterward.

### Native build and checks

PowerShell from the repository, using existing TDM-GCC 10.3 C cache:

```powershell
cmake -S . -B build-native -G 'MinGW Makefiles' `
  '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DEVOLVER_HEADLESS=ON' `
  '-DEVOLVER_BUILD_ENGINE=ON' '-DEVOLVER_BUILD_GUI=OFF'
cmake --build build-native --parallel 2
$env:EVOLVERPATH = "$PWD\fe;$PWD\doc"
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
python gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe
& build-native/bin/evolver.exe -p1 -x -f planning/gui/fixtures/commands/cube.cmd fe/cube.fe
ctest --test-dir build-protocol --output-on-failure
python planning/gui/validation/03-check-evidence.py
python planning/gui/validation/04-check-evidence.py
```

Configure/build, smoke, real harness, sample, CTest 2/2 and prerequisite audits
exit 0. Retained final logs include
[build](validation/05-native-final-build.txt),
[full recovery rebuild](validation/05-native-recovery-build.txt),
[real harness](validation/05-real-native.txt),
[smoke](validation/05-smoke-native.txt),
[cube](validation/05-native-cube.stdout.txt),
[CTest](validation/05-protocol-native.txt), and 05-prerequisite-03/04.txt.
The sample stderr file is empty. The real harness tests 20 KiB across protocol
chunks/lexer MOREIN, multiline execution, actual Unicode paths, READ, `>>>`
redirection, error followed by usable command, load, NO_MODEL startup, q/q and
control disconnect (owner exits 3). No fake interpreter values are involved.

The native CLI also reproduced LOAD's 0xC0000005 crash before the repair:
[before](validation/05-native-cli-load-before.txt),
[after](validation/05-native-cli-load-after.txt),
[result](validation/05-native-cli-load-result.txt).
Actual reproduction/after command in the Python log driver:

```python
subprocess.run(['build-native/bin/evolver.exe','-p1','fe/cube.fe'],
               input=b'load "fe/cube.fe"\ng 10\nq\nq\n',
               stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=30)
```

Before: exit 3221225477. gdb placed the failure in Windows RtlVirtualUnwind during
eval's longjmp to main. After the scoped MinGW Win64 C main null-context setjmp
repair: exit 0; native real engine LOAD and all GUI load gates also pass. No jump
crosses C++ frames. The installed kit's setjmp.h supplies the same null-context
register restore for its non-SEH variant. CLI encoding behavior is unchanged.

### Supported WSL executable checks

Ubuntu bash at this checkout:

```sh
cmake -S . -B build-wsl -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DEVOLVER_BUILD_GUI=OFF \
  -DEVOLVER_BUILD_ENGINE=ON -DEVOLVER_OUTPUT_DIRECTORY="$PWD/build-wsl/bin"
cmake --build build-wsl --parallel 2
python3 gui/protocol/test_real_engine.py build-wsl/bin/evolver-engine
export EVOLVERPATH="$PWD/fe:$PWD/doc"
cmake -DEVOLVER_EXECUTABLE="$PWD/build-wsl/bin/evolver" -P scripts/smoke.cmake
build-wsl/bin/evolver -p1 -x -f planning/gui/fixtures/commands/cube.cmd fe/cube.fe
```

All exits 0; [final build](validation/05-wsl-final-build.txt),
[real harness](validation/05-real-wsl.txt),
[smoke](validation/05-smoke-wsl.txt),
[cube](validation/05-wsl-cube.stdout.txt). Sample stderr is empty. WSL CLI retains
GLUT/OpenGL, while the separate engine uses nulgraph without a GLUT loop.

### Native Qt acceptance and lifecycle

Build using the pinned Qt 6.8.3 / GCC 13.1 cache; deploy with windeployqt:

```powershell
$env:PATH = "C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"
cmake -S . -B build-gui '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' `
  '-DEVOLVER_BUILD_CLI=OFF' '-DEVOLVER_BUILD_GUI=ON' `
  '-DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/mingw_64'
cmake --build build-gui --parallel 2
& C:/Qt/6.8.3/mingw_64/bin/windeployqt.exe --release build-gui/gui/bin/evolver-gui.exe
$env:PATH = 'C:/Windows/system32;C:/Windows'
```

Build/deploy exit 0; [final build](validation/05-gui-final-build.txt),
[deployment](validation/05-deploy.txt). The GUI launch driver uses subprocess.run
with explicit argument lists, cwd and clean Windows PATH, a 55-second outer
bound, and writes exact final commands/cwds/exits to
[05-native-gui-commands.json](validation/05-native-gui-commands.json).
The first is the absolute-path form of:

```powershell
& build-gui/gui/bin/evolver-gui.exe --engine build-native/bin/evolver-engine.exe `
  --model fe/cube.fe --directory "$PWD" `
  --verify-bridge planning/gui/validation/05-native-console
```

The second omits --model and answers the real filename prompt with console Enter.
The third runs from the retained `05 Unicode` directory whose name includes
Greek Omega and a CJK character, loading its copied fe/cube.fe and searching
Unicode EVOLVERPATH with `load "cube"`. Qt launch, engine wide argv, wildcard/.fe
lookup, file opens, real evolution and close all pass. This is separate from the
phase-04 Unicode mock fixture. Final native GPU renderer: Intel(R) Graphics,
GL 4.6.0 - Build 32.0.101.8724. The hardware scene remains an explicit fixture.

[Windows job cleanup](validation/05-job-cleanup.txt) also passes: launch the actual
GUI/engine, identify its engine child through Get-CimInstance ParentProcessId,
open a SYNCHRONIZE child handle, forcibly terminate the GUI, then
WaitForSingleObject(child,3000) observes engine exit. This tests orphan cleanup,
not cooperative Stop. [Engine imports](validation/05-engine-imports.txt) contain
Winsock/shell runtime libraries and no GLUT/OpenGL. Final executable hashes are
in [05-binary-hashes.json](validation/05-binary-hashes.json).

### Numerical comparison, audits and limits

Identical p1 cube fixtures on native and WSL and actual GUI reports give:

| Metric | Value | Retained baseline difference |
| --- | --- | --- |
| load energy | 6 | 0 |
| first g 10 energy | 5.1124931277273973 | 0 |
| r then g 10 energy | 4.9046537626615123 | 0 |
| refined V/E/F/B/FE | 50/144/96/1/288 | 0 |
| volume / target residual | 1.00000000429515 / 4.29515e-9 | 0 |
| pressure | 3.27089373812904 | 0 |

Energy/body tolerance remains max(1e-12 absolute, 1e-12 relative), not a new
regression baseline. Every sample consistency check completes. Both legacy smoke
runs pass positive decreasing energy 6 -> 4.90465376266204 with default threading.

`python planning/gui/validation/05-check-evidence.py` and `git diff --check` pass;
the former audits real gate records, baseline values, paths/links/whitespace,
coverage, IDs, hashes and actual close evidence, and does not execute graphics.
Failures repaired in this session are detailed in sessions/05.md: launch/rebuild
driver timeouts, stdin tty shutdown loop, ack/process ordering, multiline loss,
incorrect > test, PowerShell Unicode literals, native LOAD unwind crash, mixed
path separators and temporary new macro/indentation warnings. Earlier build logs
remain diagnostic history (some inherited warnings); final targeted builds have
no new bridge/Qt warnings. PowerShell UTF-16 log captures were normalized to UTF-8
without changing text. Initial WSL timestamp clock-skew warnings were observed;
final incremental runs complete successfully.

Phase 06 retains complex prompt labels, graphics/subshell boundaries, full error
cleanup, usable fresh-session GUI recovery and real cooperative Stop. Phase 07
owns authoritative state payloads; phase 08 owns real model geometry. No real
GLUT interactive rendering, physical mixed-monitor DPI transition, human layout
approval or blanket Unicode shell/export API pass is claimed. Actual native Qt
hardware drawing and the real command bridge gates were run. Next is phase 06;
no phase-05 continuation remains.

## Phase-06 input, recovery and Stop (gate PASS, 2026-09-17)

Phase-05 prerequisite records were inspected. Initial worktree was clean.
Actual final commands at the repository root:

```powershell
cmake --build build-native --parallel 2
$env:PATH='C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;'+$env:PATH
cmake --build build-gui --parallel 2
python gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
& build-native/bin/evolver.exe -p1 -x -f planning/gui/fixtures/commands/cube.cmd fe/cube.fe
ctest --test-dir build-protocol --output-on-failure
```

```powershell
wsl -d Ubuntu -- bash -lc 'cd /mnt/c/Users/Henry/Documents/evolver && cmake --build build-wsl --parallel 2'
wsl -d Ubuntu -- bash -lc 'cd /mnt/c/Users/Henry/Documents/evolver && python3 gui/protocol/test_real_engine.py build-wsl/bin/evolver-engine'
wsl -d Ubuntu -- bash -lc 'cd /mnt/c/Users/Henry/Documents/evolver && EVOLVERPATH=$PWD/fe:$PWD/doc cmake -DEVOLVER_EXECUTABLE=$PWD/build-wsl/bin/evolver -P scripts/smoke.cmake'
wsl -d Ubuntu -- bash -lc 'cd /mnt/c/Users/Henry/Documents/evolver && EVOLVERPATH=$PWD/fe:$PWD/doc build-wsl/bin/evolver -p1 -x -f planning/gui/fixtures/commands/cube.cmd fe/cube.fe'
```

All final builds, smoke, sample, harness and CTest commands exit 0. The
native final sample was also rerun by `C:/Python314/python.exe` using
`subprocess.run([...], env=EVOLVERPATH, stdout=PIPE, stderr=PIPE, timeout=30)`;
it exited 0 and wrote the raw captures linked below.
[native](validation/06-real-native.txt) and [WSL](validation/06-real-wsl.txt)
real-engine harness logs record 11 passing groups. The WSL
[sample](validation/06-wsl-cube.stdout.txt) and native
[sample](validation/06-native-cube.stdout.txt) have empty
[WSL stderr](validation/06-wsl-cube.stderr.txt) and
[native stderr](validation/06-native-cube.stderr.txt). Legacy smoke energy falls from 6
to 4.90465376266204. The p1 cube energy, refined counts, volume and pressure
match the phase-05 retained baseline at printed precision; energy/body tolerance
is max(1e-12 absolute, 1e-12 relative), with zero observed difference. The
constraint target residual is 4.29515e-9. No tolerance changed.

With clean Windows PATH (`C:/Windows/system32;C:/Windows`), the actual native
Qt executable ran three times, sequentially, via `C:/Python314/python.exe`
`subprocess.run([...], cwd=os.getcwd(), timeout=60)` with resolved
engine/model/directory paths and these exact argument lists:

```text
['build-gui/gui/bin/evolver-gui.exe','--engine','build-native/bin/evolver-engine.exe','--model','fe/cube.fe','--directory',os.getcwd(),'--verify-bridge','planning/gui/validation/06-native-console']
['build-gui/gui/bin/evolver-gui.exe','--directory',os.getcwd(),'--engine','build-native/bin/evolver-engine.exe','--model','fe/cube.fe','--verify-worker-crash','planning/gui/validation/06-native-crash']
['build-gui/gui/bin/evolver-gui.exe','--directory',os.getcwd(),'--engine','build-native/bin/does-not-exist.exe','--verify-startup-failure','planning/gui/validation/06-native-startup']
```

Each exits 0 and reports RESULT PASS in its
[console](validation/06-native-console/checks.txt),
[crash](validation/06-native-crash/checks.txt), and
[startup](validation/06-native-startup/checks.txt) checks. The console capture
was inspected: transcript, Stop controls and labeled fixture are readable.
Intel(R) Graphics OpenGL 4.6.0 draws the native Qt scene. The engine is still
headless; no real model geometry is claimed. The crash check terminates the
real Windows child with `TerminateProcess`, then verifies a fresh worker and
valid command. Startup failure leaves a visible window with recovery controls.
Interactive legacy GLUT and the external OS `shell` command were not exercised.

`git diff --check` and native protocol CTest (2/2) pass. These are real C/Qt
runs, not mock substitutions. Early failed attempts and repairs are recorded
in [session 06](sessions/06.md).


## Phase 07 - Authoritative state

Result: **pass**. The engine publishes a complete `state_snapshot` at its
`READY_MAIN`/`NO_MODEL` owner boundaries and in answer to a safe-boundary
`query_state`. Payload contents are frozen in
[protocol.md](protocol.md) (D-025) and
[schema.json](../../gui/protocol/schema.json); the v1 envelope is unchanged.

Changed files: `src/bridge.c`, `gui/protocol/protocol.c`,
`gui/protocol/schema.json`, `gui/protocol/test_real_engine.py`,
`gui/engine.h`, `gui/engine.cpp`, `gui/shell.h`, `gui/shell.cpp`,
`gui/main.cpp`, `gui/verify_bridge.cpp`, `gui/bridge-coverage.csv`,
`planning/gui/protocol.md`, `planning/gui/DECISIONS.md`,
`planning/gui/validation.md`, `planning/gui/STATUS.md`,
`planning/gui/sessions/07.md`, `planning/gui/sessions/08.md`.

### Commands actually run

Native, PowerShell/Git Bash at the repository root on the existing TDM-GCC 10.3
cache; the Qt kit is unchanged Qt 6.8.3 / GCC 13.1.0:

```sh
cmake --build build-native --parallel 2
cmake --build build-protocol
cmake --build build-gui
export EVOLVERPATH="$PWD/fe;$PWD/doc"
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
build-native/bin/evolver.exe -p1 -x -f planning/gui/fixtures/commands/cube.cmd fe/cube.fe
python gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe
ctest --test-dir build-protocol --output-on-failure
git diff --check
```

WSL Ubuntu GCC 13.3.0 at the same checkout:

```sh
cmake --build build-wsl --parallel 2
python3 gui/protocol/test_real_engine.py build-wsl/bin/evolver-engine
export EVOLVERPATH="$PWD/fe:$PWD/doc"
cmake -DEVOLVER_EXECUTABLE="$PWD/build-wsl/bin/evolver" -P scripts/smoke.cmake
build-wsl/bin/evolver -p1 -x -f planning/gui/fixtures/commands/cube.cmd fe/cube.fe
ctest --test-dir build-wsl-protocol --output-on-failure
```

Every command above exits 0. Logs:
[native harness](validation/07-real-native.txt),
[WSL harness](validation/07-real-wsl.txt),
[native smoke](validation/07-smoke-native.txt),
[WSL smoke](validation/07-smoke-wsl.txt),
[native sample](validation/07-native-cube.stdout.txt),
[WSL sample](validation/07-wsl-cube.stdout.txt),
[native CTest](validation/07-protocol-native.txt),
[WSL CTest](validation/07-protocol-wsl.txt),
[GUI build](validation/07-gui-build.txt).
Both sample stderr files are empty. `git diff --check` reports nothing; it only
prints the repository's existing CRLF normalization warnings.

The real-engine harness now records **19 passing groups** on native and WSL,
eight of them new in this phase. Every snapshot the harness receives is also
checked against `schema.json` by the fixture decoder, so the frozen payload
shape is enforced on real engine output, not only on documentation.

### CLI reconciliation of published values

The same commands were run in the CLI and compared with the published strings.
Raw CLI captures are under [validation/07-native/](validation/07-native/).

| Fixture | CLI (`printf "%.17g"`) | Published snapshot | Difference |
| --- | --- | --- | --- |
| cube load | `6` `14 36 24 1 72` | `6`, same counts | exact |
| cube `g 10` | `5.1124931277273973` | `5.1124931277273973` | exact |
| cube `r; g 10` | `4.9046537626615123` `50 144 96` | identical | exact |
| cube body 1 | volume `1.0000000042951509`, pressure `3.2708937381290375`, target `1` | identical | exact |
| cube `ideal_rad := 1/3` | `0.33333333333333331` | `0.33333333333333331` | exact |
| mound load | `5` `18 40 24`, `angle` `90` | identical | exact |
| mound `angle := 60` | `60` | `60` | exact |
| twointor load | `3.3480762113533178` `26 96 72 2` | identical | exact |
| simplex3 load | `0.99999999999999989` `5 0 5 1`, volume `0.041666666666666664` | identical | exact |
| slidestr load | `6.9710537227038802` `7 5` | identical | exact |
| cube `quadratic` | `6` `50 36 24` | identical | exact |

Comparison is on the decimal strings, so the observed difference is zero, not a
tolerance. The retained phase-01/02 baselines print 15 significant digits, so
the two checks that compare against those baseline numbers (`cube` body volume
and pressure) use max(1e-12 absolute, 1e-12 relative); the observed difference
against the 15-digit baseline is below that bound. Smoke energy still falls from
6 to 4.90465376266204, and the p1 cube sample still prints
`BASELINE fixture=cube stage=refine_g10 energy=4.9046537626615123` on both
platforms. No tolerance changed and no numerical behavior changed.

### Query inertness and refusal

`query_state` is answered by the owner only while it already waits at
`READY_MAIN`; the receiver merely records the request. The harness checks that a
query reply repeats the same energy and counts, leaves `state_revision`
unchanged, and that a following `printf "%.17g",total_energy` prints the same
value; the harness asserts `AFTERQUERY 4.9046537626615123 96` against the
engine's own stdout. Nothing in
the snapshot path calls `recalc()` or `calc_content()`; stale stored values are
reported through `values_stale`/`volumes_current` instead.

A well formed query the owner cannot serve is refused with a non-fatal
`protocol_error` and the session keeps working. Verified refusals:
`query_state_not_at_safe_boundary` while `g 1000000` is executing and at a
pending `NO_MODEL` filename prompt, and `query_state_stale_request` for a
non-increasing request ID and for a stale `model_generation`.

### Stale replies

Engine side, a stale-generation or non-increasing-request query is refused
rather than guessed. GUI side, `Engine::staleSnapshot` drops a snapshot from
another generation or below the applied revision and counts it in
`staleStates`; the phase-07 GUI gate exercises that predicate directly with
stale-generation, stale-revision and current triples. This is a unit check of
the filter, not a forged wire frame: the real engine never emits a stale
snapshot, so no wire-level stale snapshot could be produced honestly.

### Numeric no-op precision

`real_format` publishes `kind double`, `bytes 8`, `decimal_digits 17`,
`radix 2`, and the exact non-finite spellings `nan`/`+inf`/`-inf`. The decimal
digit count is `(int)(mantissa_bits*0.30103)+2`, which is 17 for IEEE double and
21 for the x87 80-bit `long double`, so a `LONGDOUBLE` build stays
round-trippable without a separate code path.

The inspector shows each parameter in a field holding exactly the published
string. Committing it unedited sends no command at all: the GUI gate asserts the
transcript line `[No change: ideal_rad is already <published string> at
published precision; no command sent]`, an unchanged `state_revision` and an
unchanged field, and records the published string
(`published ideal_rad 0.33333333333333331`) in its checks log. The
harness also performs the wire round trip - read the published string, submit
`ideal_rad := <that string>`, and the next snapshot publishes the identical
string. A real edit is dispatched as an engine command and stays marked pending
until the engine publishes the applied value.

### Capability enablement

`capabilities` is derived, never hard-coded. Build entries come from the
compiled options and model entries from `web`; each model entry cites the source
guard that makes the operation unavailable (`command.c` single letters `G`, `M`,
`O`, `o`, `w`, `K`, `n`, `y`; `veravg.c:114`; `trirevis.c:595`;
`modify.c:597`; `modify.c:1385`). Exercised on the real engine:

| Fixture | Published capability enablement |
| --- | --- |
| `cube.fe` (soapfilm, linear) | `body_volumes`, `gravity`, `edge_divide` on; `torus`, `torus_duplication`, `metis_partitioning` off |
| `twointor.fe` (periodic) | `torus` and `torus_duplication` on |
| `slidestr.fe` | `representation string`, `vertex_averaging` on |
| `simplex3.fe` | `representation simplex`, `space_dimension 4`; all eleven simplex-unsupported operations off, `body_volumes` on |
| `cube.fe` + `quadratic` | `model_type quadratic`; `linear` restores it |

`metis_partitioning` is off because this engine is built without METIS, and
`screen_graphics` is off because it is built `EVOLVER_HEADLESS`. `CLAUDE.md` and
the phase-07 card describe `quad.fe` as the quadratic-model sample; it is not -
`fe/quad.fe` is a linear skew quadrilateral, and only `fe/mylarcube.fe` mentions
the quadratic model in a comment. The quadratic model is therefore exercised by
switching `cube.fe` with the `quadratic` command, which is a stronger check of
capability change anyway. Four menu actions in the GUI are enabled strictly from
the published map, checked in the GUI gate.

`fe/simplex3.fe` loaded and evolved cleanly here on both the native CLI and the
native engine, so the phase-01 "reproducibly exits 139" note did not reproduce
in this phase's runs. That baseline entry is left as recorded; it was not
re-audited.

### Real native Qt and hardware OpenGL

With clean Windows PATH (`C:/Windows/system32;C:/Windows`), the actual native Qt
executable ran via `C:/Python314/python.exe`
`subprocess.run([...], cwd=os.getcwd(), timeout=180)` with this argument list:

```text
[abspath('build-gui/gui/bin/evolver-gui.exe'),'--engine','build-native/bin/evolver-engine.exe','--model','fe/cube.fe','--directory',os.getcwd(),'--verify-state','planning/gui/validation/07-native-gui']
```

It exits 0 with **37 PASS lines and RESULT PASS** in
[checks](validation/07-native-gui/checks.txt), alongside retained
[events](validation/07-native-gui/events.jsonl),
[state](validation/07-native-gui/state.json),
[stdout](validation/07-native-gui/stdout.txt),
[stderr](validation/07-native-gui/stderr.txt) and
[window capture](validation/07-native-gui/window.png).
`Intel(R) Graphics` OpenGL `4.6.0 - Build 32.0.101.8724` draws the real scene;
no software rasterizer. The capture was inspected: the inspector shows the
published state, generation/revision, real format, representation, model type,
counts, energy, area, scale, the recalculation flag, the editable `ideal_rad`
field and the body volume/pressure - not the former fixture rows.

No mock or headless run substitutes for these. The engine remains headless and
the central scene is still the labeled GPU fixture; the model tree also remains
a fixture. Real model geometry was still phase 08 at that point.

## Phase 08 - Geometry capture

Engine `src/geomsnap.c` captures one complete display snapshot through the
existing `graphgen()` pipeline; `src/bridge.c` publishes it as
`evolver-primitives-v1` at the owner boundary. `src/graphgen.c` gains the
shared balanced callback stack, `src/display.c`'s exporters use it, and
`kb_error`'s recovery targets in `src/userio.c` unwind it. The contract is
frozen in [protocol.md](protocol.md) and
[schema.json](../../gui/protocol/schema.json) as D-026 to D-028.

### Commands

Native PowerShell at the repository root (TDM-GCC 10.3.0, CMake 4.3.1,
Python 3.14.3):

```powershell
cmake -S . -B build-native -G 'MinGW Makefiles' `
  '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DCMAKE_BUILD_TYPE=Release' `
  '-DEVOLVER_HEADLESS=ON' '-DEVOLVER_BUILD_GUI=OFF' '-DEVOLVER_BUILD_ENGINE=ON' `
  '-DEVOLVER_OUTPUT_DIRECTORY=C:/Users/Henry/Documents/evolver/build-native/bin'
cmake --build build-native --parallel 2
cmake -S gui/protocol -B build-protocol -G 'MinGW Makefiles' '-DCMAKE_BUILD_TYPE=Release'
cmake --build build-protocol --parallel 2
$env:EVOLVERPATH = "$PWD\fe;$PWD\doc"
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
build-native/bin/evolver.exe -p1 -x -f planning/gui/fixtures/commands/cube.cmd fe/cube.fe
ctest --test-dir build-protocol --output-on-failure
python gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe
python gui/protocol/test_protocol.py build-protocol/bin/protocol-mock-engine.exe
```

WSL Ubuntu (GCC 13.3.0, CMake 3.28.3, Python 3.12.3) from the same checkout,
using its own caches `build-wsl` and `build-wsl-protocol` with
`-DEVOLVER_BUILD_ENGINE=ON`, and the same smoke, cube, `ctest`, real-engine and
adversarial commands.

Raw logs: native
[smoke](validation/08-smoke-native.txt),
[cube](validation/08-native-cube.txt),
[ctest](validation/08-ctest-native.txt),
[real engine](validation/08-real-native.txt),
[adversarial](validation/08-protocol-native.txt); WSL
[smoke](validation/08-smoke-wsl.txt),
[cube](validation/08-wsl-cube.txt),
[ctest](validation/08-ctest-wsl.txt),
[real engine](validation/08-real-wsl.txt),
[adversarial](validation/08-protocol-wsl.txt).

Every configure, build, smoke, sample, CTest and harness command exited **0**.
CTest passes **2/2** on both platforms and the adversarial suite passes its
**22 groups**. The real-engine harness passes **28 groups on both platforms**,
nine of them new in this phase. The cube sample reproduces the retained
baseline exactly - `6`, `5.1124931277273973`, `4.9046537626615123` - so the
difference on the printed decimal strings is zero, not a tolerance; the
retained tolerance of max(1e-12 absolute, 1e-12 relative) is unchanged and
unused here. Both smokes report `6 -> 4.90465376266204`.

### Acceptance gate

| Gate item | Evidence | Result |
| --- | --- | --- |
| Cube soapfilm primitives are finite and correctly mapped | 08-real-*.txt group 20 | Pass: 24 facet primitives, 24 distinct packed facet IDs, non-zero vertex IDs on every corner, every coordinate finite and inside the unit cube to 1e-12, and one corner matching `vertex[1]`'s authoritative `%.17g` coordinates to 1e-12 |
| String model | 08-real-*.txt group 21 | Pass: `slidestr.fe` emits mapped edge primitives with both vertex IDs, `space_dimension` 2 and `coordinates_emitted` 2 |
| Periodic model | 08-real-*.txt group 22 | Pass: `twointor.fe` sets the torus flag and lists `torus_wrap` in `transforms_applied`, so the client does not wrap again |
| Curved model | 08-real-*.txt group 23 | Pass: `cube.fe` + `quadratic` tessellates to more primitives than the linear capture, all finite and inside the unit cube |
| Higher-dimensional model | 08-real-*.txt group 24 | Pass: `simplex3.fe` declares `space_dimension` 4 with `coordinates_emitted` 3, so the dropped component is stated rather than hidden |
| Transformed copies | 08-real-*.txt group 25 | Pass: `phelanc.fe` with `transform_depth 2; transforms on` emits more primitives, every copy index in `[0, transform_count)`, and each copy keeps its source facet ID |
| Chunking and byte accounting | 08-real-*.txt group 26 | Pass: `r; r; r` streams a multi-chunk transaction whose joined size is exactly `64 + 216*facets + 88*edges` and whose chunk count is exactly `ceil(bytes/65536)` |
| Induced capture failure publishes nothing | 08-real-*.txt group 27; 08-native-geometry/checks.txt | Pass: a show expression dividing by zero on facet 3 raises a recoverable error inside `graphgen()` after two facets are buffered; no `geometry_begin` is emitted, no transaction is left pending, the diagnostic arrives and the session keeps working |
| Export callbacks and state recover | 08-native-export.txt; 08-wsl-export.txt; 08-real-*.txt group 27 | Pass: after the same induced failure, `postscript` writes a real `%!PS` file, the engine publishes no geometry for it, and the next capture succeeds with a higher `geometry_revision` |
| Incomplete snapshots are never published | client fixture and Qt `Engine` | Pass: only a matching `geometry_end` after the exact byte and chunk count commits a snapshot; the fixture decoder and the Qt client both reject stale, duplicate, out-of-order and overflowing chunks |
| Model replacement | 08-real-*.txt group 28 | Pass: a `load` retargets geometry to the new generation and restarts `geometry_revision` at 1; stale-generation geometry is rejected by the decoder |

### CLI exporter regression

`src/display.c` previously saved its callbacks in locals, so a recoverable
error inside `graphgen()` left an exporter installed as the screen device. The
shared stack fixes that. The check drives the legacy CLI on stdin (a command
file is popped by the error, stdin is not):

```text
postscript / ooglfile / binary_off_file, then "show facets where 1/(id-3) > 0",
then a valid show expression, then postscript again
```

Both platforms exit 0 and report `RESULT PASS`: all three exporters write
non-empty files, the `Division by zero` error is raised and recovered, and the
second PostScript export after the error still starts with `%!PS`.
See [native](validation/08-native-export.txt) and
[WSL](validation/08-wsl-export.txt).

### Native Qt runs

Built with the pinned Qt 6.8.3 / GCC 13.1 `build-gui` cache and run three
times sequentially with a clean Windows PATH (`C:/Windows/system32;C:/Windows`)
against the phase-08 engine; the exact argument lists, cwd and exits are in
[08-native-gui-commands.json](validation/08-native-gui-commands.json).

| Run | Checks | Result |
| --- | --- | --- |
| `--verify-bridge` (phase-06 acceptance, regression) | 48 | [PASS](validation/08-native-gui/checks.txt) |
| `--verify-state` (phase-07 acceptance, regression) | 36 | [PASS](validation/08-native-state/checks.txt) |
| `--verify-geometry` (phase-08 acceptance) | 28 | [PASS](validation/08-native-geometry/checks.txt) |

`Intel(R) Graphics` OpenGL `4.6.0 - Build 32.0.101.8724` draws the real scene in
each run; no software rasterizer. The geometry run asserts on the real socket:
no geometry before a display, a committed snapshot after `autodisplay on`, the
frozen encoding name and magic, the declared coordinate space and axis order,
`approximate` true, a joined size matching the manifest counts exactly, one
primitive per engine facet, four per original facet after `r`, and a failed
capture that publishes nothing before capture resumes. Retained alongside it:
[events](validation/08-native-geometry/events.jsonl), the committed
[snapshot bytes](validation/08-native-geometry/geometry.bin), its
[manifest](validation/08-native-geometry/geometry-manifest.json),
[stdout](validation/08-native-geometry/stdout.txt),
[stderr](validation/08-native-geometry/stderr.txt) and the
[window capture](validation/08-native-geometry/window.png).

The phase-06 `--verify-bridge` regression also failed intermittently, about one
run in four, because it asserted on transcript bytes immediately after the
structured completion; stdout is drained independently of the control stream
(D-009), and the extra phase-08 control traffic widened the window. Those
checks now wait for the bytes rather than pausing, and four consecutive runs
pass. That race was in the check, not in the engine.

The first phase-08 Qt run **failed** and found a real defect: the phase-07 Qt
client treated a binary geometry frame and the `geometry_begin`/`geometry_end`
families as terminal protocol failures, so the session died the moment the
engine published geometry. The client now validates and retains the
transaction (D-028). The failure and its repair are why this run is recorded as
a gate item rather than a formality.

### Not exercised in phase 08

No geometry rendering, picking, selection or viewport use of the captured
snapshot: the central scene remains the labeled GPU fixture and the model tree
remains a fixture. Vertex-only primitives are not emitted (graphgen produces
none). The 16 MiB truncation ceiling and `dropped_nonfinite` are implemented
and declared but were not driven to fire by a real model. `LONGDOUBLE`,
`LONG_ID`, `FLOAT` and METIS engine builds were not built; interactive legacy
GLUT and the external OS `shell` command were not exercised.

### Not exercised

Selection payload freezing (phase 09/12), selective invalidation,
`LONGDOUBLE`/`LONG_ID`/METIS engine builds (the
`real_format` and capability derivation is compile-time, and only the default
`double`/32-bit/no-METIS build was run), interactive legacy GLUT, and the
external OS `shell` command.

## Phase 09 - Integrated viewport

The Qt viewport renders the engine's own complete `evolver-primitives-v1`
snapshots and shares the engine's camera. `src/geomsnap.c` captures `view[][]`
with each snapshot and `src/bridge.c` publishes it as the manifest's
`view_dimension`/`view_matrix`; `gui/snapshot.cpp` decodes, `gui/camera.cpp`
reproduces `src/grapher.c`'s view operations and `src/glutgraph.c`'s axis
rotation and orthographic window, and `gui/viewport.cpp` draws. The contract is
frozen in [protocol.md](protocol.md) and
[schema.json](../../gui/protocol/schema.json) as D-029 and D-030.

The first attempt at this phase could not compile or run anything; the machine
had no toolchain, recorded in
[09-toolchain-unavailable.txt](validation/09-toolchain-unavailable.txt), and the
phase was left incomplete. The toolchains were then installed - see
[09a-toolchain-install.txt](validation/09a-toolchain-install.txt) - and
everything below was actually executed.

### Commands

Native PowerShell at the repository root (TDM-GCC 10.3.0 at
`C:\Users\Henry\TDM-GCC-64`, CMake 4.4.3, Python 3.14.4, Qt 6.8.3 with its
MinGW GCC 13.1.0 kit):

```powershell
cmake -S . -B build-native -G 'MinGW Makefiles' `
  '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DCMAKE_BUILD_TYPE=Release' `
  '-DEVOLVER_HEADLESS=ON' '-DEVOLVER_BUILD_GUI=OFF' '-DEVOLVER_BUILD_ENGINE=ON' `
  '-DEVOLVER_OUTPUT_DIRECTORY=C:/Users/Henry/Documents/evolver/build-native/bin'
cmake --build build-native --parallel 2
$env:EVOLVERPATH = "$PWD\fe;$PWD\doc"
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
build-native/bin/evolver.exe -p1 -x -f planning/gui/fixtures/commands/cube.cmd fe/cube.fe
cmake -S gui/protocol -B build-protocol -G 'MinGW Makefiles' '-DCMAKE_BUILD_TYPE=Release'
cmake --build build-protocol --parallel 2
ctest --test-dir build-protocol --output-on-failure
python gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe
cmake -S . -B build-gui -G 'MinGW Makefiles' '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' `
  '-DCMAKE_BUILD_TYPE=Release' '-DEVOLVER_BUILD_CLI=OFF' '-DEVOLVER_BUILD_GUI=ON' `
  '-DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/mingw_64' `
  '-DCMAKE_C_COMPILER=C:/Qt/Tools/mingw1310_64/bin/gcc.exe' `
  '-DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1310_64/bin/g++.exe'
cmake --build build-gui --parallel 2
windeployqt --release --no-translations --no-opengl-sw build-gui/gui/bin/evolver-gui.exe
```

The GUI runs use a clean Windows PATH (`C:\Windows\system32;C:\Windows`) so only
the deployed Qt is loaded, and each is started with `Start-Process -Wait`
because a WIN32 subsystem application does not block the console.

WSL Ubuntu 26.04.1 LTS from the same checkout, own caches `build-wsl` and
`build-wsl-protocol`, with `-DEVOLVER_BUILD_ENGINE=ON` and
`-DCMAKE_C_COMPILER=gcc-13`, and the same smoke, cube, `ctest` and real-engine
commands.

Raw logs: [native build](validation/09a-native-build.txt),
[native smoke](validation/09a-smoke-native.txt),
[native cube](validation/09a-native-cube.txt),
[native ctest](validation/09a-ctest-native.txt),
[native real engine](validation/09a-real-native.txt),
[GUI build](validation/09a-gui-build.txt),
[deploy](validation/09a-deploy.txt);
[WSL build](validation/09a-wsl-build.txt),
[WSL smoke](validation/09a-smoke-wsl.txt),
[WSL checks](validation/09a-wsl-checks.txt),
[WSL protocol](validation/09a-wsl-protocol.txt),
[WSL real engine](validation/09a-real-wsl.txt),
[WSL apt](validation/09a-wsl-apt.txt).

Every configure, build, smoke, sample, CTest and harness command exited **0**.
CTest passes **2/2** on both platforms. The real-engine harness passes **31
groups on both platforms**, three of them new in this phase. The cube sample
reproduces the retained baseline exactly on both platforms - `6`,
`5.1124931277273973`, `4.9046537626615123` - so the difference on the printed
decimal strings is zero, not a tolerance; the retained tolerance of max(1e-12
absolute, 1e-12 relative) is unchanged and unused here. Both smokes report
`6 -> 4.90465376266204`.

### Acceptance gate

| Gate item | Evidence | Result |
| --- | --- | --- |
| The cube evolves in the same window as its console | 09a-native-viewport/checks.txt; [evolved.png](validation/09a-native-viewport/evolved.png) | Pass: real NVIDIA GeForce RTX 4080 SUPER, OpenGL `4.6.0 NVIDIA 591.86`; the drawn facet count equals the engine's authoritative facet count, `g 10` drops the energy below 6 and visibly changes the rendered pixels, and `r` gives exactly four primitives per original facet |
| Typed graphics/view commands agree with pointer navigation | 09a-native-viewport/checks.txt | Pass: typing `s`, `r`, `q` and dragging twelve pixels reach the same camera to a largest entry difference of **1.11e-16**, and the engine's own `view_matrix[][]` read back through the interpreter differs by the same **1.11e-16**; one zoom notch and a typed graphics `z` agree **exactly (0)**. Threshold 1e-9 |
| No GLUT window opens in bridge mode | 09a-native-viewport/checks.txt | Pass: the run enumerates visible top-level windows owned by the engine process and finds **0**, after startup and again after every view operation |
| Fit | 09a-native-viewport/checks.txt; [fitted.png](validation/09a-native-viewport/fitted.png) | Pass: the engine holds exactly the camera Fit computed (to 1e-12) and every drawn corner lies inside the engine's own [-1,1] cube |
| Camera published and round-trippable | 09a-real-*.txt groups 29-31 | Pass: the manifest's `view_matrix` equals the interpreter's own `%.17g` print exactly, a camera change leaves every published corner untouched, and resubmitting the published decimal strings reproduces them exactly |
| Real GPU shell regression (phase 03) | 09a-native-shell/checks.txt | Pass, 24 checks, with the rewritten viewport still drawing the labelled provisional fixture when no engine snapshot exists |
| Earlier-phase Qt regressions | 09a-native-bridge, 09a-native-state, 09a-native-geometry | Pass: **48**, **36** and **28** checks, `RESULT PASS` each, against the phase-09 engine |
| CLI regression | 09a-smoke-*.txt, 09a-native-cube.txt, 09a-wsl-checks.txt | Pass on both platforms, energies identical to the retained baseline |
| Whitespace/diff checks | `git diff --check` | Pass, exit 0, no output |
| Stability | three consecutive `--verify-viewport` runs | Pass, 46 checks each, after the harness race below was fixed |

### Defects found by the first real runs

Four, all found because these were real runs. They are described in full in
[session 09](sessions/09.md).

1. A `view_matrix[i][j] := v` assignment does **not** make the engine redisplay:
   it writes through the interpreter's global array that aliases `view`, so it
   sets no redisplay flag, while `set facet color` does. The client no longer
   waits for an echo the commit itself will never produce.
2. Shading lit the wrong model axis, because the legacy `vt3` axis rotation
   lives in the projection; normals now go through it too.
3. `graphgen` emits no normals unless the `normals` toggle is on or a facet's
   sides differ, so every facet drew at full brightness. The viewport computes
   the flat triangle normal exactly as `src/glutgraph.c`'s `Oglz_facet` does.
4. Three defects in the new checks themselves: mid-session stdout is block
   buffered into the pipe and was being parsed, a real newline leaked into a
   generated C++ string literal so the Qt harness sent a multi-line command, and
   the zoom section waited for any record instead of the graphics prompt, so a
   letter typed too early was refused as busy and the zoom silently did not
   happen. The fixed sleeps are gone and three consecutive runs pass.

A fifth change avoided weakening an older gate: phase 09's shell requests a
display itself, which broke the phase-08 check "no geometry is published before
a display". That check tests an engine property, so the phase-08 acceptance run
now turns the shell's request off (`Shell::autoDisplay`) and its gate is
unchanged.

### Toolchain findings

- TDM-GCC's NSIS installer requires UAC elevation this session could not grant.
  Its payload is plain `tar.xz`/`tar.lzma` component archives, so they were
  unpacked directly to `C:\Users\Henry\TDM-GCC-64`: the same compiler, with no
  registry, PATH or Start-menu changes.
- Ubuntu 26.04's default **GCC 15.2.0 cannot build the legacy engine**:
  `src/evalmore.c:2361: implicit declaration of function 'wait'`. GCC 14 and
  later reject implicit function declarations by default. The legacy source was
  not modernised for an unrelated task; `gcc-13` (13.4.0) was installed and
  selected explicitly. Phase 08 recorded GCC 13.3.0, so this is the nearest
  point release of the same supported series.
- CMake is 4.4.3 native and 4.2.3 in WSL; phase 08 recorded 4.3.1. Recorded, not
  hidden.

### Not exercised in phase 09

Selection and picking (phase 12). RGBA colour attributes, front/back colours,
labels, clipping and slicing controls, higher-order display fidelity and
perspective projection (phase 17) - only the orthographic legacy convention and
the 16 named colour indices are implemented, with `CLEAR` not drawn. DPI was not
re-measured for the viewport specifically; the phase-03 scaling evidence stands
and the phase-03 shell run passes unchanged. Pan is implemented from the
engine's arrow-key translations but has no dedicated numerical gate item. No
engine build other than the default `double` / 32-bit ID / no-METIS
configuration was built, and the legacy interactive GLUT display was not run.

## Phase 10 - First complete workflow

The section-3 example journey runs end to end in the real GUI against the real
isolated engine, and the surface the GUI saved reloads in the unmodified legacy
CLI. Open, Open recent, Save snapshot, Step, run count, Run, Stop, Refine, the
energy/residual/counts status, History and the busy/input-needed states are all
ordinary Evolver commands submitted through one dispatcher
(`Shell::dispatch`), so a button press and a typed line are the same thing to
the engine. No protocol message, schema field or engine source file changed in
this phase.

### Commands

Native PowerShell/Git Bash at the repository root, with the phase-09 toolchains
(TDM-GCC 10.3.0 for the engine, Qt 6.8.3 with its MinGW GCC 13.1.0 kit for the
GUI, CMake 4.4.3):

```sh
cmake --build build-gui --parallel 2          # Qt GUI, clean rebuild
cmake --build build-native --parallel 2       # legacy CLI and isolated engine
cp build-native/bin/evolver-engine.exe build-gui/gui/bin/evolver-engine.exe

# phase-10 acceptance journey (real window, real NVIDIA GL, real engine)
build-gui/gui/bin/evolver-gui.exe --engine <abs>/build-gui/gui/bin/evolver-engine.exe \
  --directory <repo> --verify-workflow planning/gui/validation/10-native-workflow

# gate part 2: reload the GUI-saved snapshot in the original CLI
printf 'printf "ENERGY %.17g\n",total_energy; ... q\nq\n' | \
  build-native/bin/evolver.exe -x planning/gui/validation/10-native-workflow/journey-cube.dmp

# regressions of every earlier acceptance run against this build
build-gui/gui/bin/evolver-gui.exe ... --verify-bridge   planning/gui/validation/10-regress-bridge
build-gui/gui/bin/evolver-gui.exe ... --verify-state    planning/gui/validation/10-regress-state
build-gui/gui/bin/evolver-gui.exe ... --verify-geometry planning/gui/validation/10-regress-geometry
build-gui/gui/bin/evolver-gui.exe ... --verify-viewport planning/gui/validation/10-regress-viewport
build-gui/gui/bin/evolver-gui.exe --verify              planning/gui/validation/10-regress-shell

# legacy checks
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
printf 'g 10\nr\ng 10\nq\nq\n' | build-native/bin/evolver.exe -x fe/cube.fe
wsl -d Ubuntu -u root -- cmake --build build-wsl --parallel 2 && smoke.cmake
ctest --test-dir build-protocol --output-on-failure
git diff --check
```

The GUI is launched for this gate **with no `--model`**, so the journey starts
where a user starts: at the engine's own startup file-name prompt.

### Results

| Check | Result |
| --- | --- |
| Phase-10 acceptance journey, `--verify-workflow` | **PASS**, 62 checks, exit 0. NVIDIA GeForce RTX 4080 SUPER, OpenGL `4.6.0 NVIDIA 591.86`. [checks](validation/10-native-workflow/checks.txt) |
| Gate part 2, CLI reload of the GUI-saved snapshot | **PASS**; counts exact, energy differs by 1.95e-14 absolute / 3.5e-15 relative against the retained 1e-12 tolerance. [10-cli-reload.txt](validation/10-cli-reload.txt) |
| Phase-06 `--verify-bridge` regression | PASS, 48 checks, exit 0 |
| Phase-07 `--verify-state` regression | PASS, 36 checks, exit 0 |
| Phase-08 `--verify-geometry` regression | PASS, 28 checks, exit 0 |
| Phase-09 `--verify-viewport` regression | PASS, 46 checks, exit 0 |
| Phase-03 `--verify` shell regression | PASS, 24 checks, exit 0 |
| Native legacy smoke | PASS, `6 -> 4.90465376266204`, identical to the phase-01 baseline |
| Native `g 10` / `r` / `g 10` on `fe/cube.fe` | PASS, `5.11249312772740` then `4.90465376266204`, identical to the baseline |
| WSL legacy build and smoke | PASS, `6 -> 4.90465376266204` |
| `ctest --test-dir build-protocol` | PASS, `protocol-c-codec` and `protocol-v1-adversarial`, 2/2 |
| `git diff --check` | Clean (only pre-existing LF/CRLF advisory warnings) |
| Trailing whitespace in changed/added files | None |

### The journey, with its measured numbers

| Step | Command actually sent | Observed |
| --- | --- | --- |
| Start | - | `Input needed (file_name)`; Step, Run, Refine and Save held |
| Open `fe/cube.fe` | the bare path, answering the prompt | READY_MAIN, 14/36/24 V/E/F, energy `6`, viewport draws the cube |
| Run button, count 10 | `g 10` | energy `5.1124931277273973`, image changed, History `ok at READY_MAIN` |
| Typed `r` | `r` | facets 24 -> 96, viewport draws the refined mesh |
| Inspect body 1 | - | target `1`, residual `0` |
| Edit target to 1.2 | `body[1].target := 1.2` | published target `1.2`, residual `-0.19999999999999996` |
| Run button again | `g 10` | residual `4.8863129098464242e-09`, status bar follows |
| Long run and Stop | `g 1000000`, then cancel | `Running` -> `cancel_ack` -> `cancelled` -> `Ready` |
| Typed `s` then `q` | `s`, `q` | `Input needed (graphics)`, model actions held, then READY_MAIN |
| Save snapshot | `dump "<path>"` | 12981-byte datafile, energy `5.5355003374582994` |
| Reopen from Open recent | `load "<path>"` | new generation, 24 facets, energy `6` |

Snapshot reload comparison, GUI published value against the CLI after reload:
energy `5.5355003374582994` vs `5.5355003374583189` (1.95e-14); area identical
to energy; vertices 50, edges 144, facets 96, bodies 1 all exact;
`body[1].volume` `1.2` vs `1.2000000000000042` (4.2e-15); `body[1].target` `1.2`
exact; `body[1].pressure` `3.0752779656948728` vs `3.0752779656948701`
(2.7e-15). Every difference is inside the retained dump/reload tolerance of
max(1e-12 absolute, 1e-12 relative). The edited target reloading exactly is what
shows the CLI received the GUI's *edit*, not only its mesh.

### One real defect the first run exposed

The first acceptance run failed four consecutive checks from "Stop is available
while busy". A command that has been submitted but whose `command_started` has
not arrived yet is already the user's running command - the status bar said
`Running` - but `Engine::cancel()` refuses without an execution, so Stop was
disabled and, if pressed, would have answered "No running command to stop". The
fix holds the request (`Shell::pumpStop`) and delivers it as soon as there is an
execution to cancel, clearing it if the engine returns to a boundary first. This
is a real interactive race, not a harness artifact.

### Not exercised in phase 10

Selection and picking (phase 12). The action registry, guided forms and action
search (phase 11): the workflow controls are direct, and converting them to the
shared registry path is phase 11's own deliverable. Solver settings, scale,
convergence criteria and history plots (phase 13). Selection-scoped refinement
and the rest of the mesh family (phase 14). The model tree is still a labelled
fixture. History is a record and a replay-on-double-click, not a script export
(phase 19). Recent files are stored in `QSettings` under
`SurfaceEvolver/evolver-gui` and were not tested across a machine migration.
`session.quit` remains planned: the window close path shuts the engine down at
its boundary, but no File > Close action was added. No engine build other than
the default `double` / 32-bit ID / no-METIS configuration was used, and no
engine source file changed in this phase.

## Phase 11 - Action registry and guided forms

Every operation the GUI offers is now described once, and the menus, the
phase-10 toolbar controls, the action search and the generated forms all read
that one description. The gate ran on real hardware against the real isolated
engine. One engine field was added: the optional additive `redefined_letters`
in the state snapshot (D-037). Protocol v1 stays frozen - no message type,
required field, limit or state semantic changed.

### Commands

Native PowerShell / Git Bash at the repository root, with the phase-09
toolchains (TDM-GCC 10.3.0 for the engine, Qt 6.8.3 with its MinGW GCC 13.1.0
kit for the GUI, CMake 4.4.3):

```sh
cmake --build build-native --parallel 4      # legacy CLI and isolated engine
cmake --build build-gui --parallel 4         # Qt GUI
cp build-native/bin/evolver-engine.exe build-gui/gui/bin/evolver-engine.exe
export EVOLVERPATH="$PWD/fe;$PWD/doc"

# phase-11 acceptance gate (real window, real NVIDIA GL, real engine)
build-gui/gui/bin/evolver-gui.exe --engine <abs>/build-gui/gui/bin/evolver-engine.exe \
  --directory <repo> --verify-actions planning/gui/validation/11-native-actions

# regressions of every earlier acceptance run against this build
build-gui/gui/bin/evolver-gui.exe ... --verify-bridge   planning/gui/validation/11-regress-bridge
build-gui/gui/bin/evolver-gui.exe ... --verify-state    planning/gui/validation/11-regress-state
build-gui/gui/bin/evolver-gui.exe ... --verify-geometry planning/gui/validation/11-regress-geometry
build-gui/gui/bin/evolver-gui.exe ... --verify-viewport planning/gui/validation/11-regress-viewport
build-gui/gui/bin/evolver-gui.exe ... --verify-workflow planning/gui/validation/11-regress-workflow
build-gui/gui/bin/evolver-gui.exe --verify              planning/gui/validation/11-regress-shell

# engine and legacy checks
py -3 gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe
wsl -d Ubuntu -- python3 gui/protocol/test_real_engine.py build-wsl/bin/evolver-engine
ctest --test-dir build-protocol --output-on-failure
wsl -d Ubuntu -- ctest --test-dir build-wsl-protocol --output-on-failure
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
wsl -d Ubuntu -- cmake --build build-wsl --parallel 2 && smoke.cmake
printf 'g 10\nr\ng 10\nq\nq\n' | build-native/bin/evolver.exe -x fe/cube.fe
git diff --check
```

The GUI is launched for this gate **with no `--model`**, so the run opens
`fe/cube.fe` itself through the registry's Open action.

### Results

| Check | Result |
| --- | --- |
| Phase-11 acceptance gate, `--verify-actions` | **PASS**, 70 checks, exit 0. NVIDIA GeForce RTX 4080 SUPER, OpenGL `4.6.0 NVIDIA 591.86`. [checks](validation/11-native-actions/checks.txt) |
| Registry spellings equal the single letters they replace | **PASS**, exact. `go 10` and `g 10` both print `5.1124931277273991`; `'r'` and `r` both give 96 facets and `4.9046537626620408`. Difference 0, not a tolerance. [11-cli-spellings.txt](validation/11-cli-spellings.txt) |
| Manual links for every registry action | PASS, 16 of 16 resolve to a local `doc/*.htm` file **and** an existing `name="..."` anchor |
| Registry ids are inventory rows | PASS, 16 of 16 are rows in [coverage.csv](../../gui/commands/coverage.csv); `analysis.element_lists` was added, an inventory gap this phase found |
| Real-engine protocol harness, native | PASS, all groups including the new redefined-letters group. [11-real-native.txt](validation/11-real-native.txt) |
| Real-engine protocol harness, WSL | PASS, same groups. [11-real-wsl.txt](validation/11-real-wsl.txt) |
| Phase-06 `--verify-bridge` regression | PASS, 48 checks, exit 0 |
| Phase-07 `--verify-state` regression | PASS, 36 checks, exit 0 |
| Phase-08 `--verify-geometry` regression | PASS, 28 checks, exit 0 |
| Phase-09 `--verify-viewport` regression | PASS, 46 checks, exit 0 |
| Phase-10 `--verify-workflow` regression | PASS, 62 checks, exit 0 |
| Phase-03 `--verify` shell regression | PASS, 24 checks, exit 0 |
| Native legacy smoke | PASS, `6 -> 4.90465376266204`, identical to the phase-01 baseline |
| Native `g 10` / `r` / `g 10` on `fe/cube.fe` | PASS, `4.90507069041723` then `4.90465376266204`, identical to the baseline |
| WSL legacy build and smoke | PASS, `6 -> 4.90465376266204` |
| `ctest --test-dir build-protocol` | PASS, 2/2 |
| `ctest --test-dir build-wsl-protocol` | PASS, 2/2 |
| `git diff --check` | Clean; only the pre-existing LF/CRLF advisory warnings |
| Trailing whitespace in changed/added files | None |

### The gate, with what it measured

| Field kind | Action | Measured |
| --- | --- | --- |
| Repeat count | `evolve.go` | preview `go 10` then `go 5`; the spin box carries the schema's 1..100000000; `3.5`, `abc` and `0` are each refused with a reason; sending it moved the energy `6` to `5.1124931277273973` |
| Numeric / expression | `evolve.scale` | `0.1` and `0.02*2` both previewed; `0.05; q` refused as "A semicolon would make this two commands"; `(1+1` refused as unbalanced; sending `0.0625` published `scale` `0.0625` |
| Enum, with a dependent parameter | `model.order` | `linear`/`quadratic`/`lagrange`; choosing lagrange reveals its order and the preview becomes `lagrange 2`; a parameter that does not apply is hidden and left out; sending `quadratic` published `model_type` `quadratic`, and `linear` put it back |
| File | `file.dump`, `startup.load` | a folder that does not exist is refused before anything is sent; the preview is the path as an Evolver string literal; the engine wrote the named file; a `load` path that does not exist is refused |
| Element selector | `analysis.element_lists` | `vertices`, `edges where length > 0.1`, `facet[3]` and `bodies` accepted; `sprockets` refused for not starting with an element word; `edges where (length > 1` refused as unbalanced; `list edges where id == 1` reached History exactly as previewed |

| Capability answer | Case | What the user is told |
| --- | --- | --- |
| Unavailable | `metis_partitioning` false in this build | "The engine reports the capability "metis_partitioning" as unavailable for this build and model." The menu item is disabled with the same tooltip; running it anyway is refused in the console |
| Unavailable | `torus_duplication` false for `cube.fe` | the same rule, from the model rather than the build |
| Unknown | no state published yet | "The engine has not published its state yet, so whether this operation is available is unknown. It is not disabled." |
| Unknown | a build whose map lacks the key | "This engine build does not report the capability "metis_partitioning", so the operation's availability is unknown. It has not been reported as disabled." |

| Redefinable letter | Observed |
| --- | --- |
| Freshly loaded cube | `redefined_letters` empty; the Refine action says r is not redefined and that it sends `'r'` |
| After `r :::= { print 12345 }` | the engine publishes `["r"]`; the action and its menu tooltip say r is *currently redefined*; the Refine control still sends `'r'` and facets go 24 to 96, so the redefinition did not capture the control |
| Deliberately choosing the definition | the form previews the bare `r` and says it will run "whatever r currently means"; running it left the facet count alone and printed `12345` |
| Reopening the model | the engine publishes an empty list again |

### Limitations recorded, not hidden

The registry holds 16 reviewed actions, not the whole command language: closing
the remaining inventory rows is phases 12-21, and each family keeps its own
phase. Selection and picking are still phase 12, so the element-selector field
is a typed generator with validation, not a picked selection. `mesh.average`,
`mesh.pop` and `mesh.torus_duplicate` expose their whole-model form only; their
modes, raw variants and period index are phase 14. `evolve.gravity` sets the
constant but not the toggle (phase 13). The search is a substring match over the
registry, not a ranked index. The METIS action was exercised only in a build
without METIS, so its disabled path is proved and its enabled path is not. Only
the default `double` / 32-bit ID / no-METIS engine build was used. The model
tree remains a labelled fixture.

## Phase 12 - Selection and inspector

A pick, a browser row and a typed command now all name the same thing: the
engine's own typed, oriented packed element ID inside one model generation. The
gate ran on real hardware against the real isolated engine. One engine field was
added - the optional additive `element_page` answer to an optional additive
`elements` request on `query_state` (D-042). Protocol v1 stays frozen: no
message type, required field, limit or state semantic changed, and a client that
sends no `elements` gets exactly the phase-07 answer.

### Commands

Native PowerShell / Git Bash at the repository root, with the phase-09
toolchains (TDM-GCC 10.3.0 for the engine, Qt 6.8.3 with its MinGW GCC 13.1.0
kit for the GUI, CMake 4.4.3):

```sh
cmake --build build-native --parallel 4      # legacy CLI and isolated engine
cmake --build build-gui --parallel 4         # Qt GUI
cp build-native/bin/evolver-engine.exe build-gui/gui/bin/evolver-engine.exe
export EVOLVERPATH="$PWD/fe;$PWD/doc"

# phase-12 acceptance gate (real window, real NVIDIA GL, real engine)
build-gui/gui/bin/evolver-gui.exe --engine <abs>/build-gui/gui/bin/evolver-engine.exe \
  --directory <repo> --verify-selection planning/gui/validation/12-native-selection

# regressions of every earlier acceptance run against this build
build-gui/gui/bin/evolver-gui.exe ... --model <repo>/fe/cube.fe --verify-bridge   planning/gui/validation/12-regress-bridge
build-gui/gui/bin/evolver-gui.exe ... --verify-state    planning/gui/validation/12-regress-state
build-gui/gui/bin/evolver-gui.exe ... --model <repo>/fe/cube.fe --verify-geometry planning/gui/validation/12-regress-geometry
build-gui/gui/bin/evolver-gui.exe ... --verify-viewport planning/gui/validation/12-regress-viewport
build-gui/gui/bin/evolver-gui.exe ... --verify-workflow planning/gui/validation/12-regress-workflow
build-gui/gui/bin/evolver-gui.exe ... --verify-actions  planning/gui/validation/12-regress-actions
build-gui/gui/bin/evolver-gui.exe --verify              planning/gui/validation/12-regress-shell

# engine and legacy checks
py -3 gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe
wsl -d Ubuntu -- python3 gui/protocol/test_real_engine.py build-wsl/bin/evolver-engine
ctest --test-dir build-protocol --output-on-failure
wsl -d Ubuntu -- ctest --test-dir build-wsl-protocol --output-on-failure
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
wsl -d Ubuntu -- cmake --build build-wsl --parallel 2 ; smoke.cmake
printf "g 10\nr\ng 10\nq\nq\n" | build-native/bin/evolver.exe -x fe/cube.fe
git diff --check
```

The GUI is launched for this gate **with no `--model`**, so the run opens
`fe/cube.fe` itself at the engine's own file-name prompt. `--verify-bridge` and
`--verify-geometry` need `--model`, because both assert an engine that is
already at `READY_MAIN`.

### Results

| Check | Result |
| --- | --- |
| Phase-12 acceptance gate, `--verify-selection` | **PASS**, 84 checks, exit 0. NVIDIA GeForce RTX 4080 SUPER, OpenGL `4.6.0 NVIDIA 591.86`. [checks](validation/12-native-selection/checks.txt) |
| Real-engine protocol harness, native (new element-page group) | PASS, 33 groups. [12-real-native.txt](validation/12-real-native.txt) |
| Real-engine protocol harness, WSL | PASS, same groups. [12-real-wsl.txt](validation/12-real-wsl.txt) |
| Phase-06 `--verify-bridge` regression | PASS, 48 checks, exit 0 |
| Phase-07 `--verify-state` regression | PASS, 36 checks, exit 0 |
| Phase-08 `--verify-geometry` regression | PASS, 28 checks, exit 0 |
| Phase-09 `--verify-viewport` regression | PASS, 46 checks, exit 0 |
| Phase-10 `--verify-workflow` regression | PASS, 62 checks, exit 0 |
| Phase-11 `--verify-actions` regression | PASS, 70 checks, exit 0 |
| Phase-03 `--verify` shell regression | PASS, 24 checks, exit 0 |
| Native legacy smoke | PASS, `6 -> 4.90465376266204`, identical to the phase-01 baseline |
| Native `g 10` / `r` / `g 10` on `fe/cube.fe` | PASS, `4.90507069041723` then `4.90465376266204`, identical to the baseline |
| WSL legacy build and smoke | PASS, `6 -> 4.90465376266204` |
| `ctest --test-dir build-protocol` | PASS, 2/2 |
| `ctest --test-dir build-wsl-protocol` | PASS, 2/2 |
| `git diff --check` | Clean; only the pre-existing LF/CRLF advisory warnings |

### The gate, with what it measured

| Property | Measured |
| --- | --- |
| Paged browsing | The first page's `total` is the engine's own count for that type. After one refine the 144 edges came back as a 17-entry page with `more` true; Next moved to the engine's own `next_offset` and returned a disjoint set; Previous returned to offset 0. Vertices, edges, facets, bodies and facetedges all page. |
| Pick resolves an engine identity | At a pixel clear of every corner, the pick is the **nearest** of the 6 facets covering it, by the packed source ID the snapshot carried. At a corner it is the nearest source vertex within the 9-pixel radius. A click on nothing selects nothing. |
| Property queries | The inspector's facet area equalled `printf "%.17g", facet[k].area` digit for digit, and the selection's ordinal equalled `facet[k].id`, the engine's own element id. |
| Supported edits | Committing the unedited `x` field sent **no command at all** and said so. Editing it sent exactly `vertex[3].x := 0.375` through the one dispatcher, History recorded that command, and the engine republished `0.375`. |
| Typed and UI edits reconcile | `vertex[3].y := 0.625` typed into the console was reconciled into the same inspector without re-picking. |
| Deleted identity | `delete edge[k]` dropped the selection with "the element it named no longer exists; its storage slot was freed", cleared the viewport highlight, and a direct identity question to the engine confirmed the packed ID `805306371` is now a free slot. |
| Recycled slot | `delete edge[k]; refine edges` in one execution also dropped the selection rather than letting the slot's new occupant inherit it. |
| Reload | `load "fe/cube.fe"` retired the selection with the generation reason, and the engine moved to a later `model_generation`. |
| Curved surface | The quadratic cube displays 96 tessellated primitives for 24 facets; every one carries a source facet ID, and a pick on a tessellated primitive resolved to a facet ordinal inside the engine's facet count. |
| Overlapping periodic copies | `fe/phelanc.fe` with `transform_depth 2; transforms on` published 2760 primitives from copies, one source facet appearing as several. A pick on a copy selected the **source** element, the inspector reported which copy was clicked, and the picked depth equalled the nearest of the candidates covering that pixel. |
| Selector field | The registry's element selector offers the confirmed selection, fills with `facet[85]`, and previews `list facet[85]` - the same registry path, not a second selection route. |

### Defects this gate found and repaired

1. **A page could exceed the protocol's token ceiling.** The first run asked for
   50 edges and the client's v1 parser rejected the frame, killing the session
   with `Invalid engine protocol`. The binding limit is the parser's token
   ceiling, not the byte count, so the engine now spends element entries from
   the same detail budget the other lists use and answers with however many fit,
   reporting `more` and `next_offset`. The first entry of a request is always
   emitted.
2. **A query queued while the engine was busy was never sent.** Boundary
   snapshots arrive before the engine is ready again, so a query queued from
   `stateChanged` was refused and then sat in the queue until the next unrelated
   command. The queue is now pumped at `command_finished` as well.
3. **Teardown could reach a half-destroyed window.** The acceptance run passed
   all its checks and then crashed with an access violation during shutdown,
   which made the process exit code useless. `Shell` now has a destructor that
   detaches the engine and viewport callbacks - each of which captures the shell
   and its widgets - before anything is deleted. Exit 0 after the fix.

### Limitations recorded, not hidden

- A page shares the snapshot's existing detail budget, so a model with very many
  parameters or quantities leaves less room for elements and the page comes back
  shorter. It is never empty: the first entry of a request is always emitted.
- Revalidation cannot distinguish a freed slot refilled by an element with the
  same lineage **and** the same structural neighbourhood; the engine has no
  per-element birth counter. Every other reuse, every deletion and every reload
  is detected, and no edit is allowed while the selection is unconfirmed.
- Supported edits are vertex coordinates (the first three), edge and facet
  density, and a body's target volume. Colour, constraints, boundaries, fixing
  and the general `set`/`unset` forms stay with phases 14 to 17.
- Selection-scoped mesh operations are phase 14; the registry's selector field is
  filled by the selection but each action's scope is unchanged.
- Multiple selection is not implemented: one element is selected at a time.

## Phase 13 - Evolution controls

First-order solver and scale settings, conjugate-gradient controls, convergence
stopping and history plots. The gate ran on real hardware against the real
isolated engine. One engine field was added - the optional additive `solver`
block on the state snapshot (D-045). Protocol v1 stays frozen: no message type,
required field, limit or state semantic changed, and a client that ignores the
field behaves exactly as before.

### Commands

Native Git Bash at the repository root, with the phase-09 toolchains (TDM-GCC
10.3.0 for the engine, Qt 6.8.3 with its MinGW GCC 13.1.0 kit for the GUI,
CMake 4.4.3):

```sh
cmake --build build-native --parallel 4      # legacy CLI and isolated engine
cmake --build build-gui --parallel 4         # Qt GUI
cp build-native/bin/evolver-engine.exe build-gui/gui/bin/evolver-engine.exe
export EVOLVERPATH="$PWD/fe;$PWD/doc"

# phase-13 acceptance gate (real window, real NVIDIA GL, real engine)
build-gui/gui/bin/evolver-gui.exe --engine <abs>/build-gui/gui/bin/evolver-engine.exe \
  --directory <repo> --verify-evolution planning/gui/validation/13-native-evolution

# regressions of every earlier acceptance run against this build
build-gui/gui/bin/evolver-gui.exe ... --model <repo>/fe/cube.fe --verify-bridge    planning/gui/validation/13-regress-bridge
build-gui/gui/bin/evolver-gui.exe ... --verify-state     planning/gui/validation/13-regress-state
build-gui/gui/bin/evolver-gui.exe ... --model <repo>/fe/cube.fe --verify-geometry  planning/gui/validation/13-regress-geometry
build-gui/gui/bin/evolver-gui.exe ... --verify-viewport  planning/gui/validation/13-regress-viewport
build-gui/gui/bin/evolver-gui.exe ... --verify-workflow  planning/gui/validation/13-regress-workflow
build-gui/gui/bin/evolver-gui.exe ... --verify-actions   planning/gui/validation/13-regress-actions
build-gui/gui/bin/evolver-gui.exe ... --verify-selection planning/gui/validation/13-regress-selection
build-gui/gui/bin/evolver-gui.exe --verify               planning/gui/validation/13-regress-shell

# engine and legacy checks
py -3 gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe
wsl -d Ubuntu -- python3 gui/protocol/test_real_engine.py build-wsl/bin/evolver-engine
ctest --test-dir build-protocol --output-on-failure
wsl -d Ubuntu -- ctest --test-dir build-wsl-protocol --output-on-failure
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
wsl -d Ubuntu -- cmake -DEVOLVER_EXECUTABLE=$PWD/build-wsl/bin/evolver -P scripts/smoke.cmake
printf 'g 10\nr\ng 10\nq\nq\n' | build-native/bin/evolver.exe -x fe/cube.fe
git diff --check
```

### Results

| Check | Result |
| --- | --- |
| Phase-13 acceptance gate, `--verify-evolution` | **PASS**, 97 checks, exit 0. NVIDIA GeForce RTX 4080 SUPER, OpenGL `4.6.0 NVIDIA 591.86`. [checks](validation/13-native-evolution/checks.txt) |
| Real-engine protocol harness, native (two new solver groups) | PASS, 35 groups |
| Real-engine protocol harness, WSL | PASS, the same 35 groups |
| Phase-06 `--verify-bridge` regression | PASS, 48 checks, exit 0 |
| Phase-07 `--verify-state` regression | PASS, 36 checks, exit 0 |
| Phase-08 `--verify-geometry` regression | PASS, 28 checks, exit 0 |
| Phase-09 `--verify-viewport` regression | PASS, 46 checks, exit 0 |
| Phase-10 `--verify-workflow` regression | PASS, 62 checks, exit 0 |
| Phase-11 `--verify-actions` regression | PASS, 70 checks, exit 0, after the manual-anchor repair below |
| Phase-12 `--verify-selection` regression | PASS, 84 checks, exit 0, after the pixel-rounding repair below |
| Phase-03 `--verify` shell regression | PASS, 24 checks, exit 0 (see the focus note below) |
| Native legacy smoke | PASS, `6 -> 4.90465376266204`, identical to the phase-01 baseline |
| Native `g 10` / `r` / `g 10` on `fe/cube.fe` | PASS, `4.90507069041723` then `4.90465376266204`, identical to the baseline |
| WSL legacy build and smoke | PASS, `6 -> 4.90465376266204` |
| `ctest --test-dir build-protocol` | PASS, 2/2 |
| `ctest --test-dir build-wsl-protocol` | PASS, 2/2 |
| `git diff --check` | Clean; only the pre-existing LF/CRLF advisory warnings |

### The gate, with what it measured

| Property | Measured |
| --- | --- |
| Published solver state | A freshly loaded `cube.fe` publishes `scale_mode=optimizing scale_limit=1 scale_scale=1 conjugate_gradient=false ribiere=true check_increase=false area_normalization=false jiggle=false jiggle_temperature=0.050000000000000003 runge_kutta=false diffusion=false diffusion_coefficient=0` - Evolver's own defaults. The panel shows each one exactly as published. |
| Published equals the interpreter's own print | `scale`, `scale_limit`, `scale_scale` and `total_time` equal `printf "%.17g"` of the same names digit for digit: `0.10000000000000001`, `1`, `1`, `0`. Difference 0, not a tolerance. |
| Each control moves only what it names | `scale_limit := 0.35` left the scale mode alone; `optimize off` fixed the mode and left the bound at 0.35; `optimize 1` restored optimizing mode with bound 1; the Polak-Ribiere box moved `ribiere` and nothing else. |
| A refresh is not a user action | A typed `conj_grad on` was reconciled into the check box and History grew by exactly one row - the typed command - so the box sent nothing of its own. |
| An unedited field sends nothing | Apply on a field still holding the published scale added no History row and said `[No change: ...]`. |
| **cube.fe: GUI route vs typed route** | Panel bound `0.5`, panel conjugate gradient on, toolbar Run 20, against typed `scale_limit := 0.5`, `conj_grad on`, `go 20`. Both publish `5.1124931277273982`, the same body volume and residual `0`. **Difference 0, not a tolerance.** |
| **mound.fe: GUI route vs typed route** | Panel multiplier `0.9`, panel increase check on, toolbar Run 15, against typed `scale_scale := 0.9`, `check_increase on`, `go 15`. Both publish `4.0359009098887029`, volume `0.99999999978626941` and residual `-2.1373058878282336e-10`. **Difference 0.** |
| Convergence is the interpreter's own test | The previewed command is the braced `DO ... WHILE`, shown in full before it is sent. It stopped itself after **4** iterations at a `1e-8` threshold, reaching `5.1124931277273973`, and `go 4` on the same reloaded surface reaches **exactly** that string. Every solver setting was identical before and after. |
| Stop during a convergence run | With a threshold that can never be met (`-1`) and a limit of 100000000, Stop ended the run at a safe point. The convergence row is recorded `cancelled at READY_MAIN`, the Stop request has its own row, every solver setting is unchanged, a boundary state was still published, and a following `go 1` completed `ok at READY_MAIN`. |
| Plotting changes nothing | Painting all three series and then clearing the collected samples left the published energy, every solver setting, the state revision and the generation unchanged, and sent no command at all. |
| The plot draws published numbers | After five Steps on `mound.fe` the energy series drew 6 of 6 samples with range `4.05713` to `5`, the engine's own published extremes; the residual series drew 6 of 6 with range `-3.59632240226615e-05` to `2.0788648914749075e-05`, the published residuals' own range. |
| Registry coverage | All 15 evolution controls are registry actions in the Evolve menu, each also a menu item built from the registry; the registry now holds 30 actions, every one with a manual page and anchor that exist and an inventory row in `gui/commands/coverage.csv`. |

### Defects this gate found and repaired

1. **The engine published only part of the solver block.** The first run's
   comparison of the whole settings block showed `area_normalization=`,
   `runge_kutta=`, `diffusion=`, `diffusion_coefficient=` and
   `jiggle_temperature=` empty: the engine binary in use predated those fields.
   Rebuilding the engine is the fix; the check that caught it - comparing the
   entire published block rather than only the fields under test - is retained.
2. **A convergence threshold of zero is reachable.** The Stop check first used a
   `0` threshold, expecting it never to be met; the cube reaches an energy that
   stops changing at all in four iterations, so the run finished on its own
   before Stop could act. The check now uses a negative threshold, which
   `abs(...) > tolerance` can never satisfy, so only Stop or the iteration limit
   can end that run.
3. **A manual anchor that does not exist.** `evolve.diffusion` pointed at
   `toggle.htm#diffusion`; the anchor in that page is `diffusion toggle`, and
   the prose page is `iterate.htm#diffusion`. The phase-11 inventory check caught
   it in its own regression run; the registry now points at
   `iterate.htm#diffusion`.
4. **A phase-12 pick check was sensitive to sub-pixel rounding.** Adding the
   Evolution dock changed the viewport's width, which moved the projected
   centroid the overlap check picks at. `Viewport::pickAt` works on the integer
   pixel while the harness's own covering test used the fractional `QPointF`, so
   the two interpolated the depth at slightly different points and disagreed by
   more than the check's 1e-9. The harness now runs its covering test at the same
   integer pixel `pickAt` uses. The engine, the viewport and the picking code are
   unchanged; this was a comparison that was not comparing like with like.

### Notes and limitations recorded, not hidden

- Running several GUI acceptance runs back to back in one shell made the
  phase-03 `--verify` focus checks fail (`viewport mouse focus`, `Ctrl+L console
  focus`, `output preserves typing focus`): those checks need the window to be
  the foreground window, and a previous run's window was still going away. Run on
  its own it passes 24 checks, exit 0, twice in a row. The other seven acceptance
  runs are not focus-sensitive and passed in the batch.
- The history plot has **one point per owner boundary, not one per iteration**.
  A `go 10` is one point; ten Steps are ten. This is the honest consequence of
  D-012: values are published at boundaries, and the plot invents none.
- "Run to convergence" creates two named globals in the engine
  (`gui_converge_previous`, `gui_converge_steps`), which therefore appear in the
  parameter list and in a `dump`. The form shows the exact command before it is
  sent, so this is visible rather than hidden.
- `evolve.jiggle` exposes the toggle only; the one-shot `j` and `longj` jiggle
  commands stay with their coverage row. `evolve.optimize` covers the optimizing
  mode and its bound; `ritz`, `move`, `recalc`, `notch` and `burchard` on that
  inventory row remain for phases 16 and 21.
- Second-order and Hessian work is phase 16 and is deliberately absent from both
  the published `solver` block and the panel.
- The model tree remains a labelled fixture until its own phase.

## Phase 14 - Mesh operations

Refinement, equiangulation, averaging, deletion, dissolve, swaps and the
supported pop families, with whole-model and selection scope as different
commands (D-050). One engine field was added - the optional additive
`mesh_counts` block, plus the `refinement` and `equiangulation` capability keys
(D-049). Protocol v1 stays frozen: no message type, required field, limit or
state semantic changed, and a client that ignores the field behaves exactly as
before.

### Commands

Native Git Bash at the repository root, with the phase-09 toolchains (TDM-GCC
10.3.0 for the engine, Qt 6.8.3 with its MinGW GCC 13.1.0 kit for the GUI,
CMake at `C:/Program Files/CMake/bin`):

```sh
cmake --build build-native --parallel 4      # legacy CLI and isolated engine
cmake --build build-gui --parallel 4         # Qt GUI
cp build-native/bin/evolver-engine.exe build-gui/gui/bin/evolver-engine.exe
export EVOLVERPATH="$PWD/fe;$PWD/doc"

# phase-14 acceptance gate (real window, real NVIDIA GL, real engine)
build-gui/gui/bin/evolver-gui.exe --engine <abs>/build-gui/gui/bin/evolver-engine.exe \
  --directory <repo> --verify-mesh planning/gui/validation/14-native-mesh

# regressions of every earlier acceptance run against this build
build-gui/gui/bin/evolver-gui.exe ... --model <repo>/fe/cube.fe --verify-bridge    planning/gui/validation/14-regress-bridge
build-gui/gui/bin/evolver-gui.exe ... --verify-state     planning/gui/validation/14-regress-state
build-gui/gui/bin/evolver-gui.exe ... --model <repo>/fe/cube.fe --verify-geometry  planning/gui/validation/14-regress-geometry
build-gui/gui/bin/evolver-gui.exe ... --verify-viewport  planning/gui/validation/14-regress-viewport
build-gui/gui/bin/evolver-gui.exe ... --verify-workflow  planning/gui/validation/14-regress-workflow
build-gui/gui/bin/evolver-gui.exe ... --verify-actions   planning/gui/validation/14-regress-actions
build-gui/gui/bin/evolver-gui.exe ... --verify-selection planning/gui/validation/14-regress-selection
build-gui/gui/bin/evolver-gui.exe ... --verify-evolution planning/gui/validation/14-regress-evolution
build-gui/gui/bin/evolver-gui.exe --verify               planning/gui/validation/14-regress-shell

# engine and legacy checks
py -3 gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe
wsl -d Ubuntu -- python3 gui/protocol/test_real_engine.py build-wsl/bin/evolver-engine
ctest --test-dir build-protocol --output-on-failure
wsl -d Ubuntu -- ctest --test-dir build-wsl-protocol --output-on-failure
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
wsl -d Ubuntu -- cmake -DEVOLVER_EXECUTABLE=$PWD/build-wsl/bin/evolver -P scripts/smoke.cmake
printf 'g 10\nr\ng 10\nq\nq\n' | build-native/bin/evolver.exe -x fe/cube.fe
git diff --check
```

### Results

| Check | Result |
| --- | --- |
| Phase-14 acceptance gate, `--verify-mesh` | **PASS**, 102 checks, exit 0. NVIDIA GeForce RTX 4080 SUPER, OpenGL `4.6.0 NVIDIA 591.86`. [checks](validation/14-native-mesh/checks.txt) |
| Real-engine protocol harness, native (one new mesh-counter group) | PASS, 36 groups, exit 0 |
| Real-engine protocol harness, WSL | PASS, the same 36 groups, exit 0 |
| Phase-06 `--verify-bridge` regression | PASS, 48 checks, exit 0 |
| Phase-07 `--verify-state` regression | PASS, 36 checks, exit 0 |
| Phase-08 `--verify-geometry` regression | PASS, 28 checks, exit 0 |
| Phase-09 `--verify-viewport` regression | PASS, 46 checks, exit 0 |
| Phase-10 `--verify-workflow` regression | PASS, 62 checks, exit 0 |
| Phase-11 `--verify-actions` regression | PASS, 70 checks, exit 0 |
| Phase-12 `--verify-selection` regression | PASS, 84 checks, exit 0 |
| Phase-13 `--verify-evolution` regression | PASS, 97 checks, exit 0 |
| Phase-03 `--verify` shell regression | PASS, 24 checks, exit 0 |
| `ctest --test-dir build-protocol` / `build-wsl-protocol` | PASS, 2/2 each |
| Native legacy smoke and `g 10` / `r` / `g 10` on `fe/cube.fe` | PASS, `6 -> 4.90465376266204`, equals the retained baseline |
| WSL legacy build and smoke | PASS, `6 -> 4.90465376266204` |
| `git diff --check` | Clean; only the pre-existing LF/CRLF advisories |

### Measured behaviour

| Property | Measurement |
| --- | --- |
| Scope is two different commands | `mesh.refine` previews `'r'` and carries no generator; `mesh.refine_selected` previews `refine edge[1]` and previews nothing at all without one. Every whole-model action carries zero element generators and every scoped action carries exactly one. |
| Whole-model refinement | `fe/cube.fe` loads as 14/36/24/1 (the datafile's six quadrilaterals are triangulated as it is read) and refines to **50/144/96**. |
| **Orientation and area invariants** | Refining the flat cube changed the published area by **0** and the published body volume by **0** against a 1e-12 threshold - the volume is a signed sum over oriented facets, so a facet that came back reversed would move it. |
| Consistency | The engine's own `check` reported `check_count` **0** after every operation the run performs - whole refine, equiangulate, edge_divide, scoped refine, delete, dissolve, swap, quadratic refine, string refine and the closing `g 5`. |
| **Panel route vs typed route, whole model** | Panel Refine then `g 5` and typed `'r'` then `g 5` both publish **`4.9208850831278861`** with the same counts. **Difference 0, not a tolerance.** |
| **Panel route vs typed route, selection scope** | Panel `refine edge[1]` then `g 5` and the typed `refine edge[1]` then `g 5` both publish **`5.097746270417848`** with the same counts. **Difference 0.** |
| Selection scope really is partial | `refine edge[1]` took the cube from 36 edges to **39**, not to the 144 a whole-model refinement gives. |
| Selection refresh after a topology change | The scoped refinement dropped the selection with "the element it named was replaced: its storage slot now holds a different element"; the deletion dropped it with "its storage slot was freed". Neither was retargeted. |
| A scoped operation with no selection | The button is disabled and says why, `runMeshAction` returns false, History does not grow, no element count changes, and the console says it was not sent. The whole-model buttons stay enabled throughout. |
| Deletion and dissolve differ as documented | `delete edge[1]` took edges 36 -> 33 and facets 24 -> 22, removing the facets on the edge; `dissolve facet[1]` took facets 24 -> 23 and left **every** edge (36) in place. |
| Operations that change no count | Equiangulation and `edgeswap edge[1]` left vertices, edges and facets exactly as they were; `edgeswaps` published **1** for the swap, which is the only published evidence it happened. |
| Counters equal the interpreter's own variables | `mesh_counts.edge_refines`, `equiangulations` and `edge_deletes` equal `edge_refine_count`, `equi_count` and `edge_delete_count` printed by the interpreter itself, on both platforms. `edge_divide 0.3` on the refined cube gave edges 144 -> 504 and `edge_refines` **120**. |
| Reading is not an operation | Two consecutive `query_state` answers carry identical `mesh_counts` and the same `state_revision`. |
| Model order and representation | `quadratic` then the same Refine button kept `model_type` quadratic and grew the mesh to 194 vertices over 96 facets, consistency 0. On a string model (`fe/slidestr.fe`) the engine publishes `equiangulation` false, the panel's Equiangulate button is disabled and names the key, and Refine still works. |

### Defects and limitations this gate found, recorded not hidden

1. **The `r` letter keeps no counter.** `src/command.c` case `'r'` calls
   `refine()` and touches none of the `web` counters, so a whole-model
   refinement moves no `mesh_counts` value. The first run asserted the counter
   had moved and failed. The engine is right and the assumption was wrong: the
   panel reports a whole-model refinement from the element counts, and the
   retained check now asserts that **no counter is invented for it**.
2. **The cube is 14/36/24, not 8/12/6.** The datafile lists six quadrilateral
   faces, which are triangulated as it is read. The first run asserted the
   file's own numbers and failed against real published state.
3. **A pre-existing counter defect in the interactive `l` letter, not fixed.**
   `src/command.c` case `'l'` zeroes `web.equi_count` where it means
   `web.edge_refine_count`, so the interactive long-edge subdivide can carry a
   stale refine counter and clear an equiangulation one. The GUI never reaches
   that path - it sends `edge_divide x`, which `evalmore.c` `EDGEDIVIDE_`
   assigns directly - so the published numbers this phase relies on are
   unaffected. Recorded for a future engine task rather than repaired inside a
   GUI phase.
4. **A counter can be stale rather than zero.** An operation whose element
   generator matches nothing runs on no element, so it zeroes nothing and the
   previous value stands. This is the engine's own semantics; it is documented
   in `protocol.md`, and it is why the panel reports an operation as the
   difference between two snapshots rather than as a counter value.
5. **Equiangulation reported 0 on the refined cube.** That is correct - the
   refined cube is already equiangular - and it is shown as 0 rather than
   hidden.

### Deliberately out of scope

`merge_edge`, `merge_facet`, `rebody`, `reverse_orientation`, `notch`, the
skinny-triangle `K` subdivide and the `w` triangle weeding by prompt keep their
inventory rows for phase 21. Second-order and Hessian work is phase 16;
parameters, bodies and constraints are phase 15. The model tree stays a
labelled fixture.

## Phase 15 - Parameters, bodies and constraints

Structured parameter and body editors, volume and pressure controls, and
constraint and boundary inspection and assignment, with the two distinctions
the panel exists to keep visible: applied against pending, and runtime against
source (D-052). Two engine additions, both optional and additive - the
`constraints` and `boundaries` declaration lists with their counts, and the
`constraints`, `boundaries` and `parameters` capability keys, plus
`boundary_parameters` on a vertex entry (D-051). Protocol v1 stays frozen.

### Commands

Native Git Bash at the repository root, with the phase-09 toolchains (TDM-GCC
10.3.0 for the engine, Qt 6.8.3 with its MinGW GCC 13.1.0 kit for the GUI,
CMake at `C:/Program Files/CMake/bin`):

```sh
cmake --build build-native --parallel 4      # legacy CLI and isolated engine
cmake --build build-gui --parallel 4         # Qt GUI
cp build-native/bin/evolver-engine.exe build-gui/gui/bin/evolver-engine.exe
export EVOLVERPATH="$PWD/fe;$PWD/doc"

# phase-15 acceptance gate (real window, real NVIDIA GL, real engine)
build-gui/gui/bin/evolver-gui.exe --engine <abs>/build-gui/gui/bin/evolver-engine.exe \
  --directory <repo> --verify-model planning/gui/validation/15-native-model

# regressions of every earlier acceptance run against this build
build-gui/gui/bin/evolver-gui.exe ... --model <repo>/fe/cube.fe --verify-bridge    planning/gui/validation/15-regress-bridge
build-gui/gui/bin/evolver-gui.exe ... --verify-state     planning/gui/validation/15-regress-state
build-gui/gui/bin/evolver-gui.exe ... --model <repo>/fe/cube.fe --verify-geometry  planning/gui/validation/15-regress-geometry
build-gui/gui/bin/evolver-gui.exe ... --verify-viewport  planning/gui/validation/15-regress-viewport
build-gui/gui/bin/evolver-gui.exe ... --verify-workflow  planning/gui/validation/15-regress-workflow
build-gui/gui/bin/evolver-gui.exe ... --verify-actions   planning/gui/validation/15-regress-actions
build-gui/gui/bin/evolver-gui.exe ... --verify-selection planning/gui/validation/15-regress-selection
build-gui/gui/bin/evolver-gui.exe ... --verify-evolution planning/gui/validation/15-regress-evolution
build-gui/gui/bin/evolver-gui.exe ... --verify-mesh      planning/gui/validation/15-regress-mesh
build-gui/gui/bin/evolver-gui.exe --verify               planning/gui/validation/15-regress-shell

# engine and legacy checks
py -3 gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe
wsl -d Ubuntu -- python3 gui/protocol/test_real_engine.py build-wsl/bin/evolver-engine
ctest --test-dir build-protocol --output-on-failure
wsl -d Ubuntu -- ctest --test-dir build-wsl-protocol --output-on-failure
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
wsl -d Ubuntu -- cmake -DEVOLVER_EXECUTABLE=$PWD/build-wsl/bin/evolver -P scripts/smoke.cmake
git diff --check
```

### Results

| Check | Result |
| --- | --- |
| Phase-15 acceptance gate, `--verify-model` | **PASS**, 100 checks, exit 0. NVIDIA GeForce RTX 4080 SUPER, OpenGL `4.6.0 NVIDIA 591.86`. [checks](validation/15-native-model/checks.txt) |
| Real-engine protocol harness, native (two new declaration groups) | PASS, 38 groups, exit 0 |
| Real-engine protocol harness, WSL | PASS, the same 38 groups, exit 0 |
| Phase-06 `--verify-bridge` regression | PASS, 48 checks, exit 0 |
| Phase-07 `--verify-state` regression | PASS, 36 checks, exit 0 |
| Phase-08 `--verify-geometry` regression | PASS, 28 checks, exit 0 |
| Phase-09 `--verify-viewport` regression | PASS, 46 checks, exit 0 |
| Phase-10 `--verify-workflow` regression | PASS, 62 checks, exit 0 |
| Phase-11 `--verify-actions` regression | PASS, 70 checks, exit 0 |
| Phase-12 `--verify-selection` regression | PASS, 84 checks, exit 0 |
| Phase-13 `--verify-evolution` regression | PASS, 97 checks, exit 0 |
| Phase-14 `--verify-mesh` regression | PASS, 101 checks, exit 0 |
| Phase-03 `--verify` shell regression | PASS, 24 checks, exit 0 |
| `ctest --test-dir build-protocol` / `build-wsl-protocol` | PASS, 2/2 each |
| Native legacy smoke | PASS, `6 -> 4.90465376266204`, equals the retained baseline |
| WSL legacy build and smoke | PASS, `6 -> 4.90465376266204` |
| `git diff --check` | Clean; only the pre-existing LF/CRLF advisories |

### Measured behaviour

| Property | Measurement |
| --- | --- |
| **Panel route vs typed route** | `fe/mound.fe`, target volume 1 -> 2 then `g 40`: the panel route (`set body[1] target 2` from the Bodies editor) and the typed route both publish **`6.4062141665285486`**. **Difference 0, not a tolerance.** |
| A no-op edit sends nothing | Committing the published value of `angle`, of body 1's target, and of a boundary parameter each added **0** history rows and printed "No change ... no command sent". No REAL passed through a display float. |
| Parameter edits are commands | The panel sent `angle := 60`, History recorded it, and the engine published `60`; the typed `angle := 90` moved the same parameter back. |
| Volume constraint converges | With the target moved to 2, the published volume went 1 -> 2 with an error below 1e-6 after `g 40`; the residual shown is the published volume minus the published target (`-1` before iterating). |
| **The engine's pressure rule** | `set body[1] pressure 1` left `prescribed_pressure` true and `fixed_volume` **false** - the engine unfixes the volume, as doc/commands.htm says. The panel states the rule before it is used, then reports the new mode from the published flags and disables the target field with the reason. |
| **Fixed vertices really are fixed** | A vertex fixed from the panel published the identical coordinate strings `0,0,1` before and after `g 20` - equality of the published decimal strings, not a tolerance. Unfixed, the same vertex moved under the same command. |
| Constraint membership and projection | The panel's `set vertex[k] constraint 1` put the vertex on constraint 1 and projected it onto the plane: published `z` below 1e-12 in magnitude. `unset` removed it and the element published no constraint list. |
| **Parametric boundaries** | `fe/cat.fe` publishes both boundaries with their coordinate functions as source text (`RMAX*cos(P1)`, `RMAX*sin(P1)`, `ZMAX`). Setting `vertex[1].p1 := 0.5` moved the vertex to `1.32417, 0.723395, 1`, equal to `RMAX*cos(0.5)`, `RMAX*sin(0.5)`, `ZMAX` within **1e-12 relative**. |
| The declaration is the engine's own | The published constraint formula for `fe/mound.fe` is `z`, and the same text appears in the transcript of `list constraint 1`. |
| Capability enablement | `fe/mound.fe` publishes `constraints` true and `boundaries` false; `fe/cat.fe` publishes the reverse and `body_volumes` false; `fe/cube.fe` publishes no constraints at all. The constraint controls are disabled and name the capability key; the Bodies group says a model has no bodies rather than showing an empty editor. |
| Two different refusals, kept apart | On `fe/cat.fe` the panel refuses a constraint assignment itself, naming the published capability key, and History does not grow. The same command typed by hand reaches the engine, which answers `ERROR 1212: Illegal constraint number: 1`; History records that one as an **error**, not a success. Neither left the element on a constraint. |
| A scoped assignment with nothing selected | The button is disabled, `runModelAction` returns false, History does not grow, and the panel says why instead of widening the command. |
| Reading is not an operation | Two consecutive `query_state` answers carry identical `constraints` and `boundaries` and the same `state_revision`. |

### Defects this gate found and repaired

1. **A panel that rebuilt itself from its own signal handler crashed.** The
   first run segfaulted the moment a parameter field was committed: the field
   called `renderModel()`, which deletes and recreates every field in the
   panel, from inside its own `returnPressed` handler, so the widget was
   destroyed while that handler was still running. Every control now asks for
   the rebuild on the next turn of the event loop. Found by the real run; no
   mock would have found it.
2. **The harness compared a whole `counts` object for equality.** Adding
   `constraints` and `boundaries` to `counts` broke two assertions in
   `gui/protocol/test_real_engine.py`. The engine is right and the assertion
   was wrong: `counts` has fixed *required* keys, not a closed set, and the v1
   envelope rule has always allowed an additive field. Both assertions now
   check the required keys by value. Recorded in D-051.
3. **Two acceptance checks sampled an asynchronous channel instantly.** The
   phase-08 geometry regression failed on "the recoverable error reached the
   transcript" and "its output reached the transcript": both read
   `stderrBytes` / `stdoutBytes` the instant the engine reached its boundary,
   while stdout and stderr arrive on their own read notifications. The extra
   rendering this phase adds to every snapshot changed the timing enough to
   expose it. Both now wait for the bytes with the same bounded wait every
   neighbouring check already used; the assertion is unchanged.
4. **The first version of one check claimed more than it proved.** It asserted
   the engine refuses a constraint on an element already on a boundary, but
   ran on `fe/cat.fe`, which declares no constraint - so the refusal it
   actually got was "Illegal constraint number". The check now states what it
   proves, and the unexercised rule is recorded below rather than asserted.

### Not exercised, recorded not hidden

- **A constraint set on an element already on a boundary.** `evalmore.c`
  refuses it (error 4111), but no shipped datafile in `fe/` declares both a
  constraint and a parametric boundary, so the path has no real-model fixture.
  Authoring one is model-construction work, not a GUI phase.
- **String parameters.** `model.parameter_text` exists and quotes its text as
  an Evolver string literal, but no sample model in this run declares a string
  parameter, so only the real-parameter path was exercised.
- **Global constraints.** `set constraint n global` and its `unset` are
  registry entries with previews and are enabled by the same capability, but
  the acceptance run does not change a constraint's global flag on a real
  model; the published `global` attribute is only read.
- **Boundary assignment to an element not already on one.** `model.boundary_set`
  is exercised through its preview and its refusals; the run edits the boundary
  parameters of a vertex already on a boundary rather than moving an element
  onto one, because on `fe/cat.fe` every boundary element is already placed.

### Deliberately out of scope

Declaring a constraint, boundary, parameter or named quantity is datafile
source and belongs to the visual-authoring sessions (V07), not here. Named
quantities, method instances and second-order/Hessian work are phase 16. The
model tree stays a labelled fixture.
# Phase-18 prerequisite audit - phase 17 not passed

Date: 2026-09-19. Result: **BLOCKED; phase 18 was not started**.

The required phase-17 evidence is absent. `planning/gui/STATUS.md` and
`planning/gui/sessions/16.md` both say phase 17 has not started; the phase-17
card contained only its objective, and `planning/gui/validation/` contained no
`17-*` artifacts. Source inspection also found substantive missing work:

- phase-17 rows in `gui/commands/coverage.csv` remain `planned`;
- `gui/actions.cpp` contains `display.auto` but no registry entries for the
  phase-17 display families;
- `gui/snapshot.cpp` decodes facet `backColor`, while `gui/viewport.cpp` does
  not consume it and has no label/clip/slice control implementation;
- `gui/main.cpp` has no `--verify-display` route.

Read-only audit commands run from the repository root:

```powershell
git status --short --branch
rg -n "Phase 17|phase 17|Session 17|Next task" planning/gui/STATUS.md planning/gui/DECISIONS.md planning/gui/validation.md planning/gui/sessions/16.md planning/gui/sessions/17.md
Get-ChildItem planning/gui/validation -Name | Where-Object { $_ -like '17*' -or $_ -like '18*' }
rg -n "clip|slice|period|transform|color|label|projection|higher" gui/viewport.cpp gui/viewport.h gui/actions.cpp gui/shell.cpp gui/commands/coverage.csv planning/gui/protocol.md
rg -n "backcolor|backColor|label|clip_view|slice_view|transform_depth|show_trans" gui --glob '!commands/coverage.csv'
rg -n 'make\("display\.|"display\.' gui/actions.cpp
rg -n "verify-analysis|verify-model|verify-mesh|verify-display" gui/main.cpp gui/CMakeLists.txt
```

No build, smoke, numerical or graphics check was represented as passing: this
was a prerequisite audit and made no executable change. The exact next task is
the bounded phase-17 continuation in `sessions/17.md`. Its own real native
Qt/engine/GPU gate must pass before phase 18 can begin.

## Card 21af - Command files and session logs (2026-10-02)

Background: phases 18, 19 and V13/D-076 read before implementation. Gate
`--verify-session-files` passes 70/70 in the real off-desktop window, with a
second engine and fresh CLI replay. Evidence:
[21af-native/summary.txt](validation/21af-native/summary.txt),
[checks.txt](validation/21af-session-files/checks.txt).

```powershell
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
cmake --build build-21-gui --parallel 2
cmake --build build-v14-native --parallel 2
# Start-Process, off the desktop, with these application arguments:
# -qwindowgeometry 1400x900+-4000+-4000 --engine bin/evolver-engine.exe
# --model fe/cube.fe --directory . --verify-session-files planning/gui/validation/21af-session-files
planning/gui/validation/regressions.ps1 -Out build-21-gui/21af-regressions -Summary planning/gui/validation/21af-native/regressions.txt
planning/gui/validation/regressions.ps1 -Routes acceptance -Out build-21-gui/21af-isolated -Parallel 1 -Retry 0 -Summary planning/gui/validation/21af-native/acceptance-retry.txt
py -3 planning/gui/validation/V14-coverage.py --tally planning/gui/validation/21ab3-acceptance/source-only-tally.csv
py -3 planning/gui/validation/V01-check-contracts.py
py -3 gui/protocol/test_real_engine.py bin/evolver-engine.exe
ctest --test-dir build-protocol --output-on-failure
cmake -P scripts/smoke.cmake
git diff --check
```

62 earlier/current routes have no unresolved failure. The full-run acceptance
retry missed at 106.2 ms; the further isolated run passed at 88.8 ms (47/47).
The initial failure and final result are retained in compact summaries.
Roundtrip remains KNOWN (11 CRLF checks). V01 1289/1289, coverage 154/196
operational and 80/80 visual, protocol harness 43 groups, CTest 2/2, native
smoke and diff check pass. permload is a measured unavailable component with
published reason (3364 in bridge and CLI), rather than an exclusion.

## Card 21ag - External programs and Geomview output (2026-10-02)

Background: phase 19 and GUI_PLAN.md section 5 read first, plus CLAUDE.md's
graphics/bridge architecture and src/AGENTS.md. The real off-desktop window
gate passes 50/50 against the native isolated engine and a second typed engine.
The first hidden-window invocation failed the exposure check (49/50); it does
not count and is retained in 21ag-native/hidden-window-checks.txt. The exposed
invocation, with the geometry below and WindowStyle Normal, passes all checks.

```powershell
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
cmake --build build-v14-native --parallel 2
cmake --build build-21-gui --parallel 2
# Start-Process -WindowStyle Normal, off the desktop, with arguments:
# -qwindowgeometry 1400x900+-4000+-4000 --engine bin/evolver-engine.exe
# --model fe/cube.fe --directory . --verify-external-io planning/gui/validation/21ag-external-io
planning/gui/validation/regressions.ps1 -Out build-21-gui/21ag-regressions -Summary planning/gui/validation/21ag-native/regressions.txt
py -3 planning/gui/validation/V14-coverage.py --tally planning/gui/validation/21ab3-acceptance/source-only-tally.csv
py -3 planning/gui/validation/V01-check-contracts.py
py -3 gui/protocol/test_real_engine.py bin/evolver-engine.exe
ctest --test-dir build-protocol --output-on-failure
cmake -P scripts/smoke.cmake
git diff --check
```

Evidence: [gate](validation/21ag-external-io/checks.txt),
[summary](validation/21ag-native/summary.txt). Confirmation No dispatches nothing;
Yes sends the exact quoted source and records it in History. Both engines
produce identical stdout/status lines and stderr for process statuses 0 and 7.
Counts and energy are unchanged. All P transports and gv_binary have named
unavailable controls and existing manual links; typed P starts 8/A/C refuse
2076. No exclusion is taken. Actual engine status/capabilities persist at
NO_MODEL and reloading leaves the session usable. Coverage is 157/196
operational, 80/80 visual. V01 passes 1286/1286, real-engine harness 44 groups,
CTest 2/2, smoke 6 -> 4.90465376266204. Initial compiler preview-call errors and
schema fixture type mismatch were repaired before these passing runs.

The 63-route regression leaves one unresolved failure: the earlier acceptance
performance target, 46/47 at 150.0 ms on the full-run retry. Final-build isolated
runs measure 114.8 ms and 110.9 ms, also 46/47. These are retained in
[regressions.txt](validation/21ag-native/regressions.txt),
[final-routes.txt](validation/21ag-native/final-routes.txt), and
[acceptance-retry.txt](validation/21ag-native/acceptance-retry.txt).
The final-build file-command route passes 41/41 and this card's gate passes
50/50; its evidence replaces the earlier gate directory. The internal-variable
CLI timeout passes on retry; roundtrip remains KNOWN (11 CRLF checks).
21ag's implementation is delivered, but its full gate remains open pending
acceptance timing. No cause is assigned and no broad authoring rewrite is taken.
Stopped before 21ah. Isolated checks use regressions.ps1 with -Parallel 1 -Retry 0.


## 21ag timing follow-up - 2026-10-02 (D-106)

Read the background cards before editing: phase 19, V14, 21ab through 21ab3,
21c, GUI_PLAN section 6 and CLAUDE architecture. Build commands used the
existing native Release caches. Final GUI gate commands:

```powershell
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
$env:EVOLVERPATH="$PWD\fe;$PWD\doc"
cmake --build build-21-gui --parallel 2
cmake --build build-v14-native --parallel 2
# Acceptance: Start-Process -WindowStyle Minimized, arguments:
# --engine bin/evolver-engine.exe --model fe/cube.fe --directory .
# --verify-acceptance planning/gui/validation/21ag-timing-acceptance-final
# External I/O: Start-Process -WindowStyle Normal, arguments:
# -qwindowgeometry 1400x900+-4000+-4000 --engine bin/evolver-engine.exe
# --model fe/cube.fe --directory .
# --verify-external-io planning/gui/validation/21ag-timing-external-io-final
planning/gui/validation/regressions.ps1 -Out build-21-gui/21ag-timing-final-regressions -Summary planning/gui/validation/21ag-timing-native/regressions.txt
planning/gui/validation/regressions.ps1 -Routes source -Out build-21-gui/21agt -Parallel 1 -Retry 0 -Summary planning/gui/validation/21ag-timing-native/source-short-path.txt
py -3 planning/gui/validation/V14-coverage.py --tally planning/gui/validation/21ag-timing-acceptance-final/source-only-tally.csv
py -3 planning/gui/validation/V01-check-contracts.py
py -3 gui/protocol/test_real_engine.py bin/evolver-engine.exe
ctest --test-dir build-protocol --output-on-failure
cmake -P scripts/smoke.cmake
git diff --check
```

Final [acceptance](validation/21ag-timing-acceptance-final/checks.txt) **48/48**,
kept-text gesture **94.5 ms**; same production importer isolated runs
**96.0 / 88.0 / 88.7 ms**, 48/48 each. Final exposed
[external-I/O gate](validation/21ag-timing-external-io-final/checks.txt) **50/50**.
Full re-import, validation and model equality remain on each commit; exact
source/token links, Undo/Redo, tab-led LF/CRLF continuation ownership and
invalid numeric-looking expression refusal pass. Source-only tally is empty.

[Regressions](validation/21ag-timing-native/regressions.txt) retain two FAILs:
acceptance's retry **102.1 ms** (first concurrent run **104.4 ms**) and source
**25/27** with the long directory. Final separate acceptance above passes;
short-directory source is **27/27**. Roundtrip's extra transient failure
passed on retry, leaving the 11 known CRLF failures. All other routes pass.
Earlier failures and the hidden exposure check are retained in the
[summary](validation/21ag-timing-native/summary.txt); raw intermediate and
regression evidence remains untracked under build-21-gui. GUI/native builds,
V01 **1286/1286**, current-tally coverage, protocol harness **44 groups**,
CTest **2/2**, native smoke **6 -> 4.90465376266204** and diff checks pass.
No WSL rerun; importer-only change, engine/parser/protocol unchanged.
Coverage stays operational **157/196**, visual **80/80**. 21ag is closed;
phase 21/release remain open, next 21ah. Stopped here.

## Card 21ah1 - Positioned text and colorfile (2026-10-03, D-108)

The exposed off-desktop [real-window gate](validation/21ah1-display-text/checks.txt)
passes **82/82** on Qt 6.8.3 / MinGW 13.1 / NVIDIA RTX 4080 SUPER, OpenGL
4.6.0 NVIDIA 591.86, against the real isolated engine and an independent typed
engine. Registry forms add multiline captions at lower-left window coordinates
and delete published IDs; each has an exact preview and reachable manual anchor.
Engine IDs, exact strings/REAL coordinates, primitive counts and SHA-256 agree.
Actual pixels prove caption placement, camera independence and removal. Invalid
IDs recover with 7543, valid unused IDs are no-ops, and completed text mutations
survive recovery. Whole-entry budget omission is explicit. Reload/NO_MODEL clear
the entries; an open delete form refuses an ID reused by a new model generation.
Two red/green colormap resources give identical indexed primitive bytes. The
filename is published but the palette is absent; the named colorfile control
displays its measured unavailable reason. No client palette or annotation store
is added. Energy stays exactly **6 -> 6**, topology unchanged. Qt font
rasterization is a rendering approximation.

The [initial gate](validation/21ah1-native/initial-gate-checks.txt) retains four
failures: hidden launch, a pixel crop including rotated geometry, and topology
comparison including caption-ID variables. Final checks expose the window,
crop outside the surface and compare the five topology counts. The first
65-route batch also retains a display preview failure: the new file picker's
default is empty. Its test now chooses a real map fixture and retains the
assertion for every action; final display passes **74/74**.

The [final 65-route batch](validation/21ah1-native/regressions-final.txt) retains
acceptance's **111.2 ms** isolated off-desktop retry (**125.4 ms** concurrently).
The final build's dedicated minimized [acceptance](validation/21ah1-native/acceptance-final-build-checks.txt)
passes **48/48 at 87.5 ms**, with unchanged code and threshold. All other routes
pass or retain roundtrip's 11 known CRLF checks; source is **27/27** in the
short evidence directory. Failures, earlier passes and commands remain in the
[summary](validation/21ah1-native/summary.txt).

Native GUI/CLI/engine builds, V01 **1290/1290**, current-tally V14 (empty
source-only tally), real-engine protocol **45 groups**, CTest **2/2**, native
CLI smoke **6 -> 4.90465376266204** and diff checks pass. Optional additive v1
state fields only; no parser, required-field, encoding or limit change. No WSL
check was run. Operational coverage is **159/196**, visual **80/80**. Parent
21ah, phase 21 and release remain open; next **21ah2**. Stopped here.

## 21ah2 and 21ai - Backend arrays and camera commands (2026-10-03)

The user authorized the next two continuations, 21ah2 then 21ai. Background
phases 09/17, 21ag and the display-entry record were read first. Parent 21ah
is now closed. Phase 21 and full release remain open; stopped before 21aj.

The final exposed off-desktop [backend gate](validation/21ah2-display-backend/checks.txt)
passes **67/67** against the real engine and an independent typed engine on the
NVIDIA RTX 4080 SUPER, GL 4.6.0 NVIDIA 591.86. Native close commands are measured
no-ops with published unavailable reasons. Parity is unavailable (2381 reads,
2380 indexed writes); the registered integer color array accepts indexed
writes despite READONLY/manual text. The form checks current allocation and
session/generation; stale gestures cannot mutate a fresh model. Actual oriented
primitive colors change while energy stays exactly **6 -> 6** and topology
stays unchanged. Period/color values equal independent interpreter reads
exactly. Complete period matrices are read-only controls with explicit budget
omissions. Reload, invalid indexes, recovery and NO_MODEL pass. See the
[summary and retained initial failures](validation/21ah2-native/summary.txt).

The final exposed off-desktop [camera gate](validation/21ai-camera-commands/checks.txt)
passes **180/180**. Every graphics spelling matches the independent engine's
typed graphics-prompt matrix, maximum difference **0** against **1e-12**.
Current owner view publication works without redisplay and preserves local
previews. Graphics navigation leaves energy exactly **6 -> 6**, topology
unchanged. Separately labeled surface isolation zoom/Z deletes the same
geometry in both engines and yields energy **1.5**, equal digit for digit;
invalid vertex/radius recover without further topology changes. Manuals,
reload and NO_MODEL pass. No parser/renderer/ownership/required-v1 change.

The [first 67-route batch](validation/21ai-native/regressions.txt) retains three
failures: a workspace assertion superseded by current owner view, a shell
placement assertion incompatible with intentional off-desktop exposure, and
internals' CLI timeout at memory_used. The assertions now test current camera
confirmation and full frame size at actual DPI. Internals passes **18/18**
isolated and in the [second batch](validation/21ai-native/regressions-final.txt).
That batch has one failure: a printable octal arrow source is not interpreted
by the legacy string reducer. The correction sends real native control bytes,
displayed in hex by the form. The final [affected-route run](validation/21ai-native/affected-routes-final.txt)
passes all **10 routes**; the camera gate has all zero differences. Other
earlier routes pass or retain roundtrip's 11 known CRLF checks. Display-text's
transient exit -1073740940 after 82/82 checks and passing isolated retry are
retained; its cause is unassigned. No failed run is reclassified as passing.

Final acceptance is **48/48 at 63.0 ms**, unchanged code/100 ms target, with an
empty source-only tally. Builds, V01 **1287/1287**, current-tally V14, protocol
**46 groups**, CTest **2/2**, native CLI smoke **6 -> 4.90465376266204** and diff
checks pass. WSL was not repeated. Operational coverage is **162/196**, visual
authoring **80/80**. [Full summary and commands](validation/21ai-native/summary.txt).

## Phase 21aj - Jiggle controls (2026-10-03)

[Session result](sessions/21aj.md), D-111. The one-family bound closes jiggle;
gravity and optimization/motion remain on 21aj1 and 21aj2.
The real Qt/NVIDIA, exposed off-desktop [gate](validation/21aj-jiggle/checks.txt)
passes 135/135. At p1, explicit/default/random one-shot and per-iteration
perturbations match an independent typed engine and fresh CLI replay on cube
and mound. Printed energies and every coordinate/fixed flag are exactly equal,
and published body values/residuals and topology agree. No engine numerical
change or new protocol field. Longj intentionally does not recalculate energy.
The first 117/135 run is retained in
[initial-gate-checks.txt](validation/21aj-native/initial-gate-checks.txt):
report redirection needed >>>, and NO_MODEL needed its file-name boundary.
The passing gate requires nonempty reports.

[Summary](validation/21aj-native/summary.txt) records final builds, regression
routes, V01, current-tally V14, protocol, CTest, smoke and diff checks, including
all remaining failures. Coverage is operational 163/196 and visual 80/80.

## Continuation 21aj1 - Gravity (2026-10-03)

Decision D-112. The [real-window gate](validation/21aj1-gravity/checks.txt)
passes 272/272 on the NVIDIA GPU, exposed off desktop, using two isolated p1
engines and a fresh p1 CLI. All 26 nonempty reports match digit for digit:
energy, gravity flag/constant, coordinates and fixed flags. Body/residual and
count snapshots also match exactly. Both fixtures receive nonzero body density.
Cube energy 6.5 -> 5.3555927118824469; mound 5.5 -> 4.2523044429764791 at
constant 0.75 after the assignment/evolution sample. Fixed-body volumes are
0.99999896489417794 and 0.99999958222926377, residuals -1.03510582206e-6
and -4.1777073623e-7. These are exact route equality checks, with no numerical
tolerance; no solver changed and these are not convergence targets.

Four production dock/menu forms cover constant with explicit recalc, on/off,
prompted built-in G and direct gravity_constant assignment. They show exact
commands/replies and reachable local manuals. The previous `set gravity value`
fails 2532; assignment plus recalc matches typed G value. Quoted G with an
argument silently ignores the argument, so prompted quoted G is the built-in
route. Direct assignment retains stale energy; on/off preserves the constant.
Tests cover blank/negative/zero, expressions, redefined G, invalid reply limits,
recovery, inert refresh, NO_MODEL, simplex capability refusal and reopening.

The first run's 253/268 result is retained in
[initial checks](validation/21aj1-native/initial-gate-checks.txt). It found the
invalid pre-existing setter; harness CRLF suffix checks and wrong `::=`
redefinition spelling were also corrected. The final gate additionally
requires no engine ERROR in any parity route and verifies G is truly redefined.
Builds and all validation outcomes are in the
[summary](validation/21aj1-native/summary.txt). Operational coverage 164/196,
visual authoring 80/80. Parent 21aj remains open; next 21aj2; stop here.

### 21aj2 - Optimization and explicit motion (2026-10-03, D-113)

Real off-desktop Qt/NVIDIA gate: **230/230**, with two p1 engines and a fresh
p1 CLI replay. Cube/mound energy, scale, bound and coordinates agree digit
for digit in 22 nonempty reports; published bodies/residuals and topology
match exactly. Controls exercise optimize/optimise, move, recalc after stale
coordinate edits, pause/continue/break, Burchard's restored modes, seeded
Ritz and topology-changing notch. Recovery, invalid input/overflow, inert
refresh, NO_MODEL and simplex capability refusal pass.

Evidence: [gate](validation/21aj2-optimization/checks.txt), paired reports,
state snapshots, replay and screenshot; [checks summary](validation/21aj2-native/summary.txt).
Operational 165/196, visual authoring 80/80. Parent 21aj closed; next 21ak.

### 21ak - Automatic topology settings (2026-10-03, D-114)

Exposed off-desktop Qt/NVIDIA real-engine gate **275/275**. Two p1 engines
and fresh p1 CLI replay match all 16 nonempty energy/scale/bound/cutoff and
coordinate/fixed-flag reports exactly; published bodies, counts and settings
also match. No tolerance is used. On cube ordinary auto evolution yields
energy 5.9985680417777854, volume 0.99999999999995981; on mound it yields
4.9990592504246658, volume 0.99999999999998068. These residuals are about
-4.02e-14 and -1.93e-14 against target 1, with exact route equality rather
than convergence claims. Engine consistency counts after ordinary and quartic
runs are zero. Cutoff 0.3 gives actual bisections; flag and expression forms,
refinement halving, unknown state, recovery, NO_MODEL and reopening pass.

The first gate (234/239) found invalid manual setter syntax (1414), invalid
harness scale syntax and the NO_MODEL wait. The real setter `autochop := value`
preserves the flag; the manual is corrected, with no parser/solver changes.
Retained failures, builds and full regression outcomes are in the
[summary](validation/21ak-native/summary.txt). Evidence: [gate](validation/21ak-topology-settings/checks.txt),
paired reports, owner snapshots, consistency reports, replay and screenshot.
Operational 166/196; visual 80/80. Parent remains open; next 21ak1; stop here.

Final validation: 71-route batch, zero unexpected failures; internals 18/18
on isolated retry after the retained 17/18 first run, roundtrip 11 known CRLF
checks. Acceptance 48/48 at 89.7 ms; V01 1292/1292, current-tally V14,
protocol 47 groups, CTest 2/2, native smoke, local links and diff checks pass.

## Phase 21ak1 - Remaining topology toggles

D-115 closes `toggle.topology` and parent 21ak. Nine named registry forms and
Evolution dock controls expose exact previews, local manuals and owner flags,
including engine-owned coupled pop settings. Optional absence is unknown;
NO_MODEL refuses commands and refresh sends nothing. No parser or algorithm edits.

Real off-desktop Qt/NVIDIA GPU gate: **770/770**, 42 nonempty cube/mound/octa
reports exactly equal across two p1 engines and fresh p1 CLI replay, including
all coordinates/fixed flags, energy, scale and cutoff. Published volumes/residuals,
counts and settings also match. Both octa configurations actually pop the central
vertex and evolve five steps; energy 23.972175293501806, check_count zero.
Initial flag gate 674/674 is retained, along with the Windows executable-lock
rebuild failure and corrected successful build. Full checks and commands:
[summary](validation/21ak1-native/summary.txt); [gate](validation/21ak1-topology-toggles/checks.txt).
Operational 167/196, visual 80/80. Next 21al; stopped before implementing it.
The 72-route batch has zero unexpected failures; roundtrip retains 11 known
CRLF checks. Acceptance 48/48 at 81.2 ms, V01 1291/1291, current-tally V14,
protocol 47 groups, CTest 2/2, native smoke, links and diff checks pass.
## Phase 21al - Torus duplication period

The Mesh form now supplies a validated one-based period through the existing
matched prompt plan, previews built-in `'y'` and its reply, and refuses an index
outside the published dimension. Real off-desktop NVIDIA gate **137/137**:
all three twointor periods and the 2D 100grain second period match an independent
p1 engine and fresh CLI on exact energy and complete element lists. Refined
duplicates evolve with changed energy, viewport updates and zero connectivity
counts. Operational **168/196**, visual **80/80**. Parent 21al stays open for
21al1 and 21al2; no engine/parser/protocol change. Full validation and retained
failures: [summary](validation/21al-native/summary.txt);
[gate](validation/21al-torus-duplicate/checks.txt). Stopped before 21al1.
The 73-route batch retains internals 17/18 after repeated CLI memory_used
timeouts; earlier-route validation remains incomplete. V01/V14, protocol,
CTest, smoke and the new-family links/diff checks pass.

## 21al1 - Selection merge, rebody and orientation

The [real exposed off-desktop gate](validation/21al1-merge-rebody/checks.txt)
passes 185/185 on NVIDIA, with exact independent p1 engine and fresh CLI
energy/complete-list parity for all five named operations. Actual merges,
orientation changes, foam display, disconnected body splitting, zero engine
consistency counts and captured-identity refusals are demonstrated.
Operational coverage 169/196; visual 80/80. Numerical details, builds,
regressions and retained initial/interrupted failures are in the
[summary](validation/21al1-native/summary.txt). Parent 21al remains open for
21al2. No engine, topology, parser or protocol change; stop before 21al2.

## 21al2 - Guided delete and dissolve predicates

The [real exposed off-desktop gate](validation/21al2-delete-dissolve/checks.txt)
passes 156/156 on NVIDIA. Guided whole-model and captured-selection delete and
dissolve forms match an independent p1 engine and fresh CLI on exact energy
and complete lists, including empty matches, with zero consistency counts and
stale-capture refusals. Operational 170/196; visual 80/80. Parent 21al closes.
Retained actions schema failure, fix and reruns:
[summary](validation/21al2-native/summary.txt). Stop before 21am.

## 21am - Model order spellings and the M prompt

The [real exposed off-desktop gate](validation/21am-model-order/checks.txt)
passes 329/329 on NVIDIA. Linear, quadratic, Lagrange and M-prompt forms
match an independent p1 engine and fresh CLI on exact energy and complete
lists for cube, mound and simplex3, including form quadratic and lagrange 2
against typed conversions. Consistency counts are zero, or one per facet at
Lagrange order >= 3 (legacy check) in both engines. Operational 171/196;
visual 80/80. model.attributes and model.create_elements move to 21am1 and
21am2; parent 21am stays open. Retained initial failures:
[summary](validation/21am-native/summary.txt). Stop before 21am1.

## 21am1 - General attribute set/unset and runtime declaration

The [real exposed off-desktop gate](validation/21am1-attributes/checks.txt)
passes 231/231 on NVIDIA. Set, unset and define attribute forms match an
independent p1 engine and fresh CLI on exact energy, complete lists and
`print` read-backs, including a declared vector attribute, an unset fixed
flag, an empty match and stale-capture refusals. Operational 172/196; visual
80/80. Internals passes 18/18 alone after the known batch timeout. Parent
21am stays open for 21am2:
[summary](validation/21am1-native/summary.txt). Stop before 21am2.

## 21am2 - Run-time element creation

The [real exposed off-desktop gate](validation/21am2-element-creation/checks.txt)
passes 219/219 on NVIDIA. Create vertex, edge, facet and body forms make
both p1 engines and a fresh CLI print the same new IDs, with exact energy and
complete-list parity on cube and simplex3, a captured loop with a reversed
edge, a triangulated quad, zero consistency counts, engine refusals of a
missing vertex and a broken loop that change nothing, and stale, forged and
unconfirmed capture refusals. Operational 173/196; visual 80/80. Parent 21am
closes: [summary](validation/21am2-native/summary.txt). Stop before 21an.


## 21an - Element orientation, wrap and flags

The [real exposed off-desktop gate](validation/21an-element-orientation/checks.txt)
passes 306/306 on NVIDIA. Reverse orientation, wrap vertex, facet front/back
body and the bare, hit_partner, no_refine, noncontent and nodisplay forms
match an independent p1 engine and fresh CLI on exact energy, complete lists
and `print` read-backs for cube and twointor. Each captured element's current
value is shown from new additive element-page fields before and after the
change. Consistency counts are zero; `no_display` and `self` are classified
by parity and by ERROR 2400. Missing or zero bodies, bad torus shifts, typed
wrap vertices and stale, forged and unconfirmed captures are refused.
Operational 174/196; visual 80/80:
[summary](validation/21an-native/summary.txt). Stop before 21ao.


## 21ao - Quantity tools

The [real exposed off-desktop gate](validation/21ao-quantity-tools/checks.txt)
passes 161/161 on NVIDIA. Report quantities (Q), the quantity and method
instance declaration listings, the on_quantity and on_method_instance
queries, Convert to named quantities and Publish display (showq) each print
the same report as the typed command in an independent p1 engine. After the
control's conversion, Q with show_all_quantities on equals the -q startup
conversion and the everything_quantities datafile keyword byte for byte.
Complete-list/energy reports and redirected reports match a fresh p1 CLI;
the consistency count is zero. The new additive state field
everything_quantities is shown before and after the conversion; unknown
quantity names, a repeated conversion and NO_MODEL are refused.
Operational 176/196; visual 80/80:
[summary](validation/21ao-native/summary.txt). Stop before 21ap.

## 21ap - Element reports (2026-10-03, D-124)

The bounded element-report family closes analysis.element_lists; energy/force
inspection moves to 21ap1. Exposed off-desktop NVIDIA real-window gate
**187/187** ([checks](validation/21ap-element-reports/checks.txt)).
List attributes and List procedures have their own registry forms, exact
previews and existing local manual anchors. The existing generator/selection
listing is exercised, and show/showq are demonstrated aliases of View
controls. Reports equal typed commands in the same engine, a second p1
engine and sixteen fresh CLI reports byte for byte, including user
attributes/procedures, filtered and empty matches and a confirmed browser
selection. check_count 0 after g 5; displays publish geometry; NO_MODEL
refusals pass. No engine/protocol/numerical change or exclusion.

81-route regression batch: zero unexpected failures, no retries; roundtrip
retains 11 known CRLF checks. Acceptance 48/48 at 89.2 ms, V01 1296/1296,
V14 current tally (177/196 operational, 80/80 visual), real-engine protocol
47 groups, CTest 2/2, native smoke and diff checks pass. Retained initial
no-checks invocation, incorrect coordinate-name assertion and missing split
card catalog entry are documented in the
[summary](validation/21ap-native/summary.txt). Parent 21ap remains open.
Next 21ap1; stopped before energy/force inspection.

## 21ap1 - Energy and force inspection (2026-10-03, D-125)

[Session](sessions/21ap1.md) closes analysis.energy_force and parent 21ap.
The exposed off-desktop NVIDIA real-engine gate passes **167/167**:
[checks](validation/21ap1-energy-force/checks.txt),
[summary and retained failures](validation/21ap1-native/summary.txt).
Four registry actions have exact previews and local manuals: built-in i,
built-in E with its filename prompt, confirmed-vertex mean_curvature and
vertexnormal. Explicit interpreter reads show exact printed digits in the
Selection inspector and Console; state queries remain inert. Stale forms
are disabled and results clear on revision. Zero special normal recovers
with ERROR 2212 and retires the pending file/result with stdout restored.
Form metadata is owned, fixing customized-spec lifetime. Additive v1
capabilities explain missing simplex curvature and E's force-component
output only in dimensions 2/3. energy aliases quantity-role authoring (21p).

i/E match typed controls in the same engine; eleven force/attribute reports
match an independent p1 engine and a fresh CLI. Samples: cube before/after
g 5, constrained mound, periodic twointor and simplex3 four-space normals.
Initial reports preserve energy/topology; check_count is zero.
Operational **178/196**, visual **80/80**, no exclusion or numerical change.
All 82 routes have zero unresolved failures; internals passes on isolated
retry after its existing memory_used CLI timeout; roundtrip keeps 11 known
CRLF failures. Final gate/actions/selection pass 167/167, 70/70 and 84/84.
Acceptance 48/48 at 72.1 ms, V01 1295/1295, V14 current tally, protocol 47
groups, CTest 2/2, native builds, CLI smoke (6 -> 4.90465376266204), local
manuals and git diff --check pass. Next 21aq; stopped before information queries.
# 21aq - Information queries (2026-10-03, D-126)

Background phases 16 and 18 read first. Information reports, explicit
confirmed-element inspector reads and demonstrated expression aliases close
analysis.info_queries. No engine/protocol/numerical change in this card.

- [Real exposed off-desktop NVIDIA gate](validation/21aq-info-queries/checks.txt):
  **291/291**. Exact stable same-engine reports and inspector digits; 20 stable
  reports/readings equal an independent p1 engine and fresh p1 CLI. Dynamic
  history preserves the earlier bytes and appends its newly executed read;
  date/time matches within a clock second and advances across rollover.
  Signed oid, stale/forged/wrong-type capture refusals, zero consistency count.
- All 82 earlier routes pass or retain roundtrip's 11 known CRLF failures.
  Acceptance passes on isolated retry; initial 111.6 ms target miss retained.
  The batch used the pre-fix signed-ID validator on the new route. Final
  rebuilt gate and six affected routes pass, zero unresolved failures.
- Native builds, protocol 47 groups, CTest 2/2, CLI smoke, V01 **1294/1294**,
  current-tally V14, local links and diff check pass. Final acceptance **48/48**,
  90.4 ms. Operational **179/196**, visual **80/80**.
- Commands, retained failures, screenshots and results:
  [summary](validation/21aq-native/summary.txt),
  [batch](validation/21aq-native/regressions.txt),
  [final routes](validation/21aq-native/final-routes.txt).

Stopped before [21ar](sessions/21ar.md).

# 21ar - Geometry queries (2026-10-04, D-127)

The [real exposed off-desktop NVIDIA gate](validation/21ar/geometry-queries/checks.txt)
passes 330/330. Twenty-four explicit captured readings equal same-engine typed
prints, an independent p1 engine and fresh p1 CLI to their printed digits.
Film/string dihedral, quadratic midpoint/Lagrange interior control points,
non-star curvature setup and capture refusals are demonstrated. Initial reads
preserve energy/topology and check_count is zero. All spellings alias demonstrated
expression nodes; operational 180/196 and visual 80/80. No numerical change.
Earlier-route results, other checks and failed fixtures:
[summary](validation/21ar-native/summary.txt),
[regressions](validation/21ar-native/regressions.txt).
Next 21as; stopped before curvature energy settings.


## 21as - Curvature energy settings (2026-10-04, D-128)

The real exposed off-desktop Qt/GPU gate `--verify-curvature-settings` passes
403/403. Each supported registry form executes explicit on/off commands;
owner curvature flags and exact energy/coordinates/residuals match an
independent p1 engine and fresh p1 CLI through g 5. Constrained mound and
converted named boundary-curvature cases are included. Coupled switches,
inert refresh, irrelevant/NO_MODEL refusals and real missing-force recovery
are checked. div_normal_curvature is unavailable with published errors
1646/1761. No numerical method or parser changes. Additive v1 owner fields.

[Gate](validation/21as/curvature-settings/checks.txt),
[complete validation and retained initial attempts](validation/21as-native/summary.txt).
Operational 181/196, visual authoring 80/80. Next 21at; stopped before it.

## 21at - Second order and metric flows (2026-10-04, D-129)

The real exposed off-desktop Qt/GPU gate `--verify-second-order` passes
344/344. On fe/cube.fe after g 5; r; g 5, the saddle, lanczos and eleven
named hessian_menu forms print stdout identical to an independent p1 engine
that types the same commands and replies. Energies, bodies, second-order
settings and coordinates match exactly, and the fresh p1 CLI prints every
line and digit. sobolev and sobolev_seek match on the catenoid. Dirichlet,
metric conversion with a metric, metric_convert (1329), blas_flag, menu F and
squared_gradient with hessian_normal are refused with published reasons, and
the gate demonstrates each one. No numerical change.

[Gate](validation/21at/second-order/checks.txt),
[complete validation and retained initial attempts](validation/21at-native/summary.txt).
Operational 185/196, visual authoring 80/80. Next 21au.

## 21au - Evolution flow models (2026-10-04, D-130)

The real exposed off-desktop Qt/GPU gate `--verify-flow-models` passes
268/268. Each flow model switch, on and off, runs through its production form
and is typed in an independent p1 engine. Published flags, coefficients,
energy and every coordinate after g 10 are equal, and the fresh p1 CLI is
equal as well. Baselines without the switch show each effect except for
pinning (a measured note). sobolev_mode is unavailable, and the bodiless,
string and quadratic refusals are checked. No numerical change.

[Gate](validation/21au/flow-models/checks.txt),
[validation](validation/21au-native/summary.txt). Operational 186/196,
visual authoring 80/80. Next 21av.

## 21av - Numeric settings and extrapolation (2026-10-04, D-131)

The real exposed off-desktop Qt/GPU gate `--verify-numeric-settings` passes
218/218. Each numeric switch, on and off, gives the same printed lines, state
and coordinates after g 10 as an independent p1 engine and a fresh p1 CLI.
extrapolate and e print the same report. Aliases, approx_curv off and utest
match their typed commands. The approx_curv and stability_test crashes are
demonstrated in throwaway CLIs. No numerical change.

[Gate](validation/21av/numeric-settings/checks.txt),
[validation](validation/21av-native/summary.txt). Operational 188/196,
visual authoring 80/80. Next 21aw.

## 21aw - Console output settings and exec (2026-10-04, D-132)

The real gate `--verify-output-settings` passes 197/197: each output switch,
an exec string and the sprintf builder, warning_messages and the subcommand
prompt match an independent p1 engine and a fresh p1 CLI transcript.
[Gate](validation/21aw/output-settings/checks.txt),
[validation](validation/21aw-native/summary.txt). Operational 190/196.

## 21ax - Interpreter control and breakpoints (2026-10-04, D-133)

The real gate `--verify-debugger` passes 91/91. A breakpoint set on a Program
block stops both engines at the same Debug prompt as the typed breakpoint.
Step, Continue and Abort end the command identically, and exprint and alice
match. whereami and the single unset are demonstrated as unavailable.
[Gate](validation/21ax/debugger/checks.txt),
[validation](validation/21ax-native/summary.txt). Operational 191/196,
visual 80/80. Next 21ay.

## 21ay - Memory and profiling diagnostics (2026-10-04, D-134)

The real gate `--verify-memory-diagnostics` passes 109/109. Each diagnostic
form prints the same output as the typed command in two engines and in a
fresh CLI; only dump_memlist's process-specific sizes and addresses are not
compared. Captures made before renumber_all or reorder_storage are refused.
[Gate](validation/21ay/memory-diagnostics/checks.txt),
[validation](validation/21ay-native/summary.txt). Operational 193/196,
visual 80/80. Next 21az.

## 21az - Platform and developer toggles (2026-10-04, D-135)

The real gate `--verify-platform-toggles` passes 144/144. Each toggle matches
the typed command in two engines and a fresh CLI, including the
binary_printf byte order and the autorecalc effect.
[Gate](validation/21az/platform-toggles/checks.txt),
[validation](validation/21az-native/summary.txt).

## 21ba - Optional builds: METIS and MPI (2026-10-04, D-136)

The real gate `--verify-optional-builds` passes 58/58. The capabilities match
this build, which has neither METIS nor MPI. Every disabled control names
its reason, and the typed commands show the same reason. parallel_exec and
task_exec 0 match exec.
[Gate](validation/21ba/optional-builds/checks.txt),
[validation](validation/21ba-native/summary.txt). Phase 21 closes:
operational 196/196, visual authoring 80/80. Next 22.

## Phase 22 - Usability and performance (2026-10-04, D-137/D-138)

The real gate `--verify-usability` passes 68/68 in three runs. It covers
keyboard-only journeys, DPI and layout at scale factors 1, 1.5 and 2, Stop
handling in under 5 ms, an event loop under 100 ms during a long solve and
heavy output, small-model state within 27 ms, and orbit at 74 frames/s or
more on 6144 facets. Cancellation latency, CLI against bridge timing and
memory are reported. The fixes are the bridge chunk byte budget, the console
output trimming and the dock tab titles.
[Gate](validation/22/usability/checks.txt),
[measurements](validation/22/usability/measurements.txt),
[validation](validation/22-native/summary.txt). Next 23.

## Phase 23 - Packaging and clean-machine install (2026-10-04, D-139)

`packaging/windows/stage.ps1` builds the installer and records the
toolchain and hashes in [build.txt](validation/23/build.txt).
`packaging/windows/selftest.ps1` is the gate. It installs per user and runs
the installed GUI's `--verify-package` with no EVOLVERPATH and only Windows
on PATH. It opens cube.fe by name, runs g 5 and help, saves and reloads a
snapshot under a non-ASCII name, and checks File > Exit. It also runs the
CLI, uninstalls, and checks what is removed and what is kept. Developer
pre-checks (not the gate): [spaces and non-ASCII](validation/23/precheck-unicode/checks.txt)
14/14, [spaces only](validation/23/precheck-ascii/checks.txt) 17/17. The
clean-machine run is open; see [session 23](sessions/23.md).
