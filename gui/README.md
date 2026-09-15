# Provisional desktop shell (phase 03)

This disposable Qt Widgets shell proves the native desktop layout and GPU
boundary. The model categories, inspector and tetrahedron are fixtures. Console
Enter echoes text locally; it does **not** execute Evolver. No engine process,
protocol, numerical state, model builder or visual program editor is implemented
in the shell. Their accepted scope remains in `../GUI_PLAN.md`.

Phase 04 adds an independent [protocol v1 harness](protocol/README.md), including
a reusable C codec and mock engine/client fixtures. The shell still has no real
engine connection. Build the harness separately with the engine compiler; it
does not change the Qt kit or turn local console echo into command execution.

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
input; Tab navigates widgets. Enter echoes locally. Drag the tetrahedron to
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
