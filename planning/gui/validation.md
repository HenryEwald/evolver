# GUI validation evidence

Updated: 2026-09-15. Values below are measured unless explicitly labeled as a
target. Raw stdout and stderr are retained; no mock substitutes for engine or
graphics results.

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
