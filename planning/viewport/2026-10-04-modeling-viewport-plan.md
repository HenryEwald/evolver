# Modeling-grade viewport and desktop polish Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Give the desktop GUI a Fusion/ANSYS-grade viewport (view cube, triad, standard views, pivot orbit, presets, perspective display, visual styles, mesh display, section plane) and polished chrome (icons, HUD, theme, live Model tree, context menus, hover), with no engine change.

**Architecture:** `Viewport` stays the `QOpenGLWidget` and delegates to new focused units: `ViewPresentation` (local display settings), `SceneRenderer` (GPU passes), `NavigationController` + camera math (all navigation composed into the engine's `view_matrix`), `ViewCube` (pure geometry and hit-testing), `SectionTool`, `ViewportHud` and `Theme`. Pure logic is tested by a new no-window `evolver-gui-unit` executable; every phase also adds one real-window `--verify-*` route.

**Tech Stack:** C++17, Qt 6.8.3 (Widgets, OpenGLWidgets, Svg), MinGW-w64 GCC 13.1.0, OpenGL 2.1 / GLSL 1.20, CMake ≥ 3.21, PowerShell for runs.

**Spec:** [2026-10-04-modeling-viewport-design.md](2026-10-04-modeling-viewport-design.md) (decisions VD-1..VD-9, D-142).

## Global Constraints

- The engine is the numerical authority; display floats never become model data (D-003, D-025).
- The engine camera is `view_matrix`; navigation composes by left multiplication and commits once per gesture as `view_matrix[i][j] := value` through `Shell::dispatch` (D-029).
- Perspective is display-only: never committed, never stored in workspaces as a camera, never used by exports (VD-2).
- Axis convention: +Z up; identity camera = FRONT viewed from +X with +Y right; faces FRONT +X, BACK -X, RIGHT +Y, LEFT -Y, TOP +Z, BOTTOM -Z (VD-3).
- View cube and standard views only for space dimension 3; 2D gets an X/Y triad and Top; above 3D the cube is disabled with the reason (VD-4).
- Default presentation: Engine style + Studio lighting; Legacy reproduces the phase-17 picture (VD-5).
- Section plane drives engine `clip_coeff`/`clip_view`; kept side is `a x + b y + c z <= d` (doc/graphics.htm) (VD-6).
- Icons: Lucide SVG (ISC; Feather portions MIT) recoloured through `QSvgRenderer`; Qt6::Svg added to kit, CMake, installer, `NOTICES.txt` (VD-7).
- Pinned kit only: Qt 6.8.3 `win64_mingw`, MinGW-w64 GCC 13.1.0, desktop OpenGL 2.1 / GLSL 1.20. No 3D toolkit.
- No engine, bridge or protocol change. Every new command goes through `Shell::dispatch`; every new operation is an `ActionSpec`.
- Gates (VD-9): one real-window route per phase + full regression batch; summary `planning/viewport/validation/VPn.txt`. Never use the offscreen/minimal Qt platform or a software renderer for graphics checks. Windows off-desktop (`-qwindowgeometry 1400x900+-4000+-4000`) or minimized.
- Performance floor on D-137 fixtures: orbit ≥ 60 frames/s at 6144 facets and ≥ 30 frames/s at 98304 facets (Studio, Shaded with edges); state-arrival regression ≤ 10 percent.
- List every new `.cpp` in `gui/CMakeLists.txt` (no globbing).

## Review Focus

1. **Gesture ends while the engine is busy or at a prompt** — expect the preview to stay, the "Camera not committed" chip to show, and no command queued. Test: VP2 Task 6 route check "busy commit refused, chip shown, History unchanged".
2. **A typed sheared `view_matrix` followed by a standard view** — expect no NaN, scale = cube root of the block determinant, a status message. Test: VP1 Task 3 unit "decompose sheared" and VP2 Task 6 route check.
3. **Model reload during a running view transition** — expect the transition cancelled and nothing committed against the new model. Test: VP2 Task 6 route check "reload cancels transition".
4. **2D and 4D models** — expect cube hidden (2D) or disabled with reason (4D), keys inert with a status message, orbit/pan/zoom unchanged. Test: VP2 Task 6 route checks on `fe/slidestr.fe` and `fe/simplex3.fe`.
5. **Workspaces from older or newer builds** — expect missing `presentation` to give defaults and unknown keys to be ignored with a warning. Test: VP1 Task 4 unit "fromJson tolerates".

---

## Shared commands

Run in PowerShell at the repository root.

```powershell
# environment for every GUI build, unit run and route
$env:PATH = "C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"
$env:EVOLVERPATH = "$PWD\fe;$PWD\doc"

# configure once (if build-21-gui does not exist)
cmake -S . -B build-21-gui -G "MinGW Makefiles" "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" `
  "-DEVOLVER_BUILD_CLI=OFF" "-DEVOLVER_BUILD_GUI=ON" "-DCMAKE_BUILD_TYPE=Release" `
  "-DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/mingw_64" `
  "-DCMAKE_C_COMPILER=C:/Qt/Tools/mingw1310_64/bin/gcc.exe" `
  "-DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1310_64/bin/g++.exe" `
  "-DCMAKE_MAKE_PROGRAM=C:/Qt/Tools/mingw1310_64/bin/mingw32-make.exe"

# build
cmake --build build-21-gui --parallel 2

# unit tests (all, or one suite by name)
ctest --test-dir build-21-gui -R gui-unit --output-on-failure
& build-21-gui/gui/bin/evolver-gui-unit.exe cameraParts

# one real-window route (example: presentation)
$p = Start-Process build-21-gui/gui/bin/evolver-gui.exe -PassThru -ArgumentList `
  '-qwindowgeometry','1400x900+-4000+-4000','--engine','build-native/bin/evolver-engine.exe', `
  '--model','fe/cube.fe','--directory','.','--verify-presentation','build-21-gui/routes/presentation'
$p.WaitForExit(); $p.ExitCode; Get-Content build-21-gui/routes/presentation/checks.txt

# full regression batch with summary
planning/gui/validation/regressions.ps1 -Build build-21-gui -Engine build-native/bin/evolver-engine.exe `
  -Summary planning/viewport/validation/VPn-regressions.txt
```

### Registering a route (used by every phase)

1. Create `gui/verify_<name>.cpp` with `int verify<Name>(Shell &shell, Engine &engine, const QString &directory)`, following `gui/verify_viewport.cpp` (open `checks.txt`, `check(ok, name)` lambda writing `PASS`/`FAIL`, `wait(condition)` helper, return 0 when every check passed, 1 otherwise).
2. Declare it in `gui/shell.h` beside `int verifyViewport(Shell &,Engine &,const QString &);`.
3. In `gui/main.cpp` add a `verify<Name>Dir` string, parse `--verify-<name>` beside `--verify-viewport`, and launch it with `QTimer::singleShot(1000,&shell,[&,engine,verify<Name>Dir] { app.exit(verify<Name>(shell,*engine,verify<Name>Dir)); });`.
4. Add the `.cpp` to `add_executable(evolver-gui ...)` in `gui/CMakeLists.txt`.
5. Append `<name>` once to `planning/gui/validation/regression-routes.txt`.

---

## Phase VP1 — Foundations

### Task VP1.1: Unit-test executable `evolver-gui-unit`

**Files:**
- Create: `gui/tests/unit.h`, `gui/tests/unit_main.cpp`, `gui/tests/test_camera.cpp`
- Modify: `gui/CMakeLists.txt` (append), `CMakeLists.txt` (root, GUI branch)

**Interfaces:**
- Produces: `struct Unit { QString suite; int failures, passes; void check(bool, const QString &); void near(double actual, double expected, double tolerance, const QString &); }`, macro `UNIT_SUITE(name)`, executable `evolver-gui-unit [suite]`, CTest test `gui-unit`.

- [ ] **Step 1: Write the harness and the first failing suite**

`gui/tests/unit.h`:
```cpp
#pragma once
#include <QString>
#include <QTextStream>
#include <cmath>
#include <functional>
#include <utility>
#include <vector>

// Pure-logic tests: no moc, no window, no engine. Output matches a route's
// checks.txt, one PASS/FAIL line per check.
struct Unit {
    QString suite;
    int failures = 0, passes = 0;
    void check(bool ok, const QString &name) {
        QTextStream out(stdout);
        out << (ok ? "PASS " : "FAIL ") << suite << ": " << name << '\n';
        ok ? ++passes : ++failures;
    }
    void near(double actual, double expected, double tolerance, const QString &name) {
        const bool ok = std::isfinite(actual) && std::fabs(actual - expected) <= tolerance;
        check(ok, QString("%1 (%2 vs %3)").arg(name).arg(actual, 0, 'g', 17).arg(expected, 0, 'g', 17));
    }
};
using UnitSuite = std::function<void(Unit &)>;
std::vector<std::pair<QString, UnitSuite>> &unitSuites();
struct UnitRegistration {
    UnitRegistration(const QString &name, UnitSuite suite) { unitSuites().emplace_back(name, std::move(suite)); }
};
#define UNIT_SUITE(name) \
    static void name(Unit &); \
    static UnitRegistration name##Registration(#name, name); \
    static void name(Unit &u)
```

`gui/tests/unit_main.cpp`:
```cpp
#include "unit.h"
#include <QCoreApplication>

std::vector<std::pair<QString, UnitSuite>> &unitSuites()
{
    static std::vector<std::pair<QString, UnitSuite>> suites;
    return suites;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QString only = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
    int failures = 0, passes = 0, ran = 0;
    for (auto &[name, suite] : unitSuites()) {
        if (!only.isEmpty() && name != only) continue;
        Unit unit{name};
        suite(unit);
        failures += unit.failures; passes += unit.passes; ++ran;
    }
    QTextStream(stdout) << ran << " suites, " << passes << " passed, " << failures << " failed\n";
    return (failures || !ran) ? 1 : 0;
}
```

`gui/tests/test_camera.cpp`:
```cpp
#include "unit.h"
#include "camera.h"

UNIT_SUITE(cameraBasics)
{
    Camera c; c.setIdentity(4);
    c.spin(M_PI / 2);
    u.near(c.at(0, 0), 0, 1e-15, "spin cos");
    u.near(c.at(1, 0), 1, 1e-15, "spin sin in row 1");
    Camera z; z.setIdentity(4); z.zoom(2);
    u.near(z.at(0, 0), 2, 0, "zoom scales x");
    u.near(z.at(3, 3), 1, 0, "zoom keeps the homogeneous entry");
    Camera t; t.setIdentity(4); t.translate(1, 0.5);
    u.near(t.at(1, 3), 0.5, 0, "translation in the last column");
    u.check(c.commands().startsWith("view_matrix[1][1] := "), "commands spelling");
}
```

- [ ] **Step 2: Wire CMake**

Root `CMakeLists.txt`, replace the GUI branch:
```cmake
if (EVOLVER_BUILD_GUI)
  enable_testing()
  add_subdirectory(gui)
endif ()
```
Append to `gui/CMakeLists.txt`:
```cmake
# Pure-logic unit tests (viewport plan VP1). No Shell, no engine, no window.
set(EVOLVER_GUI_UNIT_SOURCES tests/unit_main.cpp tests/test_camera.cpp camera.cpp)
add_executable(evolver-gui-unit ${EVOLVER_GUI_UNIT_SOURCES})
target_compile_features(evolver-gui-unit PRIVATE cxx_std_17)
target_include_directories(evolver-gui-unit PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(evolver-gui-unit PRIVATE Qt6::Gui)
set_target_properties(evolver-gui-unit PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gui/bin")
target_compile_options(evolver-gui-unit PRIVATE $<$<CXX_COMPILER_ID:GNU>:-Wall;-Wextra;-Wpedantic>)
add_test(NAME gui-unit COMMAND evolver-gui-unit)
```
Later tasks append sources with `list(APPEND EVOLVER_GUI_UNIT_SOURCES ...)` **before** the `add_executable` line, or with `target_sources(evolver-gui-unit PRIVATE ...)` after it.

- [ ] **Step 3: Build and run**

Run: shared build, then `ctest --test-dir build-21-gui -R gui-unit --output-on-failure`
Expected: `1 suites, 6 passed, 0 failed`, ctest PASS.

- [ ] **Step 4: Commit**

```powershell
git add gui/tests CMakeLists.txt gui/CMakeLists.txt
git commit -m "Add evolver-gui-unit pure-logic test executable"
```

### Task VP1.2: Presentation route with a Legacy pixel baseline (before any renderer change)

**Files:**
- Create: `gui/verify_presentation.cpp`, `planning/viewport/validation/VP1-baseline/probes.json` (written by the route)
- Modify: `gui/shell.h`, `gui/main.cpp`, `gui/CMakeLists.txt`, `planning/gui/validation/regression-routes.txt`

**Interfaces:**
- Produces: route `--verify-presentation DIR`; baseline file format `{"width":W,"height":H,"probes":[{"x":X,"y":Y,"rgb":"#rrggbb"}...]}`.

- [ ] **Step 1: Write the route** (register it as in "Registering a route")

Core of `verifyPresentation`:
```cpp
// Wait for cube.fe's first snapshot, then put the camera in a fixed state:
// identity, then fit (the engine's own resize rule), committed.
check(wait([&] { return shell.viewport->hasSnapshot(); }), "cube snapshot arrives");
shell.viewport->camera.setIdentity(4);
shell.viewport->fit();
QTest::qWait(500);
const QImage frame = shell.viewport->grabFramebuffer().convertToFormat(QImage::Format_RGB32);
// A probe is "flat" when its 5x5 neighbourhood has one colour, so MSAA,
// which only changes edge pixels, cannot move it.
auto flat = [&](int x, int y) {
    const QRgb centre = frame.pixel(x, y);
    for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx)
        if (frame.pixel(x + dx, y + dy) != centre) return false;
    return true;
};
QJsonArray probes;
for (int gy = 1; gy < 16; ++gy) for (int gx = 1; gx < 16; ++gx) {
    const int x = frame.width() * gx / 16, y = frame.height() * gy / 16;
    if (!flat(x, y)) continue;
    probes.append(QJsonObject{{"x", x}, {"y", y}, {"rgb", QColor(frame.pixel(x, y)).name()}});
}
const QString baselinePath = "planning/viewport/validation/VP1-baseline/probes.json";
if (!QFile::exists(baselinePath)) {
    QDir().mkpath(QFileInfo(baselinePath).path());
    QFile out(baselinePath); out.open(QIODevice::WriteOnly);
    out.write(QJsonDocument(QJsonObject{{"width", frame.width()}, {"height", frame.height()},
                                        {"probes", probes}}).toJson());
    log << "NOTE baseline written to " << baselinePath << '\n';
    check(probes.size() >= 40, "baseline has at least 40 flat probes");
} else {
    QFile in(baselinePath); in.open(QIODevice::ReadOnly);
    const auto base = QJsonDocument::fromJson(in.readAll()).object();
    check(base.value("width").toInt() == frame.width() && base.value("height").toInt() == frame.height(),
          "framebuffer size equals the baseline");
    int same = 0, total = 0;
    for (const auto &value : base.value("probes").toArray()) {
        const auto p = value.toObject(); ++total;
        if (QColor(frame.pixel(p.value("x").toInt(), p.value("y").toInt())).name() == p.value("rgb").toString()) ++same;
    }
    check(total > 0 && same == total, QString("Legacy probes equal the baseline (%1/%2)").arg(same).arg(total));
}
frame.save(directory + "/presentation.png");
```

- [ ] **Step 2: Capture the baseline on the unchanged renderer**

Run the route command (shared commands). Expected: exit 0, `NOTE baseline written`, `PASS baseline has at least 40 flat probes`.

- [ ] **Step 3: Run again**

Expected: `PASS Legacy probes equal the baseline (n/n)`.

- [ ] **Step 4: Commit**

```powershell
git add gui/verify_presentation.cpp gui/shell.h gui/main.cpp gui/CMakeLists.txt planning/gui/validation/regression-routes.txt planning/viewport/validation/VP1-baseline/probes.json
git commit -m "Add presentation route and Legacy pixel baseline"
```

### Task VP1.3: Camera parts, composition and pixel unprojection

**Files:**
- Modify: `gui/camera.h`, `gui/camera.cpp`, `gui/tests/test_camera.cpp`

**Interfaces:**
- Produces:
```cpp
struct CameraParts {
    double scale = 1;              // cube root of the 3x3 block determinant
    double rotation[3][3] = {{1,0,0},{0,1,0},{0,0,1}};   // block / scale
    double translation[3] = {0,0,0};                      // rows 0..2 of the last column
    bool similarity = true;        // block == scale * orthonormal within 1e-9
};
class Camera {
public:
    void apply(const QVector<double> &m);                     // view := m * view (public leftMultiply)
    CameraParts decompose() const;                            // dimension 4 only; otherwise similarity=false
    void compose(const CameraParts &parts);                   // dimension 4 only
    static QVector<double> translationMatrix(int dimension, const double q[3]);
    void viewPoint(const double model[3], double out[3]) const; // view * [p;1], rows 0..2
    // The view-space point under a pixel at view depth 0 (view x = 0 in 3D),
    // through exactly projection(aspect).
    void viewPointAtPixel(double px, double py, int width, int height, double out[3]) const;
    QMatrix4x4 perspectiveProjection(double aspect, double fovDegrees = 30) const;
};
```

- [ ] **Step 1: Write failing tests** (append to `gui/tests/test_camera.cpp`)

```cpp
static Camera sample()
{
    Camera c; c.setIdentity(4);
    c.spin(0.3); c.tip(-0.2); c.zoom(1.7); c.translate(1, 0.25); c.translate(2, -0.4);
    return c;
}

UNIT_SUITE(cameraParts)
{
    const Camera c = sample();
    const CameraParts p = c.decompose();
    u.check(p.similarity, "spin/tip/zoom/translate is a similarity");
    u.near(p.scale, 1.7, 1e-14, "scale is the zoom");
    Camera back; back.setIdentity(4); back.compose(p);
    double worst = 0;
    for (int i = 0; i < 16; ++i) worst = qMax(worst, std::fabs(back.view[i] - c.view[i]));
    u.near(worst, 0, 1e-14, "compose(decompose()) reproduces the matrix");

    Camera sheared; sheared.setIdentity(4); sheared.view[0 * 4 + 1] = 0.5;   // typed shear
    const CameraParts s = sheared.decompose();
    u.check(!s.similarity, "decompose sheared: not a similarity");
    u.check(std::isfinite(s.scale) && s.scale > 0, "decompose sheared: finite positive scale");

    Camera a = sample(); const double q[3] = {0.1, -0.2, 0.3};
    const QVector<double> before = a.view;
    a.apply(Camera::translationMatrix(4, q));
    u.near(a.at(1, 3), before[1 * 4 + 3] + q[1], 1e-15, "apply(translation) adds to the last column");

    // viewPointAtPixel inverts projection() at view depth 0.
    Camera i; i.setIdentity(4);
    const int w = 800, h = 600; const double px = 600, py = 150;
    double v[3]; i.viewPointAtPixel(px, py, w, h, v);
    const QVector4D ndc = i.projection(double(h) / w) * QVector4D(float(v[0]), float(v[1]), float(v[2]), 1.f);
    u.near((ndc.x() / ndc.w() + 1) * 0.5 * w, px, 1e-3, "pixel x round trip");
    u.near((1 - ndc.y() / ndc.w()) * 0.5 * h, py, 1e-3, "pixel y round trip");
    u.near(v[0], 0, 0, "unprojected at view depth 0");

    // Perspective frames the same window as the orthographic projection at depth 0.
    const QMatrix4x4 ortho = i.projection(0.75), persp = i.perspectiveProjection(0.75);
    for (const auto &point : {QVector4D(0, 1.0f, 0.5f, 1), QVector4D(0, -0.7f, -1.0f, 1)}) {
        const QVector4D a1 = ortho * point, b1 = persp * point;
        u.near(b1.x() / b1.w(), a1.x() / a1.w(), 1e-5, "perspective x matches ortho at depth 0");
        u.near(b1.y() / b1.w(), a1.y() / a1.w(), 1e-5, "perspective y matches ortho at depth 0");
    }
}
```

- [ ] **Step 2: Run to see it fail**

Run: `build-21-gui/gui/bin/evolver-gui-unit.exe cameraParts` after building. Expected: compile error (`decompose` not declared).

- [ ] **Step 3: Implement** in `gui/camera.cpp`

```cpp
void Camera::apply(const QVector<double> &m) { leftMultiply(m); }

QVector<double> Camera::translationMatrix(int dimension, const double q[3])
{
    QVector<double> m(dimension * dimension, 0.0);
    for (int i = 0; i < dimension; ++i) m[i * dimension + i] = 1.0;
    for (int i = 0; i < qMin(3, dimension - 1); ++i) m[i * dimension + (dimension - 1)] = q[i];
    return m;
}

CameraParts Camera::decompose() const
{
    CameraParts p;
    if (dimension != 4 || isEmpty()) { p.similarity = false; return p; }
    double m[3][3];
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) m[i][j] = at(i, j);
    const double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
                     - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
                     + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    p.scale = std::cbrt(det);
    if (!(p.scale > 0) || !std::isfinite(p.scale)) { p.similarity = false; p.scale = 1; }
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) p.rotation[i][j] = m[i][j] / p.scale;
        p.translation[i] = at(i, 3);
    }
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) {
        double d = 0;
        for (int k = 0; k < 3; ++k) d += p.rotation[i][k] * p.rotation[j][k];
        if (std::fabs(d - (i == j ? 1.0 : 0.0)) > 1e-9) p.similarity = false;
    }
    return p;
}

void Camera::compose(const CameraParts &p)
{
    if (dimension != 4) return;
    view = identity();
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) view[i * 4 + j] = p.scale * p.rotation[i][j];
        view[i * 4 + 3] = p.translation[i];
    }
}

void Camera::viewPoint(const double model[3], double out[3]) const
{
    const int last = dimension - 1, axes = qMin(3, last);
    for (int i = 0; i < 3; ++i) {
        out[i] = 0;
        if (i >= last) continue;
        for (int j = 0; j < axes; ++j) out[i] += at(i, j) * model[j];
        out[i] += at(i, last);
    }
}

void Camera::viewPointAtPixel(double px, double py, int width, int height, double out[3]) const
{
    // Inverse of projection(): pixel -> NDC -> ortho window -> axis rotation.
    const double aspect = double(qMax(1, height)) / qMax(1, width);
    const double h = kScreenHalfWidth;
    const double hx = aspect >= 1.0 ? h : h / aspect, hy = aspect >= 1.0 ? aspect * h : h;
    const double xn = 2 * px / qMax(1, width) - 1, yn = 1 - 2 * py / qMax(1, height);
    if (dimension == 3) {            // vt2: diag(2,-2,2) under the swapped ortho
        out[0] = xn * hx / 2; out[1] = yn * hy / 2; out[2] = 0;
    } else {                         // vt3: screen x = view y, screen up = view z
        out[0] = 0; out[1] = xn * hx; out[2] = yn * hy;
    }
}

QMatrix4x4 Camera::perspectiveProjection(double aspect, double fovDegrees) const
{
    // Frames the same +-1.4 window at view depth 0 as projection(): the eye
    // sits at distance D in front of depth 0, and y is flipped the same way.
    if (aspect <= 0) aspect = 1;
    const double h = kScreenHalfWidth;
    const double halfHeight = aspect >= 1.0 ? aspect * h : h;
    const double D = halfHeight / std::tan(fovDegrees * M_PI / 360.0);
    QMatrix4x4 m;
    m.perspective(float(fovDegrees), float(1.0 / aspect), float(qMax(0.01, D - 20)), float(D + 20));
    m.scale(1, -1, 1);
    m.translate(0, 0, float(-D));
    return m * axisRotation();
}
```
Declare the new members in `gui/camera.h` (and `CameraParts` above the class).

- [ ] **Step 4: Run** — Expected: `cameraParts` all PASS; `cameraBasics` still PASS.

- [ ] **Step 5: Commit** — `git commit -am "Camera: parts, composition, pixel unprojection, perspective display projection"`

### Task VP1.4: `ViewPresentation`

**Files:**
- Create: `gui/presentation.h`, `gui/presentation.cpp`, `gui/tests/test_presentation.cpp`
- Modify: `gui/CMakeLists.txt` (both targets)

**Interfaces:**
- Produces:
```cpp
struct NamedView { QString name; int dimension = 0; QVector<double> view; };
struct ViewPresentation {
    enum class Style { Engine, Shaded, ShadedEdges, Wireframe, HiddenLine };
    enum class Lighting { Studio, Legacy };
    enum class NavPreset { Evolver, Fusion, Ansys };
    Style style = Style::Engine;
    Lighting lighting = Lighting::Studio;
    NavPreset preset = NavPreset::Evolver;
    bool gradientBackground = true, perspective = false;
    bool edgeClasses = false, vertexMarkers = false, orientationTint = false, xray = false, grid = false;
    double shrink = 0.0;                 // 0 .. 0.3
    bool showCube = true, showTriad = true, animate = true;
    std::optional<NamedView> home;
    QVector<NamedView> views;
    int sectionPlane = 0;                // engine clip plane owned by the section tool, 0 = none
    static ViewPresentation legacy();    // Engine style, Legacy lighting, flat background, options off
    static ViewPresentation studio();    // default
    QJsonObject toJson() const;
    static ViewPresentation fromJson(const QJsonObject &, QStringList *warnings);
    bool operator==(const ViewPresentation &) const;
};
QString styleName(ViewPresentation::Style); std::optional<ViewPresentation::Style> styleFromName(const QString &);
```
JSON keys: `style` (`engine|shaded|shaded_edges|wireframe|hidden_line`), `lighting` (`studio|legacy`), `preset` (`evolver|fusion|ansys`), `gradient`, `perspective`, `edge_classes`, `vertex_markers`, `orientation_tint`, `xray`, `grid`, `shrink`, `cube`, `triad`, `animate`, `section_plane`, `home` and `views` (`{name, dimension, view: [%.17g strings]}`).

- [ ] **Step 1: Failing tests** (`gui/tests/test_presentation.cpp`)

```cpp
#include "unit.h"
#include "presentation.h"

UNIT_SUITE(presentationJson)
{
    ViewPresentation p = ViewPresentation::studio();
    p.style = ViewPresentation::Style::HiddenLine; p.shrink = 0.15; p.grid = true;
    p.home = NamedView{"Home", 4, {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}};
    p.views.append(NamedView{"Side", 4, {0.1,0.2,0.30000000000000004,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}});
    QStringList warnings;
    const ViewPresentation back = ViewPresentation::fromJson(p.toJson(), &warnings);
    u.check(back == p, "round trip is exact");
    u.check(warnings.isEmpty(), "no warnings on a clean round trip");
    u.check(p.toJson().value("views").toArray().at(0).toObject().value("view").toArray().at(2).toString()
            == "0.30000000000000004", "views keep 17 significant digits");

    u.check(ViewPresentation::fromJson(QJsonObject{}, &warnings) == ViewPresentation::studio(),
            "fromJson tolerates a missing object: defaults");
    warnings.clear();
    const auto odd = ViewPresentation::fromJson(QJsonObject{{"style", "toon"}, {"future_key", 3}}, &warnings);
    u.check(odd.style == ViewPresentation::Style::Engine && warnings.size() == 2,
            "fromJson tolerates unknown values and keys with warnings");
    const auto legacy = ViewPresentation::legacy();
    u.check(legacy.lighting == ViewPresentation::Lighting::Legacy && !legacy.gradientBackground &&
            legacy.style == ViewPresentation::Style::Engine, "legacy preset");
    u.check(ViewPresentation::fromJson(QJsonObject{{"shrink", 0.9}}, &warnings).shrink == 0.3,
            "shrink clamps to 0.3");
}
```

- [ ] **Step 2: Run** — Expected: compile error (missing header).
- [ ] **Step 3: Implement** `presentation.cpp`: enum/name tables; `toJson()` writes every key; `fromJson()` starts from `studio()`, reads each known key with type checks, appends `"unknown key <k>"` / `"unknown style <v>"` warnings, clamps `shrink` to [0, 0.3] and `section_plane` to [0, 10], parses views with `toString().toDouble()` and refuses (warning) a view whose array size is not `dimension*dimension`. `operator==` compares every field (views exactly).
- [ ] **Step 4: Run** — Expected: all PASS.
- [ ] **Step 5: Commit** — `git add gui/presentation.* gui/tests/test_presentation.cpp gui/CMakeLists.txt; git commit -m "Add ViewPresentation settings type"`

### Task VP1.5: Extract `SceneRenderer` (no visible change)

**Files:**
- Create: `gui/scenerenderer.h`, `gui/scenerenderer.cpp`
- Modify: `gui/viewport.h`, `gui/viewport.cpp`, `gui/CMakeLists.txt`, `gui/verify_presentation.cpp`

**Interfaces:**
- Produces:
```cpp
class SceneRenderer : protected QOpenGLFunctions {
public:
    struct Label { QString text; double point[3]; };
    bool initialize(QString *failure);                 // GL context current
    void destroy();
    void setScene(const Snapshot &, const DisplayState &, const ViewPresentation &,
                  int highlightType, quint64 highlightId);
    void markDirty();
    void paint(const Camera &, const QMatrix4x4 &projection, const ViewPresentation &);
    int paintedTriangles() const; int paintedSegments() const;
    const QVector<Label> &labels() const;
};
```
- `Viewport` gains `ViewPresentation presentation;`, `void setPresentation(const ViewPresentation &)`, `QMatrix4x4 projectionMatrix() const` (perspective or `camera.projection(aspect)`), and uses `projectionMatrix()` in `projectPoint()`, `pickAt()` and the label painter.

- [ ] **Step 1: Add a route check that will fail until the move is complete**

In `verify_presentation.cpp`, before the probe capture:
```cpp
shell.viewport->setPresentation(ViewPresentation::legacy());
check(shell.viewport->presentation == ViewPresentation::legacy(), "Legacy presentation pinned");
```
- [ ] **Step 2: Build** — Expected: compile error (`setPresentation` missing).
- [ ] **Step 3: Move code.** Cut `Viewport::rebuild()`, `Viewport::draw()`, the shader source and buffer creation from `initializeGL()`, and the `if (live) { ... }` scene block of `paintGL()` into `SceneRenderer` methods of the same names, unchanged except for member renames. `Viewport::initializeGL()` calls `renderer.initialize(&failure)` after creating the fixture buffer; `paintGL()` calls `renderer.paint(camera, projectionMatrix(), presentation)` when live. Keep `paintedTriangles()/paintedSegments()/paintedLabels()/labelTexts()` on `Viewport` delegating to the renderer, so existing routes compile unchanged.
- [ ] **Step 4: Build, run unit tests, run the presentation route** — Expected: unit PASS; route `PASS Legacy probes equal the baseline (n/n)`.
- [ ] **Step 5: Run affected routes** `viewport,display,selection,geometry,torus-display,camera-commands` through `regressions.ps1 -Routes ...` — Expected: all PASS.
- [ ] **Step 6: Commit** — `git commit -am "Extract SceneRenderer from Viewport without visible change"`

### Task VP1.6: Multisampling with fallback

**Files:** Modify `gui/main.cpp`, `gui/viewport.h/.cpp`, `gui/display.cpp`, `gui/verify_presentation.cpp`

- [ ] **Step 1: Route check (fails first)**
```cpp
log << "NOTE granted samples " << shell.viewport->grantedSamples << '\n';
check(shell.viewport->grantedSamples >= 0, "granted sample count recorded");
check(shell.viewport->grantedSamples > 0 || shell.findChild<QLabel *>("displayAntialiasNotice") != nullptr,
      "no multisampling is announced in the Display panel");
```
- [ ] **Step 2: Implement.** `main.cpp`: `format.setSamples(4);` before `setDefaultFormat`. `Viewport`: `int grantedSamples = -1;` set in `initializeGL()` from `format().samples()`. `display.cpp`: when `grantedSamples == 0`, add a `QLabel` with object name `displayAntialiasNotice` and text "Antialiasing unavailable on this graphics context".
- [ ] **Step 3: Run the route** — Expected: all PASS, baseline probes still equal (interior probes are flat).
- [ ] **Step 4: Commit** — `git commit -am "Request 4x multisampling with a visible fallback"`

### Task VP1.7: Theme tokens, contrast and the SVG icon loader

**Files:**
- Create: `gui/theme.h`, `gui/theme.cpp`, `gui/tests/test_theme.cpp`, `gui/resources/resources.qrc` (via CMake), `gui/resources/icons/lucide/*.svg`, `gui/resources/icons/lucide/LICENSE`, `gui/resources/icons/lucide/VERSION`, `gui/resources/icons/evolver/*.svg`
- Modify: `gui/CMakeLists.txt`, `gui/README.md` (kit command), `packaging/windows/NOTICES.txt`, `gui/verify_presentation.cpp`

**Interfaces:**
- Produces:
```cpp
namespace Theme {
enum class Scheme { Dark, Light };
struct Tokens {
    QColor window, panel, raised, border, text, mutedText, accent, selection, hover, warning, error,
           viewportTop, viewportBottom, gridMinor, gridMajor, axisX, axisY, axisZ, frontTint, backTint,
           edgeBare, edgeFixed, edgeConstraint, edgeBoundary, edgeSingle, edgeTriple;
};
const Tokens &tokens(Scheme);
Scheme current();                         // follows QStyleHints::colorScheme() unless overridden
void setOverride(std::optional<Scheme>);
void apply(QApplication &);               // QPalette + small style sheet
double contrast(const QColor &a, const QColor &b);   // WCAG 2.x ratio
QIcon icon(const QString &name);          // ":/icons/lucide/<name>.svg" or ":/icons/evolver/<name>.svg", recoloured to text
QIcon icon(const QString &name, const QColor &color);
}
```

- [ ] **Step 1: Failing unit test** (`gui/tests/test_theme.cpp`; `contrast` and `tokens` need only QtGui)
```cpp
#include "unit.h"
#include "theme.h"
UNIT_SUITE(themeContrast)
{
    u.near(Theme::contrast(Qt::black, Qt::white), 21.0, 1e-9, "black on white is 21:1");
    for (auto scheme : {Theme::Scheme::Dark, Theme::Scheme::Light}) {
        const auto &t = Theme::tokens(scheme);
        const QString s = scheme == Theme::Scheme::Dark ? "dark" : "light";
        u.check(Theme::contrast(t.text, t.panel) >= 4.5, s + " text on panel >= 4.5");
        u.check(Theme::contrast(t.mutedText, t.panel) >= 4.5, s + " muted text on panel >= 4.5");
        u.check(Theme::contrast(t.text, t.window) >= 4.5, s + " text on window >= 4.5");
    }
}
```
- [ ] **Step 2: Implement tokens and contrast**

```cpp
static double channel(double c) { c /= 255.0; return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
static double luminance(const QColor &c) { return 0.2126 * channel(c.red()) + 0.7152 * channel(c.green()) + 0.0722 * channel(c.blue()); }
double Theme::contrast(const QColor &a, const QColor &b)
{
    const double la = luminance(a), lb = luminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}
```
Dark tokens: window `#1b1e24`, panel `#22262e`, raised `#2b3039`, border `#3a404b`, text `#e6e9ef`, mutedText `#a3abb8`, accent `#4c9aff`, selection `#ffd21a`, hover `#7fd3ff`, warning `#f5a524`, error `#f05252`, viewportTop `#2a3140`, viewportBottom `#11141a`, gridMinor `#2c323d`, gridMajor `#3d4552`, axisX `#e5534b`, axisY `#57ab5a`, axisZ `#539bf5`, frontTint `#5aa7e6`, backTint `#e69a5a`, edgeBare `#b07fe0`, edgeFixed `#e5534b`, edgeConstraint `#39c5bb`, edgeBoundary `#539bf5`, edgeSingle `#e0c341`, edgeTriple `#f08a24`.
Light tokens: window `#f3f4f6`, panel `#ffffff`, raised `#e9ecf0`, border `#c9ced6`, text `#1b1f24`, mutedText `#5b6472`, accent `#0a66d8`, selection `#c98a00`, hover `#0b7bc0`, warning `#b26a00`, error `#c62828`, viewportTop `#e8edf4`, viewportBottom `#c3ccd8`, gridMinor `#c9d1dc`, gridMajor `#a9b4c3`, axisX `#c62828`, axisY `#2e7d32`, axisZ `#1565c0`, frontTint `#2f7fc4`, backTint `#c4702f`, edge classes as dark.

- [ ] **Step 3: Icons.** Download a pinned Lucide release (`lucide-static`, record the tag in `VERSION`), copy only these SVGs into `gui/resources/icons/lucide/` and its `LICENSE`: `house, maximize, scan, box, eye, sun, scissors, ghost, grid-3x3, settings-2, folder-open, save, step-forward, play, square, octagon-x, grid-2x2, rotate-ccw, rotate-cw, search, refresh-cw, power, sliders-horizontal, layout-dashboard, terminal, move-3d, rotate-3d, hand, zoom-in, zoom-out, focus, pin, droplet, droplets, circle-dot, square-dashed, pen-line, ruler, layers, list-tree, info, triangle-alert, chevron-down, chevron-up, x, copy, image, camera`. If a name is absent in the pinned tag, use the closest and record `wanted -> used` in `VERSION`. Draw `view-cube.svg`, `style-shaded.svg`, `style-shaded-edges.svg`, `style-wireframe.svg`, `style-hidden-line.svg` in `gui/resources/icons/evolver/` on the 24-unit grid with `stroke="currentColor" stroke-width="2" fill="none"`.

CMake:
```cmake
find_package(Qt6 6.8.3 EXACT REQUIRED COMPONENTS Widgets OpenGLWidgets Test Network Svg)
target_link_libraries(evolver-gui PRIVATE Qt6::Svg)
file(GLOB EVOLVER_ICON_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} resources/icons/*/*.svg)   # data files, not sources
qt_add_resources(evolver-gui icons PREFIX "/" BASE resources FILES ${EVOLVER_ICON_FILES})
target_sources(evolver-gui-unit PRIVATE tests/test_theme.cpp theme.cpp)
target_link_libraries(evolver-gui-unit PRIVATE Qt6::Svg Qt6::Widgets)
```
Icon loader:
```cpp
QIcon Theme::icon(const QString &name, const QColor &color)
{
    static QHash<QString, QIcon> cache;
    const QString key = name + color.name();
    if (auto it = cache.find(key); it != cache.end()) return *it;
    QString path = ":/icons/lucide/" + name + ".svg";
    if (!QFile::exists(path)) path = ":/icons/evolver/" + name + ".svg";
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QIcon();
    QByteArray svg = file.readAll();
    svg.replace("currentColor", color.name().toLatin1());
    QSvgRenderer renderer(svg);
    QIcon result;
    for (int size : {16, 20, 24, 32})
        for (qreal dpr : {1.0, 1.5, 2.0}) {
            QPixmap pixmap(QSize(size, size) * dpr);
            pixmap.fill(Qt::transparent);
            QPainter painter(&pixmap);
            renderer.render(&painter);
            painter.end();
            pixmap.setDevicePixelRatio(dpr);
            result.addPixmap(pixmap);
        }
    cache.insert(key, result);
    return result;
}
QIcon Theme::icon(const QString &name) { return icon(name, tokens(current()).text); }
```
`gui/README.md` kit command becomes `... install-qt windows desktop 6.8.3 win64_mingw -O C:/Qt --archives qtbase qtsvg`. `NOTICES.txt` gains "Lucide icons (ISC License; portions from Feather, MIT License), pinned tag <VERSION>".

- [ ] **Step 4: Route check**
```cpp
for (const QString &name : {"house", "view-cube", "play", "droplet"})
    for (qreal dpr : {1.0, 1.5, 2.0}) {
        const QImage image = Theme::icon(name).pixmap(QSize(24, 24), dpr).toImage();
        bool drawn = false;
        for (int y = 0; y < image.height() && !drawn; ++y)
            for (int x = 0; x < image.width() && !drawn; ++x) drawn = image.pixelColor(x, y).alpha() > 0;
        check(!image.isNull() && drawn, QString("icon %1 renders at DPR %2").arg(name).arg(dpr));
    }
```
- [ ] **Step 5: Build, unit, route** — Expected: all PASS.
- [ ] **Step 6: Commit** — `git add gui/theme.* gui/resources gui/tests/test_theme.cpp gui/CMakeLists.txt gui/README.md packaging/windows/NOTICES.txt gui/verify_presentation.cpp; git commit -m "Add theme tokens and Lucide SVG icon loader"`

### Task VP1.8: Pin Legacy in pixel-asserting routes; phase gate

**Files:** Modify `gui/verify_authoring.cpp`, `gui/verify_displayentry.cpp`, `gui/verify_displaytext.cpp`, `gui/verify_periodic.cpp`, `gui/verify_simplex.cpp`, `gui/verify_viewport.cpp`, `gui/verify_workflow.cpp`; create `planning/viewport/validation/VP1.txt`; modify `planning/gui/STATUS.md`.

- [ ] **Step 1:** At the start of each listed route, after the shell exists: `shell.viewport->setPresentation(ViewPresentation::legacy());` with a comment "pixel evidence is compared in the phase-17 Legacy picture (viewport design VD-5)".
- [ ] **Step 2:** Review each route's pixel probes; any probe within 2 px of an edge moves into a fill interior (MSAA only changes edge pixels).
- [ ] **Step 3: Full regression batch** with `-Summary planning/viewport/validation/VP1-regressions.txt`. Expected: every route PASS, including `presentation`.
- [ ] **Step 4:** Write `planning/viewport/validation/VP1.txt`: build line (compiler, Qt), unit summary line, route line, batch summary, granted samples, orbit frame rate from `usability` measurements compared with phase 22 (must be ≥ 90 percent). In the post-release paragraph at the top of `planning/gui/STATUS.md`, change "not started" to "in progress", "Last completed: none" to "Last completed: VP1" and "Next: VP1" to "Next: FM1". Every later phase gate updates the same two fields ("the STATUS pointer").
- [ ] **Step 5: Commit** — `git commit -am "VP1 gate: Legacy pinning, regression batch, summary"`

---

## Phase VP2 — Navigation and orientation

### Task VP2.1: Standard views and view-cube geometry

**Files:** Create `gui/viewcube.h`, `gui/viewcube.cpp`, `gui/tests/test_viewcube.cpp`; modify `gui/CMakeLists.txt` (both targets).

**Interfaces:**
- Produces:
```cpp
namespace ViewCube {
struct Basis { double from[3], right[3], up[3]; };       // rows of the target rotation
Basis basisFrom(const double direction[3]);              // VD-3 rule; direction need not be unit
void rotationFromBasis(const Basis &, double rotation[3][3]);   // rows: from, right, up
QVector<std::array<double,3>> targets();                 // 26 directions: 6 faces, 12 edges, 8 corners
enum class HitKind { None, Target, RollLeft, RollRight, Home };
struct Hit { HitKind kind = HitKind::None; double direction[3] = {0,0,0}; };
struct Layout { QRectF cube, home, rollLeft, rollRight; double pixelsPerUnit; };
Layout layout(const QRectF &widget);                     // top-right, 96 logical px, 16 px margin
Hit hitTest(const double rotation[3][3], const Layout &, const QPointF &pixel);
void paint(QPainter &, const double rotation[3][3], const Layout &, const Theme::Tokens &, const Hit &hover);
void paintTriad(QPainter &, const double rotation[3][3], const QRectF &widget, const Theme::Tokens &, bool planar);
}
```

- [ ] **Step 1: Failing tests**
```cpp
#include "unit.h"
#include "viewcube.h"
static void rows(const double from[3], double r[3][3]) { ViewCube::rotationFromBasis(ViewCube::basisFrom(from), r); }
UNIT_SUITE(viewCube)
{
    double r[3][3];
    const double front[3] = {1, 0, 0}; rows(front, r);
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j)
        u.near(r[i][j], i == j ? 1 : 0, 1e-15, QString("FRONT is identity [%1][%2]").arg(i).arg(j));
    const double top[3] = {0, 0, 1}; rows(top, r);
    u.near(r[2][0], -1, 1e-15, "TOP up is -X"); u.near(r[1][1], 1, 1e-15, "TOP right is +Y");
    const double bottom[3] = {0, 0, -1}; rows(bottom, r);
    u.near(r[2][0], 1, 1e-15, "BOTTOM up is +X"); u.near(r[1][1], 1, 1e-15, "BOTTOM right is +Y");
    const double right[3] = {0, 1, 0}; rows(right, r);
    u.near(r[1][0], -1, 1e-15, "RIGHT: screen right is -X");
    u.check(ViewCube::targets().size() == 26, "26 targets");
    for (const auto &d : ViewCube::targets()) {
        rows(d.data(), r);
        // right-handed: right = up x from (rows 1 = row 2 x row 0)
        const double c[3] = {r[2][1]*r[0][2]-r[2][2]*r[0][1], r[2][2]*r[0][0]-r[2][0]*r[0][2], r[2][0]*r[0][1]-r[2][1]*r[0][0]};
        u.near(c[0]-r[1][0] + c[1]-r[1][1] + c[2]-r[1][2], 0, 1e-12, "target basis is right-handed");
    }
    // Hit-testing with the identity camera: the centre is FRONT, just under the
    // top edge of the front face is the FRONT/TOP edge.
    double identity[3][3] = {{1,0,0},{0,1,0},{0,0,1}};
    const auto l = ViewCube::layout(QRectF(0, 0, 800, 600));
    auto hit = ViewCube::hitTest(identity, l, l.cube.center());
    u.check(hit.kind == ViewCube::HitKind::Target && hit.direction[0] > 0.99, "centre click is FRONT");
    const QPointF nearTop = l.cube.center() - QPointF(0, 0.8 * l.pixelsPerUnit);
    hit = ViewCube::hitTest(identity, l, nearTop);
    u.near(hit.direction[0], M_SQRT1_2, 1e-12, "upper band is FRONT/TOP edge (x)");
    u.near(hit.direction[2], M_SQRT1_2, 1e-12, "upper band is FRONT/TOP edge (z)");
    hit = ViewCube::hitTest(identity, l, l.home.center());
    u.check(hit.kind == ViewCube::HitKind::Home, "home button");
}
```
- [ ] **Step 2: Run** — Expected: compile failure.
- [ ] **Step 3: Implement**
```cpp
ViewCube::Basis ViewCube::basisFrom(const double direction[3])
{
    Basis b;
    double n = std::sqrt(direction[0]*direction[0] + direction[1]*direction[1] + direction[2]*direction[2]);
    for (int k = 0; k < 3; ++k) b.from[k] = direction[k] / n;
    if (std::fabs(b.from[2]) > 1 - 1e-12) {          // TOP / BOTTOM: up is -X / +X
        b.up[0] = b.from[2] > 0 ? -1 : 1; b.up[1] = 0; b.up[2] = 0;
    } else {                                         // up = Z projected off the view direction
        const double d = b.from[2];
        double up[3] = {-d * b.from[0], -d * b.from[1], 1 - d * b.from[2]};
        const double m = std::sqrt(up[0]*up[0] + up[1]*up[1] + up[2]*up[2]);
        for (int k = 0; k < 3; ++k) b.up[k] = up[k] / m;
    }
    // right = up x from
    b.right[0] = b.up[1]*b.from[2] - b.up[2]*b.from[1];
    b.right[1] = b.up[2]*b.from[0] - b.up[0]*b.from[2];
    b.right[2] = b.up[0]*b.from[1] - b.up[1]*b.from[0];
    return b;
}
void ViewCube::rotationFromBasis(const Basis &b, double r[3][3])
{
    for (int k = 0; k < 3; ++k) { r[0][k] = b.from[k]; r[1][k] = b.right[k]; r[2][k] = b.up[k]; }
}
```
Targets: for each face axis `k`, sign `s`, and cell `(ia, ib)` in `{-1,0,1}^2` over the other two axes `a < b`, direction `s*e_k + ia*e_a + ib*e_b`; collect unique directions (26).
Screen mapping (identity camera: view y → right, view z → up, view x → toward viewer): a cube point `p` maps to `v = R p`; pixel `= centre + (v[1], -v[2]) * pixelsPerUnit`; a face is visible when `(R n)[0] > 0`. Each face is split into 3x3 cells with corners at `{-1, -1/3, 1/3, 1}`; `hitTest` returns the visible cell containing the pixel with the largest mean `v[0]`. `layout()`: cube square of 96 logical px with 16 px margin from the top-right corner, `pixelsPerUnit = 96 / (2 * sqrt(3)) * 0.95`, Home a 20 px square at the cube's top-left, roll arrows 20 px squares at its top-right and right. `paint()` draws visible faces back to front with `Tokens::raised` fill, `border` outline, face names `FRONT BACK RIGHT LEFT TOP BOTTOM` in `text`, the hovered cell in `hover`. `paintTriad()` draws X/Y/Z arrows (`axisX/Y/Z`) of 28 px from a point 40 px inside the bottom-left corner, using rows `[1]` and `[2]` of `rotation` for screen x and up; with `planar` it draws only X and Y.

- [ ] **Step 4: Run** — Expected: PASS.
- [ ] **Step 5: Commit** — `git commit -m "Add view cube geometry, standard-view bases and hit-testing"`

### Task VP2.2: Navigation math — pivot orbit, zoom about a point, standard-view targets, transitions

**Files:** Create `gui/navigation.h`, `gui/navigation.cpp`, `gui/tests/test_navigation.cpp`; modify CMake.

**Interfaces:**
- Produces:
```cpp
namespace Navigation {
void orbitAbout(Camera &, const double pivotView[3], double spinRadians, double tipRadians);
void zoomAbout(Camera &, const double pointView[3], double factor);
void rollAbout(Camera &, const double pointView[3], double radians);
// Keeps the current uniform scale and the view position of `centreModel`.
CameraParts standardTarget(const Camera &, const double centreModel[3], const double direction[3], QString *note);
CameraParts interpolate(const CameraParts &a, const CameraParts &b, double t);   // slerp, geometric, linear
double easeOut(double t);                                                       // 1 - (1-t)^3
enum class Gesture { None, Select, Orbit, Pan, Zoom, BoxZoom, ContextMenu };
Gesture classifyDrag(ViewPresentation::NavPreset, Qt::MouseButtons, Qt::KeyboardModifiers);
Gesture classifyClick(ViewPresentation::NavPreset, Qt::MouseButton);
}
```

- [ ] **Step 1: Failing tests**
```cpp
#include "unit.h"
#include "navigation.h"
#include "viewcube.h"
static Camera start() { Camera c; c.setIdentity(4); c.spin(0.4); c.zoom(1.3); c.translate(1, 0.2); return c; }
UNIT_SUITE(navigationMath)
{
    Camera c = start();
    const double p[3] = {0.3, -0.1, 0.25}; double q[3]; c.viewPoint(p, q);
    Navigation::orbitAbout(c, q, 0.2, -0.15);
    double after[3]; c.viewPoint(p, after);
    for (int k = 0; k < 3; ++k) u.near(after[k], q[k], 1e-13, QString("pivot fixed in view space %1").arg(k));

    Camera z = start(); double r[3]; z.viewPoint(p, r);
    Navigation::zoomAbout(z, r, 1.44);
    double rz[3]; z.viewPoint(p, rz);
    for (int k = 0; k < 3; ++k) u.near(rz[k], r[k], 1e-13, QString("zoom point fixed %1").arg(k));
    u.near(z.decompose().scale, 1.3 * 1.44, 1e-13, "zoom multiplies scale");

    Camera s = start(); const double centre[3] = {0.5, 0.5, 0.5}, top[3] = {0, 0, 1};
    QString note; const CameraParts t = Navigation::standardTarget(s, centre, top, &note);
    u.near(t.scale, 1.3, 1e-13, "standard view keeps scale");
    u.near(t.rotation[2][0], -1, 1e-15, "standard view TOP rotation");
    Camera moved; moved.setIdentity(4); moved.compose(t);
    double c0[3], c1[3]; s.viewPoint(centre, c0); moved.viewPoint(centre, c1);
    for (int k = 0; k < 3; ++k) u.near(c1[k], c0[k], 1e-13, QString("centre stays put %1").arg(k));
    u.check(note.isEmpty(), "no note for a similarity");

    const CameraParts a = start().decompose();
    const CameraParts mid = Navigation::interpolate(a, t, 0.0), end = Navigation::interpolate(a, t, 1.0);
    u.near(mid.rotation[0][1], a.rotation[0][1], 1e-12, "interpolate(0) is the start");
    u.near(end.rotation[2][0], t.rotation[2][0], 1e-12, "interpolate(1) is the end");
    u.near(Navigation::easeOut(0.5), 0.875, 1e-15, "ease out at half time");

    using N = Navigation::Gesture; using P = ViewPresentation::NavPreset;
    u.check(Navigation::classifyDrag(P::Evolver, Qt::LeftButton, Qt::NoModifier) == N::Orbit, "Evolver left orbits");
    u.check(Navigation::classifyDrag(P::Evolver, Qt::LeftButton, Qt::ShiftModifier) == N::Pan, "Evolver shift-left pans");
    u.check(Navigation::classifyDrag(P::Evolver, Qt::MiddleButton, Qt::NoModifier) == N::Pan, "Evolver middle pans");
    u.check(Navigation::classifyDrag(P::Fusion, Qt::MiddleButton, Qt::NoModifier) == N::Pan, "Fusion middle pans");
    u.check(Navigation::classifyDrag(P::Fusion, Qt::MiddleButton, Qt::ShiftModifier) == N::Orbit, "Fusion shift-middle orbits");
    u.check(Navigation::classifyDrag(P::Fusion, Qt::LeftButton, Qt::NoModifier) == N::None, "Fusion left drag does nothing");
    u.check(Navigation::classifyDrag(P::Ansys, Qt::MiddleButton, Qt::NoModifier) == N::Orbit, "ANSYS middle orbits");
    u.check(Navigation::classifyDrag(P::Ansys, Qt::MiddleButton, Qt::ControlModifier) == N::Pan, "ANSYS ctrl-middle pans");
    u.check(Navigation::classifyDrag(P::Ansys, Qt::MiddleButton, Qt::ShiftModifier) == N::Zoom, "ANSYS shift-middle zooms");
    u.check(Navigation::classifyDrag(P::Ansys, Qt::RightButton, Qt::NoModifier) == N::BoxZoom, "ANSYS right drag box-zooms");
    for (auto preset : {P::Evolver, P::Fusion, P::Ansys}) {
        u.check(Navigation::classifyClick(preset, Qt::LeftButton) == N::Select, "left click selects");
        u.check(Navigation::classifyClick(preset, Qt::RightButton) == N::ContextMenu, "right click opens the context menu");
    }
}
```
- [ ] **Step 2: Run** — Expected: compile failure.
- [ ] **Step 3: Implement**
```cpp
void Navigation::orbitAbout(Camera &c, const double q[3], double spin, double tip)
{
    Camera a; a.setIdentity(c.dimension); a.spin(spin); a.tip(tip);   // view := tip * spin * view, as Viewport::orbit
    const double minus[3] = {-q[0], -q[1], -q[2]};
    c.apply(Camera::translationMatrix(c.dimension, minus));
    c.apply(a.view);
    c.apply(Camera::translationMatrix(c.dimension, q));
}
void Navigation::zoomAbout(Camera &c, const double q[3], double factor)
{
    Camera a; a.setIdentity(c.dimension); a.zoom(factor);
    const double minus[3] = {-q[0], -q[1], -q[2]};
    c.apply(Camera::translationMatrix(c.dimension, minus));
    c.apply(a.view);
    c.apply(Camera::translationMatrix(c.dimension, q));
}
void Navigation::rollAbout(Camera &c, const double q[3], double radians)
{
    Camera a; a.setIdentity(c.dimension); a.roll(radians);
    const double minus[3] = {-q[0], -q[1], -q[2]};
    c.apply(Camera::translationMatrix(c.dimension, minus));
    c.apply(a.view);
    c.apply(Camera::translationMatrix(c.dimension, q));
}
CameraParts Navigation::standardTarget(const Camera &c, const double centre[3], const double direction[3], QString *note)
{
    CameraParts now = c.decompose(), target;
    if (!now.similarity && note) *note = QString("The camera was not a pure rotation and scale; the standard view uses scale %1").arg(now.scale, 0, 'g', 6);
    target.scale = now.scale;
    ViewCube::rotationFromBasis(ViewCube::basisFrom(direction), target.rotation);
    double q[3]; c.viewPoint(centre, q);
    for (int i = 0; i < 3; ++i) {
        double rc = 0; for (int j = 0; j < 3; ++j) rc += target.rotation[i][j] * centre[j];
        target.translation[i] = q[i] - target.scale * rc;
    }
    return target;
}
```
`interpolate`: convert both rotations to double quaternions (Shepperd's method), take the shorter arc (negate one if the dot product is negative), slerp (fall back to normalized lerp when the angle is below 1e-9), convert back; `scale = a.scale * pow(b.scale / a.scale, t)`; translation linear; `similarity = true`. `classifyDrag` implements the spec section 6 table exactly; `classifyClick` returns `Select` for left and `ContextMenu` for right in every preset, `None` otherwise.
- [ ] **Step 4: Run** — Expected: PASS.
- [ ] **Step 5: Commit** — `git commit -m "Add navigation math: pivot orbit, zoom about point, standard targets, transitions, presets"`

### Task VP2.3: `NavigationController` in the viewport (gestures, pivot, zoom to cursor, box zoom, animation)

**Files:** Modify `gui/viewport.h`, `gui/viewport.cpp`; create `gui/navigationcontroller.h/.cpp`; modify CMake.

**Interfaces:**
- Consumes: `Navigation::*`, `Camera::viewPointAtPixel`, `Viewport::pickAt`.
- Produces:
```cpp
class NavigationController {
public:
    explicit NavigationController(Viewport &);
    void press(QMouseEvent *); void move(QMouseEvent *); bool release(QMouseEvent *);   // release: true if a drag ended
    void wheel(QWheelEvent *);
    void animateTo(const CameraParts &target);          // VD animation; commits at the end
    void cancelAnimation();
    bool animating() const;
    std::function<void()> afterCommit;                  // shell hook for status updates
};
```
`Viewport::Pick` gains `double point[3]` (vertex position; nearest point on an edge segment; barycentric surface point for a facet), filled in `pickAt`.

- [ ] **Step 1:** Replace the body of `Viewport::mousePressEvent/MoveEvent/ReleaseEvent/wheelEvent` (non-author branch) with calls into the controller. Press records the pick under the cursor; orbit uses `Navigation::orbitAbout` with `q` from `camera.viewPoint(pick.point)` when hit, otherwise the bounding-box centre; a pivot marker (8 px ring in `Tokens::accent`) is painted while orbiting. Pan keeps `Viewport::pan`. Wheel: `q` from `camera.viewPointAtPixel(cursor)`, `Navigation::zoomAbout(camera, q, pow(zoomPerNotch, notches))`, then `commitCamera()`. ANSYS right-drag draws a rubber band; on release, translate so the band centre moves to the widget centre and zoom by `min(width/bandWidth, height/bandHeight)`. Zoom to selection (`Z`, menu, context menu): take the bounding box of every published primitive whose packed ID equals the highlighted element's (all transform copies), build the target with `Camera::fit()`'s rule on that box but keep the current rotation (`CameraParts` of the fitted camera with `rotation` replaced by the current one and the translation recomputed so the box centre lands where `fit` puts it), and animate to it; with nothing selected it shows "Select an element first". A transition runs on a 16 ms `QTimer` for 250 ms with `easeOut`; its last frame does `camera.compose(target)` exactly, then `previewing = true; commitCamera();`. Any press cancels a running transition. `setSnapshot()` with a different `model_generation` (or `clearSnapshot`) cancels it without committing.
- [ ] **Step 2:** Keep the phase-09 key map and add, handled in `Viewport::keyPressEvent` and also exposed as `QAction`s with `Qt::WidgetShortcut` context added to the viewport (so the console never sees them) and listed in View > Navigation / Standard views: `H` Home, `1` FRONT, `3` RIGHT, `7` TOP, `Ctrl+1` BACK, `Ctrl+3` LEFT, `Ctrl+7` BOTTOM, `0` isometric (+X,+Y,+Z), `P` perspective toggle, `Z` zoom to selection. For space dimension ≠ 3 the view keys show "Standard views need a three-dimensional model" in the status bar and do nothing.
- [ ] **Step 3:** Run routes `viewport,selection,camera-commands,usability` — Expected: PASS (orbit, pick and committed matrices unchanged for the Evolver preset).
- [ ] **Step 4: Commit** — `git commit -am "Route viewport input through NavigationController"`

### Task VP2.4: Cube, triad, Home, saved views and perspective in the window

**Files:** Modify `gui/viewport.cpp` (overlay painting, cube hit handling), `gui/shell.cpp`/`gui/display.cpp` (View menu), `gui/files.cpp` (workspace `presentation`), `gui/viewport.h`.

- [ ] **Step 1:** In `paintGL()` after the scene, when live and `presentation.showCube` and space dimension is 3: `ViewCube::paint(painter, rotationBlock, ViewCube::layout(rect()), tokens, hover)`; triad when `showTriad` (planar for dimension 2). For dimension > 3 paint the cube greyed with the tooltip "The engine projects this model; orientation views are unavailable". Mouse move over the cube updates `hover`; a click in the cube is consumed (`hitTest`): Target → `animateTo(Navigation::standardTarget(...))`; Roll → `rollAbout(centre, ±pi/2)` animated; Home → home view or the camera the model loaded with. A drag starting on the cube orbits about the scene centre.
- [ ] **Step 2:** View menu: Standard views (10 entries), Home, Set current as Home, Save view…, Views ▸ (named), Perspective (checkable, label "Perspective (display only)"), Mouse preset ▸ (Evolver/Fusion 360/ANSYS), Animate view changes. Preferences persist in `QSettings` group `viewport`; per-workspace values via `presentation`.
- [ ] **Step 3:** `files.cpp`: workspace save adds `document.insert("presentation", viewport->presentation.toJson());`; load applies `ViewPresentation::fromJson(pending.value("presentation").toObject(), &warnings)` and appends warnings to `workspaceNote`. A named view whose `dimension` differs from the loaded model is refused with "View saved for a different model dimension".
- [ ] **Step 4:** Perspective: `projectionMatrix()` returns `camera.perspectiveProjection(aspect)` when `presentation.perspective`; the HUD/status shows "Perspective - display only". `commitCamera()` is unchanged (it commits `camera.view`, never the projection).
- [ ] **Step 5: Commit** — `git commit -am "View cube, triad, Home, saved views, perspective display"`

### Task VP2.5: Camera-not-committed chip

**Files:** Modify `gui/viewport.cpp`, `gui/shell.cpp` (status bar).

- [ ] **Step 1:** When `commitCamera()` returns false while `previewing`, the status bar shows a chip (object name `cameraCommitChip`) "Camera not committed" with a Commit button (object name `cameraCommitButton`) that calls `commitCamera()`; the chip hides when `previewing` becomes false. Nothing is sent automatically later.
- [ ] **Step 2: Commit** — `git commit -am "Show uncommitted camera state with an explicit Commit"`

### Task VP2.6: `--verify-navigation` route and phase gate

**Files:** Create `gui/verify_navigation.cpp`; register the route; create `planning/viewport/validation/VP2.txt`.

- [ ] **Step 1: Write the route** with these checks (each one `check(...)`):
  - For each of the 26 `ViewCube::targets()`: click the cube cell (synthetic `QTest::mouseClick` at the projected cell centre), wait for the transition, then `camera` equals `compose(standardTarget(...))` within 1e-12; History gained exactly one `view_matrix[` command.
  - Keys `1,3,7,Ctrl+1,Ctrl+3,Ctrl+7,0,H` reach their targets within 1e-12.
  - Independent engine: start a second `Engine` on `fe/cube.fe` (as `verify_cameracommands.cpp` does), submit the same committed command text, `print view_matrix` in both and compare to 1e-12.
  - Pivot orbit: press on a vertex, drag 40 px; the vertex's projected pixel moves ≤ 1 px.
  - Zoom to cursor: wheel at a pixel over a facet; the model point under it stays within 1 px.
  - Perspective on: History unchanged; `postscript` export bytes identical to the export with perspective off; `pickAt` at a vertex's projected pixel returns that vertex.
  - Presets: synthetic events per row of the spec table produce the expected camera change (orbit changes rotation, pan changes translation only, zoom changes scale only, box zoom changes scale and translation).
  - Busy: start `go 2000`, perform a drag; `cameraCommitChip` visible, History unchanged; Stop; press Commit; one command sent.
  - Sheared: submit `view_matrix[1][2] := 0.5`, wait for state, press `1`; camera finite; status bar note mentions the scale.
  - Reload cancels transition: click TOP, immediately `load "fe/cube.fe"`; no `view_matrix` command after the load.
  - Saved view round trip through `.evw` save/load; dimension mismatch refused after loading `fe/slidestr.fe`.
  - `fe/slidestr.fe` (space dimension 2): cube not painted, planar triad painted, key `7` inert with the status message.
  - `fe/simplex3.fe`: cube painted disabled; clicking it changes nothing; the tooltip text is the projection reason.
- [ ] **Step 2: Run the route** — Expected: all PASS.
- [ ] **Step 3: Full regression batch**, summary to `planning/viewport/validation/VP2-regressions.txt`; write `VP2.txt`; update the STATUS pointer line ("last completed: VP2").
- [ ] **Step 4: Commit** — `git commit -am "VP2 gate: navigation route and regression batch"`

---

## Phase VP3 — Visual styles and mesh display

### Task VP3.1: Style rules, edge classes, grid spacing, shrink (pure)

**Files:** Create `gui/renderrules.h`, `gui/renderrules.cpp`, `gui/tests/test_renderrules.cpp`; CMake.

**Interfaces:**
```cpp
namespace RenderRules {
struct Style { bool fills; bool fillsAsBackground; bool allEdges; bool engineEdges; };
Style rules(ViewPresentation::Style, bool engineHiddenSurface);
enum class EdgeClass { Regular, Bare, Fixed, Constraint, Boundary, Single, Triple };
EdgeClass edgeClass(qint32 edgeType);                   // src/extern.h priority order
QColor edgeClassColor(EdgeClass, const Theme::Tokens &);
QString edgeClassName(EdgeClass);                       // "bare", "fixed", "constraint", "boundary", "single", "triple", "regular"
double gridSpacing(double extent);                      // 1, 2 or 5 x 10^k, largest <= extent/10
void shrinkToward(const double centre[3], double factor, double point[3]);
}
```
- [ ] **Step 1: Failing tests**
```cpp
#include "unit.h"
#include "renderrules.h"
using namespace RenderRules;
UNIT_SUITE(renderRules)
{
    using S = ViewPresentation::Style;
    u.check(rules(S::Engine, false).fills == false && rules(S::Engine, true).fills, "Engine follows hidden-surface flag");
    u.check(rules(S::Engine, true).engineEdges && !rules(S::Engine, true).allEdges, "Engine keeps engine edge rules");
    u.check(rules(S::Shaded, false).fills && !rules(S::Shaded, false).allEdges, "Shaded: fills only");
    u.check(rules(S::ShadedEdges, false).fills && rules(S::ShadedEdges, false).allEdges, "Shaded with edges");
    u.check(!rules(S::Wireframe, true).fills && rules(S::Wireframe, true).allEdges, "Wireframe");
    u.check(rules(S::HiddenLine, false).fillsAsBackground && rules(S::HiddenLine, false).allEdges, "Hidden line");
    u.check(edgeClass(0x40 | 0x10) == EdgeClass::Bare, "BARE wins over FIXED");
    u.check(edgeClass(0x10 | 0x20) == EdgeClass::Fixed, "FIXED wins over CONSTRAINT");
    u.check(edgeClass(0x20 | 0x08) == EdgeClass::Constraint, "CONSTRAINT wins over BOUNDARY");
    u.check(edgeClass(0x08 | 0x04) == EdgeClass::Boundary, "BOUNDARY wins over SINGLE");
    u.check(edgeClass(0x04 | 0x02) == EdgeClass::Single, "SINGLE wins over TRIPLE");
    u.check(edgeClass(0x02) == EdgeClass::Triple && edgeClass(0x01) == EdgeClass::Regular, "TRIPLE, REGULAR");
    u.check(edgeClass(0x100 | 0x01) == EdgeClass::Regular, "label bits ignored");
    u.near(gridSpacing(1), 0.1, 1e-15, "grid 1 -> 0.1"); u.near(gridSpacing(3), 0.2, 1e-15, "grid 3 -> 0.2");
    u.near(gridSpacing(7), 0.5, 1e-15, "grid 7 -> 0.5"); u.near(gridSpacing(0.03), 0.002, 1e-18, "grid 0.03 -> 0.002");
    u.near(gridSpacing(0), 0, 0, "grid 0 -> 0");
    double p[3] = {1, 0, 0}; const double c[3] = {0, 0, 0}; shrinkToward(c, 0.2, p);
    u.near(p[0], 0.8, 1e-15, "shrink by 0.2");
}
```
- [ ] **Step 2: Implement**
```cpp
RenderRules::Style RenderRules::rules(ViewPresentation::Style s, bool hidden)
{
    using S = ViewPresentation::Style;
    switch (s) {
    case S::Engine:      return {hidden, false, false, true};
    case S::Shaded:      return {true, false, false, false};
    case S::ShadedEdges: return {true, false, true, false};
    case S::Wireframe:   return {false, false, true, false};
    case S::HiddenLine:  return {true, true, true, false};
    }
    return {hidden, false, false, true};
}
RenderRules::EdgeClass RenderRules::edgeClass(qint32 t)
{
    t &= 0xFF;                                     // EBITS
    if (t & 0x40) return EdgeClass::Bare;          // BARE_EDGE
    if (t & 0x10) return EdgeClass::Fixed;         // FIXED_EDGE
    if (t & 0x20) return EdgeClass::Constraint;    // CONSTRAINT_EDGE
    if (t & 0x08) return EdgeClass::Boundary;      // BOUNDARY_EDGE
    if (t & 0x04) return EdgeClass::Single;        // SINGLE_EDGE
    if (t & 0x02) return EdgeClass::Triple;        // TRIPLE_EDGE
    return EdgeClass::Regular;
}
double RenderRules::gridSpacing(double extent)
{
    if (!(extent > 0) || !std::isfinite(extent)) return 0;
    const double target = extent / 10, power = std::pow(10.0, std::floor(std::log10(target)));
    for (double m : {5.0, 2.0, 1.0}) if (m * power <= target * (1 + 1e-12)) return m * power;
    return power;
}
void RenderRules::shrinkToward(const double c[3], double f, double p[3])
{
    for (int k = 0; k < 3; ++k) p[k] = c[k] + (1 - f) * (p[k] - c[k]);
}
```
- [ ] **Step 3: Run** — PASS. **Step 4: Commit** — `git commit -m "Add render rules: styles, edge classes, grid spacing, shrink"`

### Task VP3.2: Studio lighting, gradient background, styles and mesh-display options in `SceneRenderer`

**Files:** Modify `gui/scenerenderer.h/.cpp`.

- [ ] **Step 1: Shaders.** Keep the existing program as `legacyProgram`. Add `studioProgram`:

Vertex (GLSL 1.20):
```glsl
attribute vec3 position; attribute vec3 normal; attribute vec3 color; attribute float shaded;
uniform mat4 projection; uniform mat4 modelview; uniform mat4 normals; uniform float pointSize;
varying vec3 rgb; varying vec3 eyeNormal; varying float lit; varying vec3 modelPos;
void main(){
  vec4 eye = modelview*vec4(position,1.0);
  vec3 raw = (normals*vec4(normal,0.0)).xyz;
  float len = length(raw);
  eyeNormal = (len > 0.0) ? raw/len : vec3(0.0,0.0,1.0);
  rgb = color; lit = shaded; modelPos = position;
  gl_PointSize = pointSize;
  gl_Position = projection*eye;
}
```
Fragment:
```glsl
varying vec3 rgb; varying vec3 eyeNormal; varying float lit; varying vec3 modelPos;
uniform vec3 skyColor; uniform vec3 groundColor; uniform vec3 keyDirection; uniform vec3 fillDirection;
uniform float alpha; uniform vec4 clipPlane; uniform float clipping;
uniform float tint; uniform vec3 frontTint; uniform vec3 backTint;
void main(){
  if (clipping > 0.5 && dot(clipPlane.xyz, modelPos) > clipPlane.w) discard;
  vec3 base = (tint > 0.5) ? (gl_FrontFacing ? frontTint : backTint) : rgb;
  vec3 n = normalize(eyeNormal) * (gl_FrontFacing ? 1.0 : -1.0);
  float up = 0.5 - 0.5*n.y;                       // eye y points down the screen (vt3)
  vec3 ambient = mix(groundColor, skyColor, up);
  float key = max(dot(n, keyDirection), 0.0);
  float fill = max(dot(n, fillDirection), 0.0);
  vec3 h = normalize(keyDirection + vec3(0.0,0.0,1.0));
  float spec = pow(max(dot(n, h), 0.0), 32.0) * 0.15;
  vec3 shadedColor = base*(0.35*ambient + 0.65*key + 0.195*fill) + vec3(spec);
  gl_FragColor = vec4(mix(base, shadedColor, lit), alpha);
}
```
Uniforms: `keyDirection = normalize(-0.4, -0.5, 0.75)` (upper-left, toward the viewer), `fillDirection = normalize(0.5, 0.3, 0.6)`, `skyColor = (1,1,1)`, `groundColor = (0.45,0.45,0.5)`, `alpha = 1` (0.3 in X-ray), `clipping = 0` (VP4), `tint` from `orientationTint`. If `studioProgram` fails to link, use `legacyProgram` and set `studioFailure` (shown in the Display panel).
- [ ] **Step 2: Gradient.** When `presentation.gradientBackground` and lighting is Studio, draw a full-window two-triangle quad first with depth test off, colours `viewportTop`/`viewportBottom`; otherwise clear to the existing `(.08,.10,.14)`.
- [ ] **Step 3: Styles in `rebuild()`**: compute `RenderRules::rules(style, display.hiddenSurface)`; fills emitted when `fills`; with `fillsAsBackground` the fill colour is the background bottom token and `lit = 0`; edges: `engineEdges` keeps today's rule; `allEdges` draws every non-CLEAR segment, skipping INVISIBLE_EDGE segments of UNSHOWN facets; UNSHOWN facets are never filled and CLEAR never drawn in any style.
- [ ] **Step 4: Mesh display** in `rebuild()`:
  - Edge classes on: segment colour `edgeClassColor(edgeClass(type))` for non-Regular classes, drawn in a separate range with line width 2 (clamped to `GL_ALIASED_LINE_WIDTH_RANGE`); Regular segments unchanged. Shaded style draws only the non-Regular ranges.
  - Vertex markers: unique `(vertexId, transformIndex)` points into a points range drawn with `GL_POINTS`, `glEnable(0x8642 /* GL_VERTEX_PROGRAM_POINT_SIZE */)`, `pointSize = 5 * devicePixelRatio`.
  - Shrink > 0: before pushing facet corners, group facets by `(facetId, transformIndex)`, centre = mean of all corner points in the group, apply `shrinkToward`.
  - Orientation tint: uniform `tint = 1` with `frontTint/backTint` tokens; engine colours return when off.
  - X-ray: fills drawn last with `glEnable(GL_BLEND)`, `glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)`, `glDepthMask(GL_FALSE)`, `alpha = 0.3`; triangles sorted by ascending view-space x of their centroid when the camera settles (no drag in progress), unsorted during a drag.
  - Grid (space dimension 3 only): lines in the plane `z = low[2]` over `[centre ± extent]`, spacing `gridSpacing(extent)`, every 5th line `gridMajor`, others `gridMinor`; the spacing text goes to the HUD/Display panel.
- [ ] **Step 5: Legend.** When edge classes are on, paint a legend at the bottom right: swatch + `edgeClassName` for each class present in the snapshot.
- [ ] **Step 6:** Display panel notice when a local style overrides an engine flag, e.g. "Display style Shaded overrides the engine's hidden_surface off for this window only".
- [ ] **Step 7: Commit** — `git commit -am "Studio lighting, gradient, visual styles and mesh display options"`

### Task VP3.3: `--verify-visual-styles` route and phase gate

**Files:** Create `gui/verify_visualstyles.cpp`; register; `planning/viewport/validation/VP3.txt`.

- [ ] **Step 1: Route checks** (cube.fe unless stated):
  - Each style × lighting: probe a fill-interior pixel and an edge pixel; Shaded fill present and no regular edges; Wireframe has background at the fill probe; Hidden line: a back edge pixel (behind the front face) shows background.
  - Legacy preset probes equal the VP1 baseline.
  - Studio: a facet facing upper-left is brighter than one facing lower-right (orientation of the lighting is correct).
  - `show_expr facet where id <= 6` sent through the existing Display form: in every style no pixel of the hidden facets' interior is filled.
  - `set facet[1] color red`: the probe inside facet 1 is red-dominant in every style with fills.
  - Edge classes: `fe/mound.fe` shows at least one constraint-class segment; `fe/cat.fe` at least one boundary-class segment; `fe/phelanc.fe` at least one triple-class segment; record the published class counts in the log; if a sample publishes no such class, log it and use `fe/octa.fe` or another sample that does, naming it in `VP3.txt`.
  - Orientation tint: probe facet 1; `reverse_orientation facet[1]`; the probe colour changes between the front and back tint.
  - Shrink 0.2 on `fe/quad.fe`: one engine facet's tessellated triangles shrink toward one shared centre (log the facet's triangle centroids before/after).
  - X-ray: a facet behind another is visible through it (probe differs from opaque).
  - Grid visible below cube; spacing text equals `gridSpacing(extent)`.
  - Performance: orbit frame rate measured as `verify_usability.cpp` measures it, Studio + Shaded with edges, on the 6144- and 98304-facet fixtures: ≥ 60 and ≥ 30 frames/s.
- [ ] **Step 2: Run route; full batch; VP3.txt; STATUS pointer.**
- [ ] **Step 3: Commit** — `git commit -am "VP3 gate: visual styles route and regression batch"`

---

## Phase VP4 — Section plane

### Task VP4.1: `SectionTool` (pure)

**Files:** Create `gui/sectiontool.h`, `gui/sectiontool.cpp`, `gui/tests/test_sectiontool.cpp`; CMake.

**Interfaces:**
```cpp
struct SectionPlane { double normal[3] = {1,0,0}; double offset = 0; };   // keeps normal . x <= offset
namespace Section {
int choosePlane(const QJsonArray &clipCoeff);              // lowest 1..10 whose four coefficients are zero; 0 if none
SectionPlane axisPlane(int axis, const double low[3], const double high[3]);   // through the box centre
SectionPlane flipped(const SectionPlane &);
SectionPlane alignedToView(const double viewDirectionModel[3], const double centre[3]);
QString commitCommands(int plane, const SectionPlane &);  // clip_coeff[k][1..4] := ...; clip_view on
QString offCommand();                                      // clip_view off
bool kept(const SectionPlane &, const double point[3]);
}
```
- [ ] **Step 1: Failing tests**
```cpp
#include "unit.h"
#include "sectiontool.h"
UNIT_SUITE(sectionTool)
{
    QJsonArray clip{QJsonArray{"1","0","0","0.2"}, QJsonArray{"0","0","0","0"}};
    u.check(Section::choosePlane(clip) == 2, "first all-zero plane is chosen");
    u.check(Section::choosePlane(QJsonArray{}) == 1, "no published planes -> plane 1");
    const double low[3] = {0,0,0}, high[3] = {2,4,6};
    const SectionPlane p = Section::axisPlane(2, low, high);
    u.near(p.normal[2], 1, 0, "Z plane normal"); u.near(p.offset, 3, 0, "Z plane through centre");
    u.check(Section::commitCommands(2, p) ==
        "clip_coeff[2][1] := 0; clip_coeff[2][2] := 0; clip_coeff[2][3] := 1; clip_coeff[2][4] := 3; clip_view on",
        "exact commit commands");
    u.check(Section::offCommand() == "clip_view off", "off command");
    const double below[3] = {1,1,1}, above[3] = {1,1,5};
    u.check(Section::kept(p, below) && !Section::kept(p, above), "kept side is normal . x <= offset");
    const SectionPlane f = Section::flipped(p);
    u.check(!Section::kept(f, below) && Section::kept(f, above), "flip swaps sides");
}
```
- [ ] **Step 2: Implement.** `choosePlane` reads each row with `toString().toDouble()` (also accepting numbers); `commitCommands` uses `QString::number(v, 'g', 17)` for each coefficient. `alignedToView`: normal = view direction (toward the viewer) in model coordinates, offset = normal · centre.
- [ ] **Step 3: Run; Step 4: Commit** — `git commit -m "Add section plane tool logic"`

### Task VP4.2: Gizmo, preview and commit

**Files:** Modify `gui/viewport.h/.cpp`, `gui/scenerenderer.cpp`, `gui/shell.cpp` (actions), `gui/display.cpp`.

- [ ] **Step 1:** View > Section plane (checkable, object name `actionSectionPlane`) and the HUD button toggle the tool. Enabling: refuse with a status message when no model, space dimension ≠ 3, or the engine is not at `READY_MAIN`. Otherwise `plane = Section::choosePlane(display.clip_coeff)`; if 0, refuse with "All 10 engine clip planes are in use". Start with `axisPlane(2, low, high)`.
- [ ] **Step 2:** Draw the plane as a translucent quad over the bounding box (transparent pass) with an arrow handle along the normal at the box centre (QPainter overlay). Dragging the handle: pixel motion projected onto the screen direction of the normal, converted to model units through the camera, changes `offset`; the shader uniforms `clipping = 1`, `clipPlane = (normal, offset)` give the local preview; the HUD shows "Section preview - release to apply".
- [ ] **Step 3:** On release: `dispatch(Section::commitCommands(plane, current), "section plane")` then `requestDisplay()`; clear `clipping` when the next snapshot arrives. Off: `dispatch(Section::offCommand(), "section plane")` then `requestDisplay()`. A HUD popup offers X, Y, Z, Align to view, Flip side.
- [ ] **Step 4: Commit** — `git commit -am "Interactive section plane driving the engine clip plane"`

### Task VP4.3: `--verify-section` route and phase gate

- [ ] **Step 1: Route checks**: enable the tool on cube.fe; plane index chosen = 1; drag the handle 60 px; during the drag `clipping` uniform set and History unchanged; on release History gained exactly `Section::commitCommands(1, plane)` text; independent engine typed the same commands then `show`; the two published snapshots' SHA-256 are equal (as `verify_displayentry.cpp` compares snapshots); a probe point removed by the engine (outside the kept side) shows background both in the preview frame and after the engine snapshot; Off sends `clip_view off` and the full cube returns; while `go 2000` runs, enabling is refused and nothing is sent.
- [ ] **Step 2:** Full batch; `VP4.txt`; STATUS pointer. **Step 3: Commit.**

---

## Phase VP5 — Toolbars, HUD and theme

### Task VP5.1: `ActionSpec::icon` and toolbar icons

**Files:** Modify `gui/actions.h`, `gui/actions.cpp`, `gui/actionshell.cpp`, `gui/workflow.cpp`, `gui/shell.cpp`.

- [ ] **Step 1:** Add `QString icon;` to `ActionSpec` (default empty). In `Actions::all()`, after building the list, set icons from one table keyed by action id. Use the ids already in `gui/commands/coverage.csv`; read them from `actions.cpp` for these operations: open model `folder-open`, save snapshot `save`, step `step-forward`, run `play`, stop `square`, force terminate `octagon-x`, refine `grid-2x2`, action search `search`, refresh state `refresh-cw`, restart engine `power`, startup options `sliders-horizontal`, reset layout `layout-dashboard`, focus console `terminal`, fit `maximize`, home `house`, standard views `view-cube`, perspective `camera`, visual style `eye`, lighting `sun`, section `scissors`, X-ray `ghost`, grid `grid-3x3`, screenshot `image`.
- [ ] **Step 2:** Wherever a `QAction` is created from an `ActionSpec` (menus, search results, toolbars), call `action->setIcon(Theme::icon(spec.icon))` when non-empty. The Workflow toolbar uses `Qt::ToolButtonTextBesideIcon` for Run and `Qt::ToolButtonIconOnly` for the rest, each with a tooltip "<title> (<shortcut>)". No action is removed.
- [ ] **Step 3: Commit** — `git commit -am "Icons on registry actions and toolbars"`

### Task VP5.2: Viewport HUD bar

**Files:** Create `gui/viewporthud.h/.cpp`; modify `gui/viewport.cpp`, CMake.

**Interfaces:**
```cpp
class ViewportHud : public QWidget {
public:
    explicit ViewportHud(Viewport *parent);
    void sync(const ViewPresentation &, bool hasModel, int spaceDimension, bool sectionAvailable);
    std::function<void(const QString &command)> triggered;   // "home","fit","zoom_selection","perspective","style:<name>","lighting:<name>","section","xray","grid","edges","vertices","shrink","tint","collapse"
};
```
- [ ] **Step 1:** Child widget of the viewport, re-centred at the bottom in `Viewport::resizeEvent`, rounded translucent background (`Tokens::raised` at 85 percent alpha), `QToolButton`s with icons and tooltips, menus for Standard views, Visual style, Lighting and Display options. Each button calls the same `QAction` as the View menu (so shortcuts and menu paths exist). Hidden in Author mode and while no snapshot; collapse button shrinks it to one button (state in preferences).
- [ ] **Step 2: Commit** — `git commit -am "Viewport HUD bar"`

### Task VP5.3: Theme application, dock title bars, tabs, status bar

**Files:** Modify `gui/main.cpp` (call `Theme::apply(app)`), `gui/shell.cpp` (dock creation helper, status bar), create `gui/docktitle.h/.cpp`; CMake; update routes that find docks by title to use `objectName`.

- [ ] **Step 1:** `Theme::apply`: Fusion style, `QPalette` from tokens, a style sheet limited to dock title bars, tool buttons (4 px radius, 4 px padding), tab bars and the status bar chips. Preferences: Theme ▸ System / Dark / Light.
- [ ] **Step 2:** `DockTitle(QDockWidget *, const QString &icon)`: icon label, title label, float and close `QToolButton`s (`Theme::icon("copy")` for float, `x` for close) with tooltips "Float panel"/"Close panel" and accessible names; installed by the existing dock helper for every dock.
- [ ] **Step 3:** Tabs: `setDocumentMode(true)`; give long dock titles a short form for the tab only through `QDockWidget::setWindowTitle(short)` while keeping `objectName` unchanged; set the long title as `toolTip`. Before changing titles, `grep -n "windowTitle()" gui/verify_*.cpp` and change those lookups to `objectName()`.
- [ ] **Step 4:** Status bar: replace the text summary with chips — engine state (coloured dot plus text), energy, volume residual, counts, camera commit chip (VP2.5) — and an indeterminate `QProgressBar` (object name `busyIndicator`) visible during an execution.
- [ ] **Step 5: Commit** — `git commit -am "Theme, dock title bars, tab labels and status chips"`

### Task VP5.4: `--verify-chrome` route and phase gate

- [ ] **Step 1: Route checks**: launch child GUIs with `--verify-layout` at `QT_SCALE_FACTOR` 1, 1.5, 2 (as `verify_usability.cpp` does) and require their checks to pass with no elided tabs; every `QToolButton` in toolbars and the HUD has a non-empty tooltip and accessible name and its `QAction` has a shortcut or is reachable from a menu; `Theme::contrast` ≥ 4.5 for text/panel and muted/panel in the applied palette for both schemes (switch scheme at run time); `busyIndicator` visible during `go 200` and hidden after; icons non-null on toolbars.
- [ ] **Step 2:** Run `usability` and `layout` routes too — Expected: PASS. Full batch; `VP5.txt`; STATUS pointer. **Step 3: Commit.**

---

## Phase VP6 — Model tree, context menus, hover

### Task VP6.1: Model tree builder (pure)

**Files:** Create `gui/modeltree.h`, `gui/modeltree.cpp` (builder part), `gui/tests/test_modeltree.cpp`; CMake.

**Interfaces:**
```cpp
struct TreeNode { QString key; QString text; QString value; QString kind; QVector<TreeNode> children; };
namespace ModelTree {
// Built only from a published state object (gui/protocol/schema.json): datafile,
// representation, model_type, space_dimension, parameters, constraints,
// boundaries, quantities, method_instances, bodies, counts, symbols.
QVector<TreeNode> build(const QJsonObject &state, const QVector<NamedView> &views);
}
```
Keys: `model`, `parameters/<name>`, `constraints/<n>`, `boundaries/<n>`, `quantities/<name>`, `bodies/<n>`, `elements/<type>`, `procedures/<name>`, `views/<name>`.

- [ ] **Step 1: Failing test** with an inline state object:
```cpp
#include "unit.h"
#include "modeltree.h"
UNIT_SUITE(modelTree)
{
    const auto state = QJsonDocument::fromJson(R"({
      "datafile":"cube.fe","representation":"soapfilm","model_type":"linear","space_dimension":3,
      "parameters":[{"name":"angle","value":"90"}],
      "bodies":[{"id":"1","volume":"1","target_volume":"1","pressure":"5.1"}],
      "counts":{"vertices":8,"edges":12,"facets":6,"bodies":1}
    })").object();
    const auto nodes = ModelTree::build(state, {});
    auto find = [&](const QString &key) -> const TreeNode * {
        std::function<const TreeNode *(const QVector<TreeNode> &)> walk = [&](const QVector<TreeNode> &list) -> const TreeNode * {
            for (const auto &n : list) { if (n.key == key) return &n; if (auto c = walk(n.children)) return c; }
            return nullptr; };
        return walk(nodes); };
    u.check(find("model") && find("model")->text.contains("cube.fe"), "model node names the datafile");
    u.check(find("parameters/angle") && find("parameters/angle")->value == "90", "parameter value verbatim");
    u.check(find("bodies/1") && find("bodies/1")->value.contains("5.1"), "body shows published pressure");
    u.check(find("elements/facets") && find("elements/facets")->value == "6", "facet count");
    u.check(!find("procedures/x"), "nothing invented");
}
```
Adjust the field names in the fixture to the exact shapes in `gui/protocol/schema.json` before implementing (the test must use the published shapes).
- [ ] **Step 2: Implement `build`.** **Step 3: Run; Step 4: Commit.**

### Task VP6.2: Live tree dock, context menus, hover

**Files:** Modify `gui/shell.cpp` (replace the fixture Model tree), create `gui/contextmenus.cpp`, modify `gui/viewport.cpp`, `gui/shell.h`; CMake.

- [ ] **Step 1: Tree.** Replace the phase-03 fixture `QTreeWidget` content with `ModelTree::build(engine->stateValues, presentation.views)`; update in place on each state: index existing items by `key`, update text/value, insert new, remove missing, keep expansion and selection. Double-click: parameters → focus the Model panel field; bodies → Model panel body row; quantities → Analysis quantities; elements → Selection browser of that type; procedures → the procedure form; views → restore the view. The tree sends nothing by itself.
- [ ] **Step 2: Context menus** (`contextmenus.cpp`): right click without drag → `Navigation::classifyClick == ContextMenu`. On an element: run the same pick and confirmation path as a left click, then build a `QMenu` from the functions the Selection, Mesh and Model panels already call for selection-scoped operations (Inspect, Zoom to, Refine, Equiangulate, Delete, Dissolve, Set/Unset fixed, Set colour, Pop), each enabled only when its capability is available and the selection is confirmed. On empty space: Standard views, Fit, Home, Set current as Home, Save view…, Visual style, Perspective, Grid, Section, Copy view image (copies `grabFramebuffer()` to the clipboard). Tree items: their panel's actions.
- [ ] **Step 3: Hover.** Mouse move with no buttons stores the position and requests an update; at most one `pickAt` per painted frame computes `hover`; the renderer draws hovered primitives in `Tokens::hover` (like the highlight, thinner); after 400 ms still, `QToolTip::showText` with e.g. "edge 7 - boundary - copy 2" (`elementIndexText`, `edgeClassName`, transform index). Off while dragging, in Author mode, without a snapshot. Measure the median `pickAt` time on the 98304-facet fixture; if above 8 ms, add a screen-space bucket grid (16 px cells of primitive indices, rebuilt when the camera settles) used by both hover and click.
- [ ] **Step 4: Commit** — `git commit -am "Live Model tree, context menus and hover pre-highlight"`

### Task VP6.3: `--verify-model-tree` route and phase gate

- [ ] **Step 1: Route checks**: after `angle := 45` typed in the console (mound.fe) the tree's `parameters/angle` reads 45; after `r` the facet count node equals the published count; expansion of the Parameters node survives an update; right click on an edge offers Refine, and choosing it sends the same command text as the Mesh panel's selection-scoped Refine; after `load` the old selection's context action is refused with the existing stale-selection reason; hover result equals `pickAt` of a click at 20 sampled pixels; hover median time on 98304 facets ≤ 8 ms (log the value).
- [ ] **Step 2:** Full batch; `VP6.txt`; STATUS pointer. **Step 3: Commit.**

---

## Phase VP7 — Release refresh

### Task VP7.1: Documentation, package, full matrix

**Files:** `gui/README.md`, `gui/user-guide.html`, `CLAUDE.md`, `gui/AGENTS.md`, `packaging/windows/NOTICES.txt`, `planning/gui/release-checklist.md`, `planning/viewport/validation/VP7.txt`.

- [ ] **Step 1:** `gui/README.md`: a "Viewport and navigation (viewport plan)" section — presets table, keys, cube, perspective display-only rule, styles, mesh display, section plane, HUD. `gui/user-guide.html`: a "Navigating and presenting the model" chapter with the same tables. `CLAUDE.md` GUI structure bullet: add `presentation.cpp`, `scenerenderer.cpp`, `navigation*.cpp`, `viewcube.cpp`, `sectiontool.cpp`, `viewporthud.cpp`, `theme.cpp`, `modeltree.cpp`, `contextmenus.cpp` and the `evolver-gui-unit` target. `gui/AGENTS.md`: unit tests run with `ctest -R gui-unit`; Legacy pinning rule for pixel routes.
- [ ] **Step 2:** Rebuild the installer with `packaging/windows/stage.ps1`; confirm `Qt6Svg.dll`, `iconengines/qsvgicon.dll` and `imageformats/qsvg.dll` are staged; run `selftest.ps1` in an ASCII and a Unicode path; record hashes in `release-checklist.md` under a new "Viewport refresh" section.
- [ ] **Step 3:** Full regression batch (now 100 routes), `24-numerical.py` (engine unchanged; expect identical), protocol tests, CLI smoke; `VP7.txt` lists every result.
- [ ] **Step 4: Commit** — `git commit -am "VP7: documentation, package refresh and full matrix"`
