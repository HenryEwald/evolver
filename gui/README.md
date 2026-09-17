# Native desktop console and fixture workspace

The Qt shell now launches the real isolated C engine and sends console input
through frozen protocol v1. Completion comes from the outer interpreter boundary,
with structured request/execution IDs; stdout and stderr remain transcripts.
The model categories, inspector and tetrahedron are still fixtures. Model builder,
visual programs and real model geometry remain later work. Phase 06 adds prompt
contexts, safe Stop, explicit force termination and fresh worker restart.

Build the native C engine separately with the selected TDM-GCC 10.3 kit:

```powershell
cmake -S . -B build-native -G 'MinGW Makefiles' `
  '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DCMAKE_BUILD_TYPE=Release' `
  '-DEVOLVER_HEADLESS=ON' '-DEVOLVER_BUILD_ENGINE=ON' '-DEVOLVER_BUILD_GUI=OFF'
cmake --build build-native --parallel 2
```

After building/deploying the Qt kit below, launch from the repository root:

```powershell
& build-gui/gui/bin/evolver-gui.exe `
  --engine build-native/bin/evolver-engine.exe --model fe/cube.fe
```

Omit `--model` to answer the legacy startup filename prompt in the console.
An empty answer continues to main input; `q` leaves a surface, then a second `q`
at the filename prompt exits. File > Open sends an ordinary `load "path"` at
READY_MAIN. Commands during execution are rejected visibly instead of queued.
Use `--directory <path>` for an explicit working directory and search roots.
Default engine location is `evolver-engine.exe` beside the GUI. Qt and the C
engine have different kits; use deployed GUI DLLs and a clean Windows PATH at
runtime to avoid mixing toolchain runtime DLLs.

The launcher uses an absolute program, explicit arguments/environment, stdin EOF,
a fresh random session token, a loopback listener and a Windows kill-on-close job.
Receiver/writer threads never call the interpreter. Engine file opens/wildcard
search and argv use UTF-8 through Windows wide APIs; legacy CLI codepage behavior
is unchanged. Shell commands and other legacy OS APIs are not a general Unicode
port. Disconnect abandons the session, never replays input, and releases the owner.
The GUI retains 2 MiB raw bytes per stream, bounds visible console text and reports
truncation; event audit retention is capped at 10,000 records / 4 MiB, failing the
session visibly if exhausted. There is no silent completed-event drop.

Stop requests a cooperative check in the C owner, with separate observation and
completion events. It works between iterations and while waiting for input.
Force terminate is available after a pending Stop has not completed for 10
seconds; it ends the worker and marks the session failed. Restart engine creates
a fresh session without replaying an interrupted command. If the engine file is
missing, Restart engine prompts for a valid executable. The transcript remains
visible across restart.

`--verify-bridge <directory>` runs the real native GUI acceptance demonstration
with Qt keyboard Enter events, startup/load, `g 10`, `r`, `g 10`, printed numerical
reports, hardware OpenGL fixture drawing, focus preservation and acknowledged
shutdown, syntax recovery, graphics/subshell prompts and safe Stop. It records
stdout/stderr, structured events, checks and a native capture. Separate
`--verify-worker-crash` and `--verify-startup-failure` modes exercise native
worker failure and visible GUI recovery. This does not claim real model rendering
(phase 08).
[Bridge coverage](bridge-coverage.csv) distinguishes these from mock transport tests.

## Pinned Windows kit

- Qt **6.8.3**, open-source desktop `win64_mingw`, `qtbase` archive.
- MinGW-w64 **GCC 13.1.0**, Qt tool `tools_mingw1310`, 64-bit POSIX/SEH.
- CMake **4.3.1** used for validation; GUI directory requires CMake >= 3.21.
- C++17, Windows desktop OpenGL 2.1 or newer with depth buffer.

Qt's [6.8 Windows platform matrix](https://doc.qt.io/qt-6.8/windows.html)
supports Windows 10/11 x86_64 with MinGW-w64 13.1. The GUI uses this ABI;
the phase-02 C engine continues using TDM-GCC 10.3.0 in a separate cache/process.
Do not build that engine with this GUI kit as an incidental toolchain migration.

Install the kit with Qt's installer, or use this development-only helper
(Python is not a shipped application dependency):

```powershell
python -m venv build-tools
build-tools/Scripts/python.exe -m pip install aqtinstall==3.3.0
build-tools/Scripts/python.exe -m aqt install-qt windows desktop 6.8.3 win64_mingw -O C:/Qt --archives qtbase
build-tools/Scripts/python.exe -m aqt install-tool windows desktop tools_mingw1310 -O C:/Qt
```

Run at the repository root in PowerShell. Quote `-D` arguments, particularly
the policy version (Windows PowerShell can split an unquoted `3.5` value).

```powershell
$env:PATH = "C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"
cmake -S . -B build-gui -G "MinGW Makefiles" `
  "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" `
  "-DEVOLVER_BUILD_CLI=OFF" "-DEVOLVER_BUILD_GUI=ON" `
  "-DCMAKE_BUILD_TYPE=Release" `
  "-DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/mingw_64" `
  "-DCMAKE_C_COMPILER=C:/Qt/Tools/mingw1310_64/bin/gcc.exe" `
  "-DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1310_64/bin/g++.exe" `
  "-DCMAKE_MAKE_PROGRAM=C:/Qt/Tools/mingw1310_64/bin/mingw32-make.exe"
cmake --build build-gui --parallel 2
& build-gui/gui/bin/evolver-gui.exe
```

For a local runnable folder without the kit on PATH:

```powershell
& C:/Qt/6.8.3/mingw_64/bin/windeployqt.exe --release build-gui/gui/bin/evolver-gui.exe
```

This is a development deployment, not the final installer/licensing gate.
The normal CLI defaults remain `EVOLVER_BUILD_CLI=ON`, `EVOLVER_BUILD_GUI=OFF`;
no Qt search occurs in that configuration. Use the phase-02 engine commands in
`../planning/gui/validation.md` and a separate native/WSL build directory.

## Interaction and real-window verification

Drag a dock title to move it, double-click to float, close/reopen via Window,
and use Window > Reset layout. Ctrl+L focuses console; Alt+E focuses its buddy
input; Tab navigates widgets. In fixture verification mode, Enter echoes locally. Drag the tetrahedron to
rotate the fixture. Output must preserve typing focus. There is no persistent
workspace file yet. Qt supplies system font and per-monitor DPI scaling.

`--verify <directory>` opens a real native window, exercises Qt keyboard/mouse
events, checks dock float/drag/redock/reset, logs the actual GL renderer/context,
and captures native-window, layout, floating-layout and GPU framebuffer PNGs. It rejects
headless platforms and known software renderers. Qt Test is used only for this
provisional feasibility harness. Wait for the Windows GUI executable explicitly
to obtain its exit status in PowerShell:

```powershell
$p = Start-Process build-gui/gui/bin/evolver-gui.exe `
  -ArgumentList '--verify planning/gui/validation/03-native' -PassThru
$p.WaitForExit()
$p.ExitCode
$env:QT_SCALE_FACTOR = '1.5'
$p = Start-Process build-gui/gui/bin/evolver-gui.exe `
  -ArgumentList '--verify planning/gui/validation/03-scaled' -PassThru
$p.WaitForExit()
$p.ExitCode
Remove-Item Env:QT_SCALE_FACTOR
```

These launches intentionally show interactive windows for graphics validation.
Prefer `window.png` for review; QWidget `layout.png` can omit the GPU text overlay.
Inspect PNGs and `checks.txt`; event tests do not establish user approval of the
layout. Mixed-monitor transitions require another physical monitor/session and
must be recorded separately if unavailable.
