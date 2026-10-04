# Fluid modeler Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Design workspace where a fluids engineer builds capillary problems from parametric primitives and sketches, and a generator that emits ordinary Evolver datafiles with exact contact-line integrals, a solve program and engineering results.

**Architecture:** A GUI-owned `Fluid::FluidDesign` document (`.evfd`) is evaluated into faces with exact surface types, meshed, classified (free, wetted, corner, pinned) and compiled by `Fluid::Generator` into the existing `Authoring::ModelDocument` and `Authoring::ProgramDocument`, so Preview, Apply, source maps and validation are the V02–V13 machinery. Wall fields come from a small symbolic polynomial/Fourier module. The engine stays the numerical authority; physics gates compare against known solutions.

**Tech Stack:** C++17, Qt 6.8.3 (Widgets, OpenGLWidgets, Svg), MinGW-w64 GCC 13.1.0, vendored mapbox `earcut.hpp` (ISC), Evolver named quantities (`edge_vector_integral`, `facet_vector_integral`, `edge_length`), the `evolver-gui-unit` harness from viewport plan VP1.1.

**Spec:** [2026-10-04-fluid-modeler-design.md](2026-10-04-fluid-modeler-design.md) (MD-1..MD-11, D-143). Companion: [viewport plan](../viewport/2026-10-04-modeling-viewport-plan.md).

## Global Constraints

- Walls are constraints; wetted faces are never meshed; wetting, omitted-face volume and omitted-face gravity always use contact-line integrals (MD-1).
- Wettable surfaces: plane, cylinder, sphere, cone; torus faces refuse wetting (MD-4). Contact lines crossing wall-wall corners are refused; fully wetted corner curves contribute constants.
- Design expressions are evaluated only with `Authoring::ModelDocument::advisoryValue()`; runtime physical inputs are emitted as `PARAMETER`s (MD-2).
- No booleans; liquids nest or touch along exactly coincident faces (MD-6).
- Gravity is a generated `facet_vector_integral` energy per body, any direction; `gravity_constant 0` (MD-8). Volumes: built-in bodies, `symmetric_content`, wall content integrals, `volconst` (MD-9). Wetting: one `edge_vector_integral` instance per (body, wall); opposite orientation uses a negated twin instance, never a `-` suffix (MD-10).
- `.evfd` JSON: `kind: "evolver-fluid-design"`, `format_version: 1`; generated `.fe` first line `// evolver-fluid-design <id> sha256 <hex>` (MD-11).
- Design camera is GUI-local and never committed (MD-7).
- Internal units SI; generated model nondimensional with `sigma0` (first liquid vs ambient) and `L0` (capillary length when gravity is on and finite, else cube root of total liquid volume).
- No engine, bridge or protocol change; every command through `Shell::dispatch`; new operations are `ActionSpec`s.
- Gates as D-142: one real-window route per phase + full regression batch; summary `planning/fluid/validation/FMn.txt`; tolerances recorded at first run, widening needs a written reason.
- `earcut.hpp` licence in `packaging/windows/NOTICES.txt`; fluid library values carry a `source` string.
- List every new `.cpp` in `gui/CMakeLists.txt`.

## Review Focus

1. **Gravity on with no wall supporting a liquid** — expect an error diagnostic "liquid <name> has no support under gravity" and no generation. Test: FM1.8 unit "unsupported liquid refused".
2. **Contact angle at or outside 0 and 180 degrees, or near them** — expect refusal outside (0, 180) and a warning below 10 or above 170 degrees. Test: FM1.8 unit "contact angle limits".
3. **Unit slips (density typed in g/cm^3 while the design uses kg/m^3)** — expect the Fluid tab to show the derived Bond number and capillary length live, and a warning when Bond > 100 or < 1e-6. Test: FM1.2 unit "bond warnings" and FM2.5 route check.
4. **Undefined or circular design parameters** — expect a diagnostic naming the parameter and no generation. Test: FM1.3 unit "circular parameter".
5. **Mesh size wildly wrong for the geometry** — expect a diagnostic when the smallest face has fewer than 4 edges across, or the estimated facet count exceeds 200000. Test: FM1.7 unit "mesh size diagnostics".
6. **A future `.evfd` version** — expect refusal to open with "made by a newer version (format N)". Test: FM1.1 unit "future format refused".

---

## Shared commands

Use the viewport plan's "Shared commands" and "Registering a route" sections (same build directory `build-21-gui`, same environment, same unit and route invocations). The unit executable is `build-21-gui/gui/bin/evolver-gui-unit.exe <suite>`. Fluid sources live in `gui/fluid/`; add each to both `evolver-gui` and `evolver-gui-unit` (`target_sources`) unless it needs widgets or GL.

Generated-model engine checks in routes use a second engine started as `gui/verify_cameracommands.cpp` does, loading the generated `.fe` written to the route directory.

---

## Phase FM1 — Core document, fields, mesher and generator

### Task FM1.1: `FluidDesign` document and `.evfd` I/O

**Files:** Create `gui/fluid/fluiddesign.h`, `gui/fluid/fluiddesign.cpp`, `gui/tests/test_fluiddesign.cpp`; CMake (both targets; the unit target also needs `authoring/modeldocument.cpp` and the authoring sources it links against — add `authoring/*.cpp` files named by the linker errors).

**Interfaces:**
```cpp
namespace Fluid {
using Id = Authoring::AuthorId;
struct Vec3Expr { QString x = "0", y = "0", z = "0"; };
struct Units { QString length = "mm", tension = "mN/m", density = "kg/m^3", pressure = "Pa", force = "uN"; };
struct DesignParameter { Id id; QString name, expression; bool runtime = false; };
struct FluidSpec { Id id; QString name, tension, density, source; bool ambient = false; };   // expressions in design units
struct InterfaceTension { Id a, b; QString tension; };
enum class Role { Liquid, Gas, Wall, PinnedEdge, Ghost };
enum class FeatureKind { Box, Cylinder, Sphere, SphericalCap, Plate, Rod, Ring, CylinderTank, BoxTank, Extrude, Revolve };
struct Feature {
    Id id; QString name; FeatureKind kind = FeatureKind::Box; Role role = Role::Liquid;
    Id fluid;                                  // Liquid and Gas
    QMap<QString, QString> dims;               // kind-specific keys (FM1.6 table)
    Vec3Expr origin; Vec3Expr rotationAxis{"0", "0", "1"}; QString rotationDegrees = "0";
    Id sketch; QString distance; bool symmetric = false;      // Extrude
    QString revolveDegrees = "360"; int axisEntity = -1;      // Revolve
    bool suppressed = false;
    QString meshLength;                        // optional override
    QString gasModel = "fixed_volume";         // Gas: fixed_volume | ideal_gas
    bool convex = false;                       // Wall: CONVEX gap energy
    QString variableOffset;                    // Wall: design parameter name moved by virtual work, or empty
};
struct ContactAngle { Id fluid, wall; QString degrees; };
struct Gravity { bool enabled = true; QString magnitude = "9.80665"; Vec3Expr direction{"0", "0", "-1"}; };
struct MeshSettings { QString targetLength = "0.25"; QString order = "linear"; };
struct StudySettings { int refinements = 3; int iterations = 20; QString tolerance = "1e-7"; };
struct Sketch;                                 // FM5.1
class FluidDesign {
public:
    static constexpr int FormatVersion = 1;
    Id id; QString name;
    Units units;
    QVector<DesignParameter> parameters;
    QVector<FluidSpec> fluids;
    QVector<InterfaceTension> tensions;
    QVector<Feature> features;
    QVector<Sketch> sketches;                  // empty until FM5
    QVector<ContactAngle> angles;
    Gravity gravity; MeshSettings mesh; StudySettings study;
    static FluidDesign empty();                // air ambient + water liquid, units mm
    QJsonObject toJson() const;
    static std::optional<FluidDesign> fromJson(const QJsonObject &, QString *error);
    QByteArray serialize() const;              // QJsonDocument::Indented of toJson()
    QString sha256Hex() const;                 // of serialize()
    const FluidSpec *fluid(const Id &) const;
    const Feature *feature(const Id &) const;
    const FluidSpec *ambient() const;
};
}
```
(`Sketch` is declared in FM5.1; until then `fluiddesign.h` holds `struct Sketch { Id id; QJsonObject raw; };` which FM5.1 replaces.)

- [ ] **Step 1: Failing tests**
```cpp
#include "unit.h"
#include "fluid/fluiddesign.h"
using namespace Fluid;
UNIT_SUITE(fluidDesignJson)
{
    FluidDesign d = FluidDesign::empty();
    u.check(d.ambient() && d.ambient()->name == "Air", "empty design has an Air ambient");
    Feature plate; plate.id = Authoring::newAuthorId(); plate.name = "Plate"; plate.kind = FeatureKind::Plate;
    plate.role = Role::Wall; plate.dims = {{"width", "10"}, {"depth", "10"}, {"thickness", "1"}};
    plate.origin = {"0", "0", "-1"};
    d.features.append(plate);
    QString error;
    const auto back = FluidDesign::fromJson(d.toJson(), &error);
    u.check(back.has_value() && error.isEmpty(), "round trip parses");
    u.check(back && back->serialize() == d.serialize(), "round trip is byte-identical");
    u.check(d.toJson().value("kind").toString() == "evolver-fluid-design", "kind key");
    u.check(d.toJson().value("format_version").toInt() == 1, "format version 1");
    QJsonObject future = d.toJson(); future["format_version"] = 2;
    u.check(!FluidDesign::fromJson(future, &error) && error.contains("newer version"), "future format refused");
    QJsonObject wrong = d.toJson(); wrong["kind"] = "evolver-gui-workspace";
    u.check(!FluidDesign::fromJson(wrong, &error), "other kinds refused");
    u.check(d.sha256Hex().size() == 64, "sha256 hex");
}
```
- [ ] **Step 2: Run** — compile failure. **Step 3: Implement** with fixed key names (snake_case of the field names; enums as lower-case words: `liquid gas wall pinned_edge ghost`, `box cylinder sphere spherical_cap plate rod ring cylinder_tank box_tank extrude revolve`). `empty()` creates fluids Air (`density 1.204`, ambient, source "CRC Handbook of Chemistry and Physics") and Water (`tension 72.8`, `density 998.2`, source as the library). `fromJson` refuses: missing/other kind; `format_version` > 1 with "This design was made by a newer version (format N)"; malformed arrays with the key name.
- [ ] **Step 4: Run** — PASS. **Step 5: Commit** — `git add gui/fluid gui/tests/test_fluiddesign.cpp gui/CMakeLists.txt; git commit -m "Add FluidDesign document and .evfd JSON"`

### Task FM1.2: Units, fluid library, scales and analytic oracles

**Files:** Create `gui/fluid/units.h/.cpp`, `gui/fluid/fluids.json`, `gui/fluid/oracles.h/.cpp` (test oracles, also used by routes), `gui/tests/test_units.cpp`; add `fluids.json` to the resources (`qt_add_resources(evolver-gui fluid PREFIX "/fluid" BASE fluid FILES fluid/fluids.json)`).

**Interfaces:**
```cpp
namespace Fluid {
enum class Quantity { Length, Tension, Density, Pressure, Force, Acceleration, Energy, Area, Volume };
double toSI(Quantity, const QString &unit, double value);       // throws nothing; NaN on unknown unit
double fromSI(Quantity, const QString &unit, double value);
QStringList unitsFor(Quantity);
struct LibraryFluid { QString name; double tension, density; QString temperature, source; };
QVector<LibraryFluid> library();                                 // from :/fluid/fluids.json
struct Scales { double sigma0, L0, g; bool capillary; };
Scales scales(double sigma0, double rhoLiquid, double rhoAmbient, double g, bool gravityOn, double totalVolume);
double bond(double deltaRho, double g, double L0, double sigma0);
QStringList bondWarnings(double bond);                           // > 100 or < 1e-6
struct CapSolution { double R, height, footprint, energy, pressure; };
CapSolution sphericalCap(double volume, double thetaDegrees);   // sigma = 1, no gravity
struct MeniscusSolution { double capRadius, sagitta, contactHeight, energy, pressure; };
MeniscusSolution tubeMeniscus(double tubeRadius, double volume, double thetaDegrees);   // concave (theta < 90)
}
```
Unit factors to SI: length `mm` 1e-3, `cm` 1e-2, `m` 1; tension `mN/m` 1e-3, `dyn/cm` 1e-3, `N/m` 1; density `kg/m^3` 1, `g/cm^3` 1000; pressure `Pa` 1, `kPa` 1000, `dyn/cm^2` 0.1; force `uN` 1e-6, `mN` 1e-3, `N` 1, `dyn` 1e-5; acceleration `m/s^2` 1, `cm/s^2` 0.01; energy `J` 1, `uJ` 1e-6, `erg` 1e-7; area = length², volume = length³.

`fluids.json` (spec section 5 values): Water 0.0728 N/m / 998.2 kg/m^3 (20 C); Ethanol 0.0223 / 789.3 (20 C); Glycerol 0.0634 / 1261 (20 C); Mercury 0.4855 / 13534 (25 C); Silicone oil 10 cSt 0.0201 / 935 (25 C, "Typical manufacturer data sheet"); Solder Sn-Pb 0.46 / 8000 ("fe/column.fe example values"); Air density 1.204 (20 C). Before committing, check each CRC value against the CRC Handbook and correct both this file and the spec table if they differ.

- [ ] **Step 1: Failing tests**
```cpp
#include "unit.h"
#include "fluid/units.h"
#include "fluid/oracles.h"
using namespace Fluid;
UNIT_SUITE(fluidUnits)
{
    u.near(toSI(Quantity::Length, "mm", 2.5), 0.0025, 1e-18, "mm to m");
    u.near(fromSI(Quantity::Pressure, "kPa", 1500), 1.5, 1e-15, "Pa to kPa");
    u.near(toSI(Quantity::Tension, "dyn/cm", 72.8), 0.0728, 1e-15, "dyn/cm to N/m");
    u.near(toSI(Quantity::Volume, "mm", 1), 1e-9, 1e-24, "mm^3 to m^3");
    u.check(std::isnan(toSI(Quantity::Length, "furlong", 1)), "unknown unit is NaN");
    const auto water = library().value(0);
    u.check(water.name == "Water" && !water.source.isEmpty(), "library has cited water");
    const Scales s = scales(0.0728, 998.2, 1.204, 9.80665, true, 1e-9);
    u.near(s.L0, std::sqrt(0.0728 / ((998.2 - 1.204) * 9.80665)), 1e-15, "capillary length");
    u.near(bond(998.2 - 1.204, 9.80665, s.L0, 0.0728), 1.0, 1e-12, "Bond number is 1 at the capillary length");
    const Scales z = scales(0.0728, 998.2, 1.204, 9.80665, false, 8e-9);
    u.near(z.L0, 2e-3, 1e-15, "no gravity: cube root of volume");
    u.check(!bondWarnings(1e3).isEmpty() && !bondWarnings(1e-9).isEmpty() && bondWarnings(0.5).isEmpty(), "bond warnings");
}
UNIT_SUITE(fluidOracles)
{
    const CapSolution h = sphericalCap(1.0, 90);
    u.near(h.R, std::cbrt(3 / (2 * M_PI)), 1e-15, "hemisphere radius");
    u.near(h.height, h.R, 1e-15, "hemisphere height");
    u.near(h.footprint, h.R, 1e-15, "hemisphere footprint");
    u.near(h.energy, 2 * M_PI * h.R * h.R, 1e-13, "hemisphere energy");
    u.near(h.pressure, 2 / h.R, 1e-15, "hemisphere pressure");
    const CapSolution s = sphericalCap(1.0, 60);
    const double c = 0.5;
    u.near(M_PI * std::pow(s.R, 3) * (2 - 3 * c + c * c * c) / 3, 1.0, 1e-13, "60 degree cap volume");
    const MeniscusSolution m = tubeMeniscus(1.0, 2.0, 60);
    u.near(m.capRadius, 2.0, 1e-15, "meniscus radius a/cos(theta)");
    u.near(m.pressure, -2 * 0.5 / 1.0, 1e-15, "meniscus pressure");
}
```
- [ ] **Step 2: Implement**
```cpp
Fluid::CapSolution Fluid::sphericalCap(double volume, double thetaDegrees)
{
    const double t = thetaDegrees * M_PI / 180, c = std::cos(t), s = std::sin(t);
    const double R = std::cbrt(3 * volume / (M_PI * (2 - 3 * c + c * c * c)));
    return {R, R * (1 - c), R * s, 2 * M_PI * R * R * (1 - c) - c * M_PI * R * R * s * s, 2 / R};
}
Fluid::MeniscusSolution Fluid::tubeMeniscus(double a, double volume, double thetaDegrees)
{
    // Concave cap (theta < 90): radius a/cos(theta), sagitta Rc(1 - sin(theta)).
    const double t = thetaDegrees * M_PI / 180, c = std::cos(t), s = std::sin(t);
    const double Rc = a / c, h = Rc * (1 - s);
    const double capVolume = M_PI * h * (3 * a * a + h * h) / 6;
    const double H = (volume + capVolume) / (M_PI * a * a);
    const double energy = M_PI * (a * a + h * h) - c * 2 * M_PI * a * H;     // floor constant excluded
    return {Rc, h, H, energy, -2 * c / a};
}
Fluid::Scales Fluid::scales(double sigma0, double rhoL, double rhoA, double g, bool gravityOn, double totalVolume)
{
    const double drho = rhoL - rhoA;
    if (gravityOn && g > 0 && drho > 0) return {sigma0, std::sqrt(sigma0 / (drho * g)), g, true};
    return {sigma0, std::cbrt(totalVolume), g, false};
}
double Fluid::bond(double drho, double g, double L0, double sigma0) { return drho * g * L0 * L0 / sigma0; }
```
- [ ] **Step 3: Run; Step 4: Commit** — `git commit -m "Fluid units, cited fluid library, scales and analytic oracles"`

### Task FM1.3: Design evaluator

**Files:** Create `gui/fluid/evaluator.h/.cpp`, `gui/tests/test_evaluator.cpp`.

**Interfaces:**
```cpp
namespace Fluid {
class Evaluator {
public:
    explicit Evaluator(const FluidDesign &);               // builds an Authoring::ModelDocument holding the parameters
    std::optional<double> value(const QString &expression, QString *why) const;   // design units
    std::optional<double> length(const QString &expression, QString *why) const;  // SI metres
    QStringList diagnostics() const;                       // undefined, circular, non-numeric parameters
};
}
```
- [ ] **Step 1: Failing tests**
```cpp
#include "unit.h"
#include "fluid/evaluator.h"
using namespace Fluid;
UNIT_SUITE(fluidEvaluator)
{
    FluidDesign d = FluidDesign::empty();
    d.parameters = {{Authoring::newAuthorId(), "r", "3", false}, {Authoring::newAuthorId(), "h", "2*r+1", false}};
    Evaluator e(d); QString why;
    u.near(e.value("h", &why).value_or(NAN), 7, 0, "parameter defined from another parameter");
    u.near(e.value("sqrt(r^2+16)", &why).value_or(NAN), 5, 1e-15, "functions and powers");
    u.near(e.length("h", &why).value_or(NAN), 0.007, 1e-18, "length in metres (mm design)");
    u.check(!e.value("q+1", &why) && why.contains("q"), "undefined name refused and named");
    d.parameters = {{Authoring::newAuthorId(), "a", "b+1", false}, {Authoring::newAuthorId(), "b", "a+1", false}};
    Evaluator c(d);
    u.check(!c.value("a", &why) && c.diagnostics().join(" ").contains("circular"), "circular parameter");
}
```
- [ ] **Step 2: Implement.** Copy design parameters into `Authoring::ModelDocument::parameters` (`Parameter{authorId, name, value}`) and call `advisoryValue(expression)`. Before that, detect cycles with a DFS over identifiers found by `QRegularExpression("[A-Za-z_][A-Za-z_0-9]*")` that name parameters (diagnostic "circular parameter definition: a -> b -> a"); report undefined identifiers that are not math functions or `pi`/`e` (diagnostic "undefined name q"). `length()` multiplies by `toSI(Quantity::Length, units.length, 1)`.
- [ ] **Step 3: Run; Step 4: Commit** — `git commit -m "Design expression evaluator on the advisory evaluator"`

### Task FM1.4: Symbolic polynomials and Fourier coefficients

**Files:** Create `gui/fluid/poly.h/.cpp`, `gui/tests/test_poly.cpp`.

**Interfaces:**
```cpp
namespace Fluid {
// Sparse polynomial in n variables, exponent vector -> coefficient.
struct Poly {
    int n = 0;
    QMap<QVector<int>, double> terms;
    static Poly zero(int n); static Poly constant(int n, double c); static Poly var(int n, int i);
    Poly operator+(const Poly &) const; Poly operator-(const Poly &) const;
    Poly operator*(const Poly &) const; Poly operator*(double) const;
    Poly integrate(int i) const;                         // antiderivative in variable i, zero constant
    Poly compose(const QVector<Poly> &replacement) const; // variable i -> replacement[i] (all with the same n)
    Poly reducePower(int i, int power, const Poly &by) const;   // v_i^power -> by (e.g. F^2 -> R^2 - s^2)
    double evaluate(const QVector<double> &at) const;
    QString text(const QStringList &names) const;        // "+1.5*x^2*y ..." with %.17g, "0" when empty
    void prune(double tolerance = 0);                    // drop |c| <= tolerance
};
// Trigonometric polynomial in phi with Poly coefficients: sum over m >= 0 of c_m cos(m phi) + s_m sin(m phi).
struct TrigPoly {
    int n = 0;
    QMap<int, std::pair<Poly, Poly>> modes;               // m -> (cos coefficient, sin coefficient)
    static TrigPoly constant(const Poly &); static TrigPoly cosPhi(int n); static TrigPoly sinPhi(int n);
    TrigPoly operator+(const TrigPoly &) const; TrigPoly operator*(const TrigPoly &) const;   // product to sum
    TrigPoly operator*(const Poly &) const;
    Poly mean() const;                                    // mode 0 cosine coefficient
    TrigPoly zeroMeanIntegral() const;                    // integral over phi of the m > 0 part
};
}
```
- [ ] **Step 1: Failing tests**
```cpp
#include "unit.h"
#include "fluid/poly.h"
using namespace Fluid;
UNIT_SUITE(fluidPoly)
{
    const Poly x = Poly::var(2, 0), y = Poly::var(2, 1);
    const Poly p = (x * x * 3.0 + y * 2.0) * (x + Poly::constant(2, 1));
    u.near(p.evaluate({2, 5}), (12 + 10) * 3, 1e-12, "multiply and evaluate");
    u.near(p.integrate(0).evaluate({1, 0}) - p.integrate(0).evaluate({0, 0}), 3.0 / 4 + 1, 1e-15,
           "integrate x: 3x^3+3x^2 from 0 to 1 at y=0");
    const Poly c = (x * y).compose({x + y, x - y});
    u.near(c.evaluate({3, 1}), 8, 1e-15, "compose (x+y)(x-y)");
    const Poly F = Poly::var(2, 1), s = Poly::var(2, 0);
    const Poly r = (F * F * F).reducePower(1, 2, Poly::constant(2, 4) - s * s);
    u.near(r.evaluate({1, std::sqrt(3.0)}), std::pow(3.0, 1.5), 1e-12, "F^3 with F^2 = 4 - s^2");
    const TrigPoly cc = TrigPoly::cosPhi(1) * TrigPoly::cosPhi(1);
    u.near(cc.mean().evaluate({0}), 0.5, 1e-15, "mean of cos^2 is 1/2");
    const TrigPoly i = (TrigPoly::cosPhi(1) * TrigPoly::sinPhi(1)).zeroMeanIntegral();   // sin(2phi)/2 -> -cos(2phi)/4
    u.near(i.modes.value(2).first.evaluate({0}), -0.25, 1e-15, "integral of cos*sin");
    u.check(x.text({"x", "y"}) == "1*x", "text spelling");
}
```
- [ ] **Step 2: Implement.** Product to sum: `cos a cos b = (cos(a-b) + cos(a+b))/2`, `sin a sin b = (cos(a-b) - cos(a+b))/2`, `sin a cos b = (sin(a+b) + sin(a-b))/2`, with `sin(-m) = -sin(m)`, `cos(-m) = cos(m)`. Integral: `cos(m) -> sin(m)/m`, `sin(m) -> -cos(m)/m` for m > 0, mode 0 dropped. `text()` writes terms in map order as `+c*v^k*...` with `QString::number(c, 'g', 17)`, `v^1` as `v`, leading `+` removed.
- [ ] **Step 3: Run; Step 4: Commit** — `git commit -m "Symbolic polynomial and Fourier helpers for wall fields"`

### Task FM1.5: Plane wall fields

**Files:** Create `gui/fluid/wallfields.h/.cpp`, `gui/tests/test_wallfields.cpp`.

**Interfaces:**
```cpp
namespace Fluid {
struct Vec3 { double x = 0, y = 0, z = 0; };
struct PlaneFrame { Vec3 origin, eu, ev, n; };          // n = eu x ev = liquid outward normal (into the wall)
// A field w with curl w . n = density on the plane, as Evolver integrand text in x, y, z.
struct FieldText { QString c[3]; Poly p[3]; };          // text for Evolver, Poly in (x, y, z) for numerics
enum class Density { Wetting, Content, Gravity };       // 1, (x . n)/3, -((g . x)^2/2)(g . n)
FieldText planeField(Density, const PlaneFrame &, const Vec3 &gravityUnit);
// Numerical helpers used by tests and the generator's constants:
double lineIntegral(const FieldText &, const Vec3 &a, const Vec3 &b);            // 8-point Gauss-Legendre
double densityAt(Density, const Vec3 &x, const Vec3 &n, const Vec3 &g);
}
```
Field construction: density as a `Poly` in (x, y, z) — wetting `1`; content `(x n_x + y n_y + z n_z)/3`; gravity `-(g.x)^2/2 * (g.n)`. Compose with `x = o + u eu + v ev` to a `Poly` in (u, v); `P = integrate(u)`; compose back with `u = eu.(x - o)`, `v = ev.(x - o)`; field `w = P * ev` (three component texts). The emitted text uses Evolver's `x`, `y`, `z`. `lineIntegral` evaluates `FieldText::p`, never the text. (Revolution fields in FM3.1 are not polynomial in x, y, z; for them `FieldText::p` is empty and FM3.1 adds `std::function<Vec3(const Vec3 &)> evaluate` to `FieldText`, used by `lineIntegral` when set.)

- [ ] **Step 1: Failing test (exact Stokes on triangles in tilted planes)**
```cpp
#include "unit.h"
#include "fluid/wallfields.h"
using namespace Fluid;
static Vec3 add(Vec3 a, Vec3 b, double t = 1) { return {a.x + t * b.x, a.y + t * b.y, a.z + t * b.z}; }
UNIT_SUITE(planeFields)
{
    // Tilted plane through (0.3,-0.2,0.5): orthonormal eu, ev, n = eu x ev.
    const double s = 1 / std::sqrt(2.0);
    const PlaneFrame f{{0.3, -0.2, 0.5}, {s, 0, s}, {0, 1, 0}, {-s, 0, s}};
    const Vec3 g{0.2, -0.3, -std::sqrt(1 - 0.13)};
    for (Density d : {Density::Wetting, Density::Content, Density::Gravity}) {
        const FieldText w = planeField(d, f, g);
        // Triangle counter-clockwise about n.
        const Vec3 a = add(f.origin, f.eu, 0.1), b = add(add(f.origin, f.eu, 1.2), f.ev, 0.3), c = add(add(f.origin, f.eu, 0.4), f.ev, 1.1);
        const double circulation = lineIntegral(w, a, b) + lineIntegral(w, b, c) + lineIntegral(w, c, a);
        // Area integral: 4^5 subtriangles, 3-point midpoint rule (exact for degree 2 per subtriangle).
        double area = 0;
        std::function<void(Vec3, Vec3, Vec3, int)> split = [&](Vec3 p, Vec3 q, Vec3 r, int depth) {
            if (depth == 0) {
                const Vec3 pq = add(p, add(q, p, -1), 0.5), qr = add(q, add(r, q, -1), 0.5), rp = add(r, add(p, r, -1), 0.5);
                const Vec3 e1 = add(q, p, -1), e2 = add(r, p, -1);
                const double cx = e1.y * e2.z - e1.z * e2.y, cy = e1.z * e2.x - e1.x * e2.z, cz = e1.x * e2.y - e1.y * e2.x;
                const double A = 0.5 * std::sqrt(cx * cx + cy * cy + cz * cz);
                area += A / 3 * (densityAt(d, pq, f.n, g) + densityAt(d, qr, f.n, g) + densityAt(d, rp, f.n, g));
                return;
            }
            const Vec3 pq = add(p, add(q, p, -1), 0.5), qr = add(q, add(r, q, -1), 0.5), rp = add(r, add(p, r, -1), 0.5);
            split(p, pq, rp, depth - 1); split(pq, q, qr, depth - 1); split(rp, qr, r, depth - 1); split(pq, qr, rp, depth - 1);
        };
        split(a, b, c, 5);
        u.near(circulation, area, 1e-12 * qMax(1.0, std::fabs(area)),
               QString("Stokes exact on a tilted plane, density %1").arg(int(d)));
    }
}
```
- [ ] **Step 2: Implement.** **Step 3: Run** — PASS. **Step 4: Commit** — `git commit -m "Exact plane wall fields for wetting, content and gravity"`

### Task FM1.6: Feature geometry (primitives)

**Files:** Create `gui/fluid/geometry.h/.cpp`, `gui/tests/test_geometry.cpp`.

**Interfaces:**
```cpp
namespace Fluid {
enum class SurfaceType { Plane, Cylinder, Sphere, Cone, Torus };
struct Surface {
    SurfaceType type = SurfaceType::Plane;
    Vec3 point, axis;            // plane: point + normal (axis); cylinder/cone/sphere/torus: centre c0 + axis
    double radius = 0, k = 0, s0 = 0, minor = 0;   // cylinder R; cone rho = k (s - s0); torus major R + minor r
};
struct Loop { QVector<Vec3> points; QVector<int> curveKind; };   // polyline samples + 0 line / 1 circular arc per segment
struct Face { Id feature; int index = 0; Surface surface; QVector<Loop> loops; Vec3 outward; bool outwardAway = true; };
struct Solid { Id feature; Role role; QVector<Face> faces; double volume = 0; };   // volume in SI (m^3)
QVector<Solid> evaluate(const FluidDesign &, QStringList *diagnostics);            // suppressed features skipped
}
```
Dimension keys (design length units): Box `width depth height` (origin = centre of the bottom face); Cylinder/Rod `radius height` (axis +Z through origin, bottom at origin); Sphere `radius` (centre at origin); SphericalCap `radius contact_angle` or `base_radius height` (base disk in z = 0 centred at origin, cap above); Plate `width depth thickness` (top face at origin plane z = 0); Ring `radius` (circle in z = 0); CylinderTank `radius height wall` (inner floor at z = 0); BoxTank `width depth height wall`. Placement: rotate about `rotationAxis` by `rotationDegrees` (Rodrigues), then translate by `origin`.

- [ ] **Step 1: Failing tests** (`Face::outward` always points out of the feature's own material; for a tank the material is the shell, so its inner faces point into the cavity):
  - Box 2x3x4 mm: 6 plane faces with outward normals ±X, ±Y, ±Z; `volume` = 24e-9 m^3.
  - Cylinder radius 1, height 2: one cylinder face (radius 1, axis +Z) and two plane faces.
  - SphericalCap `base_radius 1, height 1`: one sphere face (radius 1, centre at the origin) and one plane disk with outward -Z; volume `2*pi/3` mm^3 in SI.
  - Cylinder rotated 90 degrees about +X: axis becomes -Y.
  - Plate: its top face is the plane z = 0 with outward +Z.
  - CylinderTank radius 1: the inner floor face is the plane z = 0 with outward +Z (into the cavity) and the inner side face is a cylinder of radius 1 with `outwardAway = false` (pointing to the axis).
- [ ] **Step 2: Implement; Step 3: Run; Step 4: Commit** — `git commit -m "Evaluate primitive features to faces with exact surfaces"`

### Task FM1.7: Mesher (planar faces, spheres, caps, cylinders)

**Files:** Create `gui/fluid/mesher.h/.cpp`, vendor `gui/fluid/vendor/earcut.hpp` and `gui/fluid/vendor/LICENSE-earcut` (mapbox earcut.hpp, ISC, pinned release recorded in the file header), `gui/tests/test_mesher.cpp`.

**Interfaces:**
```cpp
namespace Fluid {
struct MeshVertex { Vec3 p; QVector<int> faces; };        // owning face indices (more than one on shared edges)
struct MeshTriangle { int v[3]; int face; };              // counter-clockwise about the face's outward normal
struct SurfaceMesh { QVector<MeshVertex> vertices; QVector<MeshTriangle> triangles; };
struct MeshDiagnostics { QStringList errors, warnings; int estimatedFacets = 0; };
// Meshes the listed faces of one solid conformingly: shared boundary curves are
// sampled once with spacing <= h (SI), so neighbouring faces share vertices.
SurfaceMesh meshFaces(const Solid &, const QVector<int> &faces, double h, MeshDiagnostics *);
}
```
Algorithms: boundary curves sampled with `ceil(length/h)` segments (arcs by angle); planar faces: earcut on the sampled loops (holes supported) then longest-edge bisection until every edge ≤ h (bisection propagates to the neighbour across an interior edge to stay conforming; boundary edges are already ≤ h); sphere: full sphere = icosahedron subdivided until edges ≤ h, projected; cap = latitude rings from the base circle up with `ceil(arc/h)` rings, each ring sampled to match the base sampling density; cylinder/cone side = `(s, phi)` grid matching the sampled boundary circles. Diagnostics: an error when a face's smallest dimension (shortest side of a planar face's bounding rectangle in its plane, a cylinder's height or circumference, a sphere's diameter) is less than `4h` ("target edge length too large for face X; use at most <smallest/4>"); an error when the estimated facet count (`2 * total area / (sqrt(3)/4 * h^2)`) exceeds 200000.

- [ ] **Step 1: Failing tests**: a cube (Box 1x1x1, all faces) meshes to a closed manifold (every edge in exactly two triangles), Euler characteristic V - E + F = 2, all edges ≤ h·(1 + 1e-9), shared cube edges have identical vertex indices on both faces; a sphere radius 1 with h = 0.3 is closed with V - E + F = 2 and every vertex at distance 1 within 1e-12; a cap's base circle vertices are shared by the cap and the disk; `meshFaces` with h = 2 on a unit box reports the "target edge length too large" error ("mesh size diagnostics"); h = 1e-4 reports the facet-count error.
- [ ] **Step 2: Implement; Step 3: Run; Step 4: Commit** — `git commit -m "Conforming mesher for planar, spherical, cap and cylindrical faces"`

### Task FM1.8: Generator — one liquid on planar walls

**Files:** Create `gui/fluid/generator.h/.cpp`, `gui/tests/test_generator.cpp`.

**Interfaces:**
```cpp
namespace Fluid {
struct GenerateOptions { bool closeWettedFaces = false; };   // closed variant for the self-check only
struct GeneratedStudy {
    Authoring::ModelDocument model;
    Authoring::ProgramDocument program;
    Scales scales;
    double energyConstant = 0;          // dimensionless; Results adds it
    QStringList errors, warnings;
    QMap<Id, QString> wallConstraintName;   // wall face key -> constraint label
    QString provenance;                 // "// evolver-fluid-design <id> sha256 <hex>"
};
GeneratedStudy generate(const FluidDesign &, const GenerateOptions & = {});
QByteArray emitDatafile(const GeneratedStudy &);   // provenance line + ProgramDocument::emitDatafile(model, ...)
}
```
Generation steps for FM1 scope (one liquid or gas, planar walls only; other cases produce the FM3/FM4 diagnostics "<surface> walls arrive in FM3"):
1. Evaluate solids; find coincident pairs (liquid face vs wall face: same plane within `1e-9 * size`, opposite outward normals, liquid face inside the wall face's loop); classify faces free/wetted.
2. Refuse: no liquid; gravity on and no wetted face below the liquid's centroid along gravity ("liquid X has no support under gravity"); contact angle outside (0, 180) ("contact angle must be strictly between 0 and 180 degrees"); warn below 10 or above 170.
3. Scales from the first liquid; mesh free faces with `h = targetLength / L0` in scaled coordinates (mesh in SI, then divide coordinates by L0).
4. Parameters: `theta_<fluid>_<wall>` (degrees), `bond_<fluid>`, `gx gy gz` (unit gravity direction).
5. Model settings: `spaceDimension 3`, `soapfilm`, `linear`, `symmetricContent = true`, `gravityConstant = "0"`.
6. Two constraints per wetted wall plane, both with `formula` `nx*x + ny*y + nz*z = d` (17 digits): the **contact** constraint (two-sided, as `fe/mound.fe`'s constraint 1) for contact-line vertices and edges, with `integrands.content` = the **negated** content field (the free facets traverse contact edges opposite to the omitted face's boundary; doc/constrnt.htm: "If the edge is positively oriented on a facet, and the facet is positively oriented on a body, then the integral is added"); and the **guard** constraint, one-sided (`nonnegative` or `nonpositive`, chosen so the liquid side satisfies it), no integrands, put on every other free-surface vertex of a body that touches the wall, so the free surface cannot pass through the wall. The generator warns at run time (Results) when guard-held vertices exist (spec section 6).
7. Method instances and quantities: wetting `edge_vector_integral` with `vectorIntegrand` = wetting field, `modulus` = `-tension_<fluid>*cos(theta_<fluid>_<wall>*pi/180)` where `tension_<fluid>` is the fluid's tension against the ambient divided by `sigma0` (a `PARAMETER`, 1 for the first liquid); one energy `Quantity` naming it. Gravity: `facet_vector_integral` with `vectorIntegrand` = `-((gx*x+gy*y+gz*z)^2/2)*gx`, `...*gy`, `...*gz`, `modulus = bond_<fluid>`; gravity correction `edge_vector_integral` on contact edges with the plane gravity field and the same modulus. Info quantities: `wetted_area_<wall>` (`edge_vector_integral`, wetting field, modulus 1, `info_only`) and `contact_length_<wall>` (`edge_length`, `info_only`).
8. Elements: vertices (coordinates `QString::number(v, 'g', 17)`); contact vertices get the wall constraint; edges oriented along the omitted face's boundary counter-clockwise about its outward normal on contact lines (other edges any orientation); contact edges get the wall constraint and the wetting, gravity-correction and info instances in `properties.quantities`; facets as oriented loops with outward normals, naming the gravity instance; body with `targetVolume` = liquid volume / L0³, `density` unset.
9. Program: a `ProgramDocument` with the solve program lines
```
refine edge where on_constraint <k>      (for each wall constraint k)
g 20
u
V
g 20
r
... (repeat "g 20 / u / V / g 20 / r" study.refinements times)
g 40
<the existing run-to-convergence command text from evolution.cpp (D-046), tolerance = study.tolerance, limit 2000>
```
built with the same block constructors `programs.cpp` uses for command blocks.
10. `closeWettedFaces`: mesh wetted faces too, give their facets `properties.density = "-cos(theta_<fluid>_<wall>*pi/180)"`, put their vertices/edges on the wall constraint, and emit no wetting/gravity-correction instances and no constraint content.

- [ ] **Step 1: Failing tests** (unit, no engine), for the sessile design (Plate wall with top at z = 0, Box liquid 1x1x1 mm on it, water, theta 60, gravity on):
  - `generate` has no errors and `model.validate()` has no errors.
  - Exactly two constraints with the plate's top-plane formula: one two-sided with three content components, one `nonnegative` with none.
  - No facet has all three vertices with |z| ≤ 1e-12 (the wetted face is omitted).
  - Every contact edge has the contact constraint and exactly three instances (wetting, gravity correction, wetted-area info) plus `contact_length` in `properties.quantities`.
  - The body target volume equals `1e-9 / L0^3` within 1e-12 relative.
  - With `closeWettedFaces = true`: facets in z = 0 exist, each with `properties.density` equal to `-tension_Water*cos(theta_Water_Plate*pi/180)`, and no wetting instance exists.
  - "unsupported liquid refused": deleting the plate with gravity on gives the error containing "no support under gravity".
  - "contact angle limits": theta `180` and `0` give the strict-range error; theta `5` and `175` give a warning and still generate.
- [ ] **Step 2: Implement; Step 3: Run; Step 4: Commit** — `git commit -m "Generator for one liquid on planar walls"`

### Task FM1.9: `--verify-fluid-core` route (self-check and first physics gates) and phase gate

**Files:** Create `gui/verify_fluidcore.cpp`; register the route; `planning/fluid/validation/FM1.txt`.

- [ ] **Step 1: Route checks** (route writes each generated `.fe` into its directory and loads it in a second engine; the GUI's own engine stays on cube.fe):
  - **Self-check, planes**: for theta in {30, 90, 140} and gravity directions {-Z, tilted (0.3, 0.2, -0.93) normalized}: load the open and the closed variant (static, `recalc` once, no evolution) and compare `total_energy`, body volume and each gravity quantity value: relative difference ≤ 1e-9.
  - **Sessile drop, no gravity**: theta 90 and 60, V = 1 (dimensionless after scaling): run the generated program; compare published total energy (+ `energyConstant`), body pressure, and `max(vertex, z)` (explicit `print`) with `sphericalCap(1, theta)` within 0.5 percent.
  - **mound comparison**: `fe/mound.fe` is in units with tension 1, density 1, volume 1; its `gogo3` sets `angle := 90; G 5` and `gogo4` sets `angle := 90; G -2` (pendant). In those units the capillary length is `l = 1/sqrt(|G|)`, so the equivalent design has drop volume `|G|^(3/2)` in L0 units (choose water and a cube of volume `|G|^(3/2) * L0^3`), theta 90, gravity -Z for G 5 and +Z for G -2. Run mound with `re; g 5; r; g 5; r; g 5` then the run-to-convergence command, and the design with its program; compare `E_mound` with `E_design / |G|` (energy scales with `l^2`): within 0.5 percent for both cases.
  - The generated `.fe` runs in the plain CLI (`bin/evolver.exe -x -f <program> <file>`): printed final energy equals the GUI engine's to 1e-12 relative.
- [ ] **Step 2: Run route; full regression batch; write `FM1.txt`; update the STATUS pointer line ("last completed: FM1").**
- [ ] **Step 3: Commit** — `git commit -am "FM1 gate: integral self-check and sessile drop physics"`

---

## Phase FM2 — Design workspace

### Task FM2.1: Design mode, Browser and Properties docks, Design Undo

**Files:** Create `gui/fluid/designpanel.cpp` (Shell member functions), `gui/fluid/designcommands.h/.cpp` (QUndoCommand subclasses); modify `gui/shell.h` (members `designDock`, `propertiesDock`, `FluidDesign design`, `QUndoStack designUndo`), `gui/author.cpp` (workspace combo items `{"Explore / Evolve","Author","Design"}`), CMake.

**Interfaces:**
```cpp
// designcommands.h
class SetDesignCommand : public QUndoCommand {   // replaces the whole document; merges consecutive edits of the same field by id
public:
    SetDesignCommand(Fluid::FluidDesign &target, const Fluid::FluidDesign &before, const Fluid::FluidDesign &after,
                     const QString &text, std::function<void()> changed, int mergeId = -1);
    void undo() override; void redo() override; int id() const override; bool mergeWith(const QUndoCommand *) override;
};
// Shell
void buildDesignWorkspace();
void setDesignMode(bool on);
void applyDesignEdit(const Fluid::FluidDesign &after, const QString &what, int mergeId = -1);
void renderDesign();   // Browser, Properties, viewport design scene
```
- [ ] **Step 1:** Selecting Design hides the Explore/Author docks (as Author mode does) and shows Browser (left) and Properties (right) docks with object names `designBrowser`, `designProperties`. Browser: a `QTreeWidget` with top items Parameters, Fluids, Sketches, Features (each feature with its role icon: Liquid `droplet`, Gas `circle-dot`, Wall `box`, Pinned edge `pin`, Ghost `square-dashed`), a visibility checkbox (display only) and Suppress in its context menu; drag to reorder features. Properties: a `QFormLayout` regenerated for the selection: name, kind-specific dimension fields (expression `QLineEdit`s validated by `Evaluator` with the error shown beside the field), origin, rotation axis/angle, role, fluid, mesh override; for walls the contact-angle table rows for each fluid. Every edit goes through `applyDesignEdit`. Edit menu shows Design Undo/Redo (Ctrl+Z / Ctrl+Y with `Qt::WidgetWithChildrenShortcut` on the design docks and viewport) while in Design mode.
- [ ] **Step 2: Commit** — `git commit -am "Design workspace mode with Browser, Properties and Design Undo"`

### Task FM2.2: Design rendering with a GUI-local camera

**Files:** Modify `gui/viewport.h/.cpp`, `gui/scenerenderer.h/.cpp`; create `gui/fluid/designscene.h/.cpp` (+ unit test `gui/tests/test_designscene.cpp`).

**Interfaces:**
```cpp
namespace Fluid {
struct DesignTriangle { float p[3][3]; float n[3]; float rgba[4]; Id feature; int face; };
struct DesignScene { QVector<DesignTriangle> triangles; QVector<std::array<float,6>> lines; double low[3], high[3]; };
DesignScene tessellate(const QVector<Solid> &, const Theme::Tokens &, const QSet<Id> &hidden, const Id &selected);
}
enum class CameraMode { Engine, Local };   // Viewport
void Viewport::setCameraMode(CameraMode);  // Local: commitCamera() returns false silently; no chip
void Viewport::setDesignScene(const Fluid::DesignScene &);   // drawn instead of the snapshot in Design mode
```
- [ ] **Step 1: Unit test** `tessellate`: a Box yields 12 triangles (2 per face); a Cylinder's side yields 128 triangles (64 segments × 2) and each cap 64; colours follow roles (liquid alpha 0.55, wall alpha 1, ghost alpha 0.2); a hidden feature yields no triangles; the bounding box equals the features' extents.
- [ ] **Step 2:** In Design mode the viewport uses `CameraMode::Local`, fits the design scene on entry, keeps cube/triad/HUD/navigation (VP2), draws liquids translucent with per-fluid colour, walls `raised` grey with edges, pinned edges as 3 px lines, ghosts faint; the Mesh tab's preview overlays the generated triangles (from `generate()`) with contact edges in the constraint edge-class colour.
- [ ] **Step 3: Commit** — `git commit -am "Design scene rendering with a local camera"`

### Task FM2.3: Picking, gizmos and Place on face

**Files:** Create `gui/fluid/gizmo.h/.cpp` (+ `gui/tests/test_gizmo.cpp`); modify `gui/viewport.cpp`, `gui/fluid/designpanel.cpp`.

**Interfaces:**
```cpp
namespace Fluid {
struct DesignPick { bool hit = false; Id feature; int face = -1; Vec3 point; Vec3 normal; };
DesignPick pickDesign(const DesignScene &, const QMatrix4x4 &clip, const QSize &pixels, const QPointF &pixel);
// Placement that puts `moving` face onto `target` face: coplanar, opposite normals, centres aligned.
struct Placement { Vec3 origin; Vec3 axis; double degrees; };
Placement placeOnFace(const Feature &moving, const Face &movingFace, const Face &targetFace, const Vec3 &targetPoint);
double axisDragDistance(const QMatrix4x4 &clip, const QSize &pixels, const Vec3 &anchor, const Vec3 &axis, QPointF from, QPointF to);
}
```
- [ ] **Step 1: Unit tests**: `placeOnFace` puts a Box's bottom face onto a Plate's top face (resulting box bottom z equals plate top z, normals opposite); onto a tilted plate (rotation degrees equal the tilt); `axisDragDistance` for a drag parallel to the projected X axis of 100 px under a known orthographic matrix returns the expected model distance within 1e-9.
- [ ] **Step 2:** Left click selects a feature (Browser selection follows). With a feature selected, draw translate arrows (X red, Y green, Z blue) and rotate rings; dragging an arrow updates the origin component by `axisDragDistance` (refused with a status message when that origin component is not a plain number: "origin is an expression; edit it in Properties"); one undo command per drag. Modify ▸ Place on face: pick a face of the selected feature, then a target face; apply `placeOnFace`; one undo command.
- [ ] **Step 3: Commit** — `git commit -am "Design picking, gizmos and Place on face"`

### Task FM2.4: Create, Modify, Fluid and Mesh tabs; `.evfd` files

**Files:** Modify `gui/fluid/designpanel.cpp`, `gui/actions.cpp` (Design actions as `ActionSpec`s with `needsModel=false`, empty command template, local handlers), `gui/files.cpp` (`FileKind::FluidDesign`, recognized by `kind`), `gui/shell.h`.

- [ ] **Step 1:** Tool tabs above the viewport in Design mode (a `QTabBar` + `QToolBar` per tab): Create — Box, Cylinder, Sphere, Spherical cap, Plate, Rod, Ring, Cylindrical tank, Box tank (each inserts a feature at the origin, or placed on the selected face, with default dims sized from the scene: 1/4 of the scene extent, or 1 mm when empty); Modify — Move, Rotate, Place on face, Duplicate, Delete, Suppress; Fluid — role selector, fluids table (add from library, edit tension/density with units, add custom), interface tensions, contact-angle table, gravity (enabled, magnitude, direction with presets -Z/+Z/-Y/custom), and a live read-only panel with Bond number per liquid, capillary length and scales plus `bondWarnings`; Mesh — target edge length, per-feature override, element order, Preview mesh (runs `generate()` and overlays), diagnostics list; Study and Results tabs are added in FM3/FM6.
- [ ] **Step 2:** File ▸ New design, Open design…, Save design (As)… for `.evfd`; the Files dock recognizes `kind: evolver-fluid-design`; saving refuses to overwrite a file of another kind (phase-19 rule) and names the kind found; unsaved design changes mark the Design tab with `*` and prompt on close.
- [ ] **Step 3: Commit** — `git commit -am "Design tool tabs and .evfd files"`

### Task FM2.5: `--verify-design-workspace` route and phase gate

- [ ] **Step 1: Route checks**: switch to Design; Create ▸ Plate (synthetic click), Create ▸ Box; Place on face onto the plate via synthetic picks; set box dims to 1 mm through the Properties fields (typed keys); set role Liquid / fluid Water, plate role Wall, theta 60; the document JSON equals an expected object (ids masked); Design Undo ×N returns to the empty design byte for byte and Redo ×N restores it; drag the Z arrow 50 px and check one undo entry and a plain-number origin; save `.evfd`, reload, byte-identical; saving over a `.evw` file is refused; the Fluid tab shows Bond number 1.0 for L0 = capillary length (FM1.2 values) and shows a Bond warning after typing density 998200; Mesh preview overlays triangles and the contact edges count > 0; no command was sent to the engine during the whole route (History unchanged).
- [ ] **Step 2: Full batch; `FM2.txt`; STATUS pointer. Step 3: Commit.**

---

## Phase FM3 — Curved walls, pinned edges, study workflow

### Task FM3.1: Revolution-surface fields (cylinder, sphere, cone)

**Files:** Modify `gui/fluid/wallfields.h/.cpp`, `gui/tests/test_wallfields.cpp`.

**Interfaces:**
```cpp
namespace Fluid {
struct RevolutionFrame { Vec3 c0, a, e1, e2; SurfaceType type; double R = 0, k = 0, s0 = 0; bool liquidOutside = true; };
FieldText revolutionField(Density, const RevolutionFrame &, const Vec3 &gravityUnit);
RevolutionFrame chooseSphereAxis(const RevolutionFrame &, const Vec3 &wettedMeanNormal);   // a perpendicular to it
}
```
Construction (spec section 8): coefficient polynomials in variables `(s, F, G)` with `F = rho on the surface` and `G = g . c0`; sphere reduces `F^2 -> R^2 - s^2`. Densities times `|J|`:
- wetting: cylinder `R`; cone `k (s - s0) sqrt(1 + k^2)`; sphere `R`.
- content `(y . n)|J|`: `sigma f (f - s f')` → cylinder `sigma R^2`, sphere `sigma R^2`, cone `sigma k (s - s0)(k (s - s0) - k s)`; plus the global term `w_c0 = (c0 x x)/6` emitted separately.
- gravity: `-sigma/2 (G + s (g.a) + F (C g1 + S g2))^2 * (F (C g1 + S g2) - f f' (g.a))` with `f f'` = 0 (cylinder), `k^2 (s - s0)` (cone), `-s` (sphere), as a `TrigPoly` in phi with `Poly` coefficients.
Here `sigma = -1` when the liquid is outside the solid (n points to the axis) and `+1` inside, and the orientation sign `o = -sigma`. Then `m = mean(o * p|J|)`, `A = integrate_s(m)`, `B = -(o * zeroMeanIntegral(p|J| - mean))`, and the field text is
`w = A(s) (a x y)/rho^2 + B(s, phi) a` with `s = a.(x - c0)`, `rho = sqrt(|x - c0|^2 - s^2)`, `cos phi = e1.(x - c0)/rho`, `sin phi = e2.(x - c0)/rho`, `F -> rho`, `G -> g.c0` (text, so a runtime wall offset parameter can appear in `c0`, FM6.3).

- [ ] **Step 1: Failing tests**: for each of cylinder (inside and outside), sphere (outside, axis chosen away from the patch), cone (outside), and each density, mesh a curved patch (an `(s, phi)` rectangle not containing the poles) at h and h/2 with the FM1.7 mesher, compute the facet sum of `densityAt` (centroid rule on each flat triangle, area-weighted) and the circulation of the field around the patch boundary polyline; the difference shrinks by a factor ≥ 3.5 from h to h/2 (second order) and is below 1e-4 relative at h/2. Equivalence: the closed-loop circulation of `revolutionField(Wetting)` minus the `fe/tankex.fe` cylinder wetting field `WALLT*TR*y/(x^2+z^2)*(-z, 0, x)` (axis +Y, liquid inside) around three closed loops on the cylinder is ≤ 1e-12 (they differ by a gradient); the plane wetting field minus `fe/mound.fe`'s `(-(WALLT*y), 0, 0)` likewise on the plane z = 0.
- [ ] **Step 2: Implement; Step 3: Run; Step 4: Commit** — `git commit -m "Exact wall fields on cylinders, spheres and cones"`

### Task FM3.2: Curved walls in the generator

**Files:** Modify `gui/fluid/generator.cpp`, `gui/fluid/mesher.cpp`, `gui/tests/test_generator.cpp`.

- [ ] **Step 1:** Coincidence for curved faces (same type, centre/axis/radius within `1e-9 * size`, opposite normals). Constraint formulas: cylinder `(x-cx)^2+... - (a.(x-c))^2 = R^2` expanded with 17-digit constants; sphere `(x-cx)^2+(y-cy)^2+(z-cz)^2 = R^2`; cone `rho^2 = k^2 (s - s0)^2` expanded. One-sided flags by liquid side; `convex` copies `Feature::convex` to `Constraint::convex`. Sphere: compute the wetted region's mean outward normal and call `chooseSphereAxis`; refuse "wetted cap on sphere X is wider than a hemisphere" when no axis keeps both poles outside (mean normal length < 1e-6 or the region's maximum angle from the mean exceeds 90 degrees). Contact line meeting a wall-wall corner: refuse "contact line on X meets the corner with Y".
- [ ] **Step 2: Tests**: drop on a sphere design generates with a sphere constraint whose formula evaluates to 0 at contact vertices within 1e-12 (scaled units); the bridge between plates (cylinder liquid between two plates) generates two constraints and two contact loops; a hemisphere-wide wetted sphere cap is refused.
- [ ] **Step 3: Commit** — `git commit -m "Curved walls in the generator"`

### Task FM3.3: Pinned edges and fixed-curve constants

**Files:** Modify `gui/fluid/generator.cpp`, `gui/fluid/geometry.cpp`, tests.

- [ ] **Step 1:** A free face boundary loop that coincides with a Ring (circle) or a sketch line segment of a PinnedEdge feature becomes a `Boundary` (`parameterCount 1`, components `cx + R*(cos(p1)*e1x + sin(p1)*e2x)` ...) with its vertices `on boundary` by parameter `p1` (the vertex angle) and not fixed (they slide along the ring). The open disk (or strip) it would close contributes constants: content `∫ (x.n)/3 dA` and gravity `∫ F.n dA` over the flat disk, computed in closed form for a circle (the disk centroid rule is exact for degree 1; use 16x16 Gauss product quadrature for the quadratic gravity density) and added to `volconst` (content) and `energyConstant` (gravity, times the Bond parameter value at generation, recorded with the parameter name so Results can rescale).
- [ ] **Step 2: Tests**: column design (two rings at z = 0 and z = ZH, radius RAD, the top ring shifted by SHIFT, as `fe/column.fe`) generates two boundaries, no wall constraints, and validates. Its `volconst` equals the open disks' content computed independently in the test: with `symmetric_content` the density is `(x . n)/3`; the top disk lies in z = ZH with outward +Z, so it contributes `ZH * pi * RAD^2 / 3`; the bottom disk lies in z = 0 and contributes 0 (scaled by `L0^3` as the generator scales).
- [ ] **Step 3: Commit** — `git commit -m "Pinned edges as boundaries with fixed-curve constants"`

### Task FM3.4: Study tab — Generate, Preview, Apply, Solve; provenance; ghost walls

**Files:** Modify `gui/fluid/designpanel.cpp`, `gui/author.cpp` (reuse Preview/Apply entry points), `gui/viewport.cpp`/`gui/scenerenderer.cpp` (ghosts), `gui/files.cpp`.

- [ ] **Step 1:** Study tab buttons: Generate (runs `generate`, shows errors/warnings with the feature named, overlays the mesh), Preview (starts `Authoring::DisposableValidation` on the generated model, as the Author dock's Preview does), Apply (writes `<design>.generated.fe` beside the `.evfd` with `emitDatafile`, then loads it through the Author Apply route; records `loadedDesign = {path, sha256}`), Solve (runs the generated program through the Program dock's run route), Stop (the existing Stop). Detach to element editor: copies `model` into the Author document (existing import route) and clears `loadedDesign`.
- [ ] **Step 2:** On any model load, read the first line; when it is `// evolver-fluid-design <id> sha256 <hex>` and an open design has that id and hash, enable ghost walls: the renderer draws wall faces from `tessellate()` scaled by `unitFactor / L0` (design units to the generated model's units), alpha 0.2, never pickable, with any `variableOffset` parameter taken from the published `parameters`. Contact edges are highlighted through the VP3 CONSTRAINT edge class.
- [ ] **Step 3: Commit** — `git commit -am "Study workflow, provenance and ghost walls"`

### Task FM3.5: `--verify-fluid-physics` route and phase gate

- [ ] **Step 1: Route checks** (each design built in code, generated, loaded in a second engine, solved with its program):
  - Self-check on curved walls (open vs closed static energies/volumes/gravity) for cylinder inside/outside, sphere and cone: relative difference below 1e-3 at the default h and decreasing by ≥ 3 at h/2.
  - Bridge between parallel plates, theta 90, no gravity, radius r, length 0.8 pi r: published body pressure equals `1/r` within 1 percent (dimensionless).
  - Column: generated design vs `fe/column.fe` at the same parameters, same refine/iterate schedule: energies within 0.5 percent.
  - Gravity invariance: a drop on a plate tilted by 20 degrees with gravity -Z, and the same drop on a flat plate with gravity tilted by -20 degrees: converged energies equal within 0.1 percent.
  - Drop on a sphere generates, solves and keeps every contact vertex on the sphere (`print max(vertex where on_constraint k, abs(<formula lhs> - R^2))` ≤ 1e-10).
  - Apply writes the provenance line; ghost walls appear (pixel probe at the plate in the simulation view differs from background) and disappear after loading `fe/cube.fe`.
- [ ] **Step 2: Full batch; `FM3.txt`; STATUS pointer. Step 3: Commit.**

---

## Phase FM4 — Containers and multiple fluids

### Task FM4.1: Tanks, fill level, baffles, corner curves

**Files:** Modify `gui/fluid/geometry.cpp`, `gui/fluid/generator.cpp`, `gui/fluid/designpanel.cpp`, tests.

- [ ] **Step 1:** Fluid ▸ Fill tank: choose a tank and a fill height (or fill fraction); creates a Liquid feature (Cylinder or Box) exactly matching the tank interior up to the height, so its floor and side faces are wetted and its top is free. Baffles are Plates placed inside the tank (walls). Corner curves (wetted-wetted boundaries) are recognized and their constants evaluated with 16-point Gauss-Legendre per segment/arc of the content and gravity fields of both adjacent walls (sign by each face's boundary orientation) and added to `volconst`/`energyConstant`.
- [ ] **Step 2: Tests**: tank fill design generates: floor fully wetted (no contact edges on the floor constraint), one contact loop on the side wall; `volconst` equals the independently computed corner constant to 1e-12; a liquid box touching two perpendicular walls with a free top whose contact line meets the corner is refused with the corner message.
- [ ] **Step 3: Commit** — `git commit -m "Tanks, fill level, baffles and corner constants"`

### Task FM4.2: Multiple bodies, coincident interfaces, interface tensions

**Files:** Modify `gui/fluid/generator.cpp`, `gui/fluid/mesher.cpp`, tests.

- [ ] **Step 1:** Coincident faces between two liquid/gas solids become one shared surface meshed once (the mesher meshes the shared face once and both solids reuse its vertices); facets on it carry `properties.density` = the interface tension ratio parameter `tension_<a>_<b>`; the facet is oriented outward for the first body and inward for the second, so the second body's gravity instance on that facet is the negated twin (MD-10). Nested solids (one strictly inside another, checked by a point-in-solid test on a vertex and no face intersections): the inner surface is a boundary of both bodies (inner body positive, outer body negative). Three-phase contact edges on a wall get both bodies' wetting instances, the second as a negated twin. Any other overlap (face intersections) is refused naming both features.
- [ ] **Step 2: Tests**: two coincident boxes generate a shared face with facets listed in both bodies with opposite orientation and the interface tension parameter; a sphere inside a sphere generates two bodies, the inner surface in both; intersecting spheres are refused.
- [ ] **Step 3: Commit** — `git commit -m "Multiple bodies with shared interfaces and interface tensions"`

### Task FM4.3: Gas bubbles

**Files:** Modify `gui/fluid/generator.cpp`, tests.

- [ ] **Step 1:** Gas `fixed_volume`: body with `targetVolume`, gravity instance with its own Bond parameter (`(rho_gas - rho_ambient) g L0^2 / sigma0`, normally negative: buoyancy). Gas `ideal_gas`: body with no target and a `pressure` equal to the ambient pressure expression and the datafile `PRESSURE` ambient line (doc/datafile.htm, Ideal gas model) set through the model settings' physical settings (`physicalSettings["pressure"]`), so the engine treats it as compressible.
- [ ] **Step 2: Tests**: both variants generate and validate; the ideal-gas variant's emitted source contains the `PRESSURE` header line.
- [ ] **Step 3: Commit** — `git commit -m "Gas bubbles: fixed volume and ideal gas"`

### Task FM4.4: `--verify-fluid-multiphase` route and phase gate

- [ ] **Step 1: Route checks**:
  - Tank meniscus: cylindrical tank radius a = 1, theta 60, V = 2, no gravity, floor fully wetted: energy (+constant handling as in `tubeMeniscus`), pressure `-2cos(theta)/a` and contact-line height (explicit `print max(vertex where on_constraint <side>, z)`) within 0.5 percent of `tubeMeniscus(1, 2, 60)`.
  - Bubble in a drop, no gravity: outer drop radius 1, bubble radius 0.3, equal tensions: drop pressure `2/R_o` and bubble pressure `2/R_o + 2/R_b` within 1 percent (radii from the published volumes `(3V/(4 pi))^(1/3)`).
  - Double bubble, equal tensions, volumes 1 and 0.6: the three films meet at 120 degrees within 1 degree (angles from the normals of the facets around a triple-junction edge, read with explicit `print` of facet `x,y,z`), and the pressures satisfy `p_small - p_large = 2/R_film` with `R_film` from a least-squares sphere fit of the shared film's vertices, within 1 percent.
  - Three-phase line on a wall (two liquids side by side on a plate) generates, solves and keeps every three-phase vertex on the wall.
- [ ] **Step 2: Full batch; `FM4.txt`; STATUS pointer. Step 3: Commit.**

---

## Phase FM5 — Sketches, extrude and revolve

### Task FM5.1: Sketch model

**Files:** Create `gui/fluid/sketch.h/.cpp`, `gui/tests/test_sketch.cpp`; replace the placeholder `Sketch` in `fluiddesign.h`.

**Interfaces:**
```cpp
namespace Fluid {
enum class SketchPlane { XY, XZ, YZ, Face };
struct SketchPoint { int id; double x, y; };                         // solver state, sketch coordinates
enum class EntityKind { Line, Arc, Circle };
struct SketchEntity { int id; EntityKind kind; int a = -1, b = -1, centre = -1; double radius = 0; bool construction = false; };
enum class ConstraintKind { Coincident, Horizontal, Vertical, Parallel, Perpendicular, Tangent, Equal, Symmetric, Fixed,
                            PointOnEntity, Distance, HorizontalDistance, VerticalDistance, Radius, Diameter, Angle };
struct SketchConstraint { int id; ConstraintKind kind; QVector<int> refs; QString expression; };   // dimension expressions (MD-2)
struct Sketch {
    Id id; QString name; SketchPlane plane = SketchPlane::XY; QString offset = "0";
    Id faceFeature; int faceIndex = -1;                              // SketchPlane::Face
    QVector<SketchPoint> points; QVector<SketchEntity> entities; QVector<SketchConstraint> constraints;
    QJsonObject toJson() const; static std::optional<Sketch> fromJson(const QJsonObject &, QString *error);
};
}
```
- [ ] **Step 1: Tests**: JSON round trip byte-identical; an entity referring to a missing point is refused on load.
- [ ] **Step 2: Implement; Step 3: Commit** — `git commit -m "Sketch model and JSON"`

### Task FM5.2: Sketch solver

**Files:** Create `gui/fluid/sketchsolver.h/.cpp`, `gui/tests/test_sketchsolver.cpp`.

**Interfaces:**
```cpp
namespace Fluid {
enum class SketchStatus { UnderConstrained, FullyConstrained, Conflicting, Redundant };
struct SolveResult { SketchStatus status; int freedoms = 0; QVector<int> conflicting; QVector<int> freePoints; double residual = 0; int iterations = 0; };
SolveResult solve(Sketch &, const Evaluator &);    // updates point coordinates and radii in place
}
```
Unknowns: every point's x, y and every circle/arc radius. Residual rows (r) per constraint, with analytic Jacobian rows:
- Coincident(p, q): `px - qx`, `py - qy`. Fixed(p): `px - x0`, `py - y0` (x0, y0 the coordinates at the time it was added, stored in `expression` as "x0,y0").
- Horizontal(line ab): `ay - by`. Vertical: `ax - bx`.
- Parallel(l1, l2): `(d1 x d2) / (|d1||d2|)`. Perpendicular: `(d1 . d2) / (|d1||d2|)`.
- Tangent(line ab, circle c r): `((b - a) x (c - a)) / |b - a| -+ r` (sign fixed when added). Tangent(circle, circle): `|c1 - c2| - (r1 + r2)` or `- |r1 - r2|`.
- Equal: `|d1| - |d2|` or `r1 - r2`. Symmetric(p, q, line ab): midpoint on line and `(q - p) . (b - a) = 0`.
- PointOnEntity: line `((b - a) x (p - a)) / |b - a|`; circle `|p - c| - r`.
- Distance(p, q) = d: `|q - p| - d`; HorizontalDistance: `qx - px - d`; VerticalDistance: `qy - py - d`; Radius: `r - d`; Diameter: `2r - d`; Angle(l1, l2) = t: `atan2(d1 x d2, d1 . d2) - t` (radians).
Levenberg–Marquardt: solve `(J^T J + lambda diag(J^T J)) delta = -J^T r`, `lambda` from 1e-3, ×10 on a rejected step, ÷10 on an accepted one; stop when `|r| < 1e-12 * scale` (scale = largest absolute coordinate, at least 1) or after 100 iterations. Rank: Householder QR with column pivoting of J; rank = number of `|R_ii| > 1e-10 |R_00|`; freedoms = unknowns − rank. Status: residual not reached → Conflicting, `conflicting` = constraints whose rows have the largest residual contributions after the last step; rank < rows with zero residual → Redundant (the dependent rows' constraints listed); else freedoms > 0 → UnderConstrained (free points = points with a nonzero component in the null space basis); else FullyConstrained.

- [ ] **Step 1: Failing tests**
```cpp
#include "unit.h"
#include "fluid/sketchsolver.h"
using namespace Fluid;
static Sketch rectangle(bool withHeight, bool conflicting)
{
    Sketch s; s.points = {{0, 0.1, -0.2}, {1, 2.7, 0.3}, {2, 3.2, 2.4}, {3, -0.3, 1.8}};
    s.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2}, {2, EntityKind::Line, 2, 3}, {3, EntityKind::Line, 3, 0}};
    s.constraints = {{0, ConstraintKind::Horizontal, {0}}, {1, ConstraintKind::Vertical, {1}},
                     {2, ConstraintKind::Horizontal, {2}}, {3, ConstraintKind::Vertical, {3}},
                     {4, ConstraintKind::Fixed, {0}, "0,0"}, {5, ConstraintKind::Distance, {0, 1}, "3"}};
    if (withHeight) s.constraints.append({6, ConstraintKind::Distance, {1, 2}, "2"});
    if (conflicting) s.constraints.append({7, ConstraintKind::Distance, {3, 2}, "4"});
    return s;
}
UNIT_SUITE(sketchSolver)
{
    FluidDesign d = FluidDesign::empty(); Evaluator e(d);
    Sketch full = rectangle(true, false);
    const SolveResult r = solve(full, e);
    u.check(r.status == SketchStatus::FullyConstrained && r.freedoms == 0, "rectangle fully constrained");
    u.near(full.points[2].x, 3, 1e-10, "upper right x"); u.near(full.points[2].y, 2, 1e-10, "upper right y");
    Sketch under = rectangle(false, false);
    const SolveResult s = solve(under, e);
    u.check(s.status == SketchStatus::UnderConstrained && s.freedoms == 1, "missing height leaves one freedom");
    Sketch bad = rectangle(true, true);
    const SolveResult c = solve(bad, e);
    u.check(c.status == SketchStatus::Conflicting && c.conflicting.contains(7), "conflicting width named");
}
```
- [ ] **Step 2: Implement; Step 3: Run; Step 4: Commit** — `git commit -m "Sketch solver with Levenberg-Marquardt and rank status"`

### Task FM5.3: Profiles, extrude and revolve

**Files:** Create `gui/fluid/profiles.h/.cpp`; modify `gui/fluid/geometry.cpp`, `gui/fluid/mesher.cpp`; tests `gui/tests/test_profiles.cpp`.

**Interfaces:**
```cpp
namespace Fluid {
struct ProfileSegment { EntityKind kind; QPointF a, b, centre; double radius = 0; bool ccw = true; };
struct Profile { QVector<ProfileSegment> outer; QVector<QVector<ProfileSegment>> holes; };
QVector<Profile> profiles(const Sketch &, QStringList *errors);     // closed loops, holes by containment; self-intersections refused
}
```
Extrude faces: caps are planes; each line segment gives a plane, each arc a cylinder (axis = extrude direction). Revolve (about a sketch line): segment perpendicular to the axis → plane; parallel → cylinder (radius = distance); slanted → cone (`k = tan` of its angle to the axis, `s0` where it meets the axis); arc centred on the axis → sphere; other arcs → torus (not wettable). Partial revolve adds two planar end caps. Mesher: side faces of extrudes as `(t, height)` grids; revolved faces as `(t, phi)` grids with fans where a profile point lies on the axis.

- [ ] **Step 1: Tests**: a rectangle with a circular hole gives one profile with one hole; a figure-eight polyline is refused ("profile crosses itself"); extruding a 2x1 rectangle by 3 gives volume 6 and 6 planes; revolving a rectangle [1,2]x[0,1] about the y axis 360 degrees gives a ring with two cylinders and two planes and volume `pi (4 - 1) * 1`; revolving a quarter-circle arc centred on the axis gives a sphere face.
- [ ] **Step 2: Implement; Step 3: Run; Step 4: Commit** — `git commit -m "Profiles, extrude and revolve features"`

### Task FM5.4: Sketch UI and `--verify-sketch` route; phase gate

- [ ] **Step 1: UI** (Sketch tab): New sketch (pick XY/XZ/YZ with offset, or a planar face); the viewport animates to look normal to the sketch plane (VP2 transition, Local camera); draw tools Line, Arc, Circle, Rectangle, Polyline with snapping to points (8 px), entity midpoints and the grid; constraint tools for each `ConstraintKind`; dimension tool (click entities, type an expression); entities drawn white when the sketch is fully constrained, blue when free (free points highlighted), red for conflicting constraints (listed in Properties); Finish sketch; Create ▸ Extrude and Revolve take the selected profile.
- [ ] **Step 2: Route checks**: draw a rectangle with synthetic clicks, add H/V and two dimensions and a fixed corner → status Fully constrained and colour white; delete one dimension → Under-constrained with one freedom; add a conflicting dimension → Conflicting, the constraint named; extrude it as a liquid onto a plate (Place on face) and generate/solve a drop (theta 90, no gravity): the converged energy equals `sphericalCap(V, 90).energy` within 0.5 percent (the shape relaxes to the cap); revolve a profile into a ring liquid in a cylindrical tank and generate without errors.
- [ ] **Step 3: Full batch; `FM5.txt`; STATUS pointer. Step 4: Commit.**

---

## Phase FM6 — Results

### Task FM6.1: Report procedure

**Files:** Modify `gui/fluid/generator.cpp`; create `gui/fluid/report.h/.cpp` (+ `gui/tests/test_report.cpp`).

**Interfaces:**
```cpp
namespace Fluid {
QString reportProcedureText(const GeneratedStudy &);     // Evolver command text defining fluid_report
struct WallReport { QString wall; double angleMean = 0, angleMin = 0, angleMax = 0, length = 0, sinWeightedLength = 0; };
struct BodyReport { QString body; double heightUp = 0; };
struct ReportResult { QVector<WallReport> walls; QVector<BodyReport> bodies; QStringList errors; };
ReportResult parseReport(const QString &stdoutText);    // lines starting "fluid_report "
}
```
Procedure (one block per wall constraint k with liquid-side unit normal m(x) text and per body b):
```
procedure fluid_report () {
  local total, weighted, amin, amax, ang, nn, sinsum, hmax, hmin, h;
  total := 0; weighted := 0; sinsum := 0; amin := 180; amax := 0;
  foreach edge ee where on_constraint <k> do {
    foreach ee.facet ff where ff.frontbody == <b> or ff.backbody == <b> do {
      nn := sqrt(ff.x^2 + ff.y^2 + ff.z^2);
      ang := acos((ff.frontbody == <b> ? 1 : -1)*(ff.x*(<m1>) + ff.y*(<m2>) + ff.z*(<m3>))/nn)*180/pi;
      weighted += ang*ee.length; total += ee.length; sinsum += sin(ang*pi/180)*ee.length;
      if ang < amin then amin := ang; if ang > amax then amax := ang;
    }
  };
  printf "fluid_report wall <k> body <b> mean %.17g min %.17g max %.17g length %.17g sinlength %.17g\n",
         weighted/total, amin, amax, total, sinsum;
  hmax := -1e300; hmin := 1e300;
  foreach body[<b>].facet ff do foreach ff.vertex vv do {
    h := -(gx*vv.x + gy*vv.y + gz*vv.z); if h > hmax then hmax := h; if h < hmin then hmin := h; };
  printf "fluid_report body <b> height %.17g\n", hmax - hmin;
}
```
If the `?:` operator is not accepted by the engine (check with the CLI first), use `if ff.frontbody == <b> then sgn := 1 else sgn := -1;`. The procedure text is imported into the generated `ProgramDocument` with the V12 program-text import so it appears as blocks.
- [ ] **Step 1: Tests**: `parseReport` on a sample stdout string returns the wall and body values exactly; malformed lines go to `errors`; the procedure text for the sessile design contains `on_constraint 1` and the plate normal `(0)`/`(0)`/`(1)`.
- [ ] **Step 2: Implement; Step 3: Commit** — `git commit -m "Generated fluid report procedure and parser"`

### Task FM6.2: Results dock

**Files:** Create `gui/fluid/results.h/.cpp` (pure conversions, unit-tested), `gui/fluid/resultspanel.cpp` (dock); modify `gui/fluid/designpanel.cpp` (Results tab).

**Interfaces:**
```cpp
namespace Fluid {
struct PhysicalResults {
    struct Body { QString name; double volume, target, pressure, height; };      // SI
    struct Wall { QString name; double wettedArea, contactLength, angleMean, angleMin, angleMax, normalForce; bool planar; };
    QVector<Body> bodies; QVector<Wall> walls; QMap<QString, double> bond; double capillaryLength = 0, energy = 0, energyConstant = 0;
};
// Every input is a published engine value (state route) or a fluid_report reading; nothing is recomputed from display data.
PhysicalResults toPhysical(const GeneratedStudy &, const QJsonObject &publishedState, const ReportResult &);
QByteArray toCsv(const PhysicalResults &, const Units &);
}
```
Planar wall normal force (spec section 11): `F = p A - sigma sum sin(theta_e) l_e` in dimensionless units, times `sigma0 * L0` for newtons; pressure `p * sigma0 / L0`; lengths `* L0`; areas `* L0^2`; volumes `* L0^3`; energy `* sigma0 * L0^2`.
- [ ] **Step 1: Unit tests**: with a synthetic published state (body pressure 1/r, wetted area pi r^2, contact length 2 pi r, sin-weighted length 2 pi r for theta 90) `normalForce` equals `-pi r` dimensionless × `sigma0 L0`; CSV has a header row `quantity,value,unit` and one row per value with the selected display unit.
- [ ] **Step 2: Dock**: Results tab/dock shows the tables in display units with the unit names, Bond number per liquid, capillary length, scales, "Capillary number: not applicable (static equilibrium)", energy and the separate constant, and the two run-time warnings of spec section 6: "the contact line has run off <wall>" when a contact vertex (from an explicit `print` of contact-vertex coordinates in `fluid_report`) lies outside the wall's drawn extent, and "the free surface is held by <wall> without wetting it" when guard-constraint vertices are held (`fluid_report` prints their count with `count(vertex where hit_constraint <guard>, 1)`; confirm the attribute name in doc/elements.htm and the CLI before relying on it); buttons Update report (dispatches `fluid_report`, then parses the captured output using the 21ap1 report-redirection pattern), Export CSV…, Virtual work… (FM6.3), Check stability (FM6.3).
- [ ] **Step 3: Commit** — `git commit -m "Results dock with physical units and CSV export"`

### Task FM6.3: Virtual work and stability check

**Files:** Modify `gui/fluid/generator.cpp` (variable wall offsets), `gui/fluid/resultspanel.cpp`, `gui/actions.cpp` (two `ActionSpec`s: `fluid.virtual_work`, `fluid.stability`, capability `model_loaded`, manual links to `doc/commands.htm#eigenprobe` and `doc/commands.htm#recalc`).

- [ ] **Step 1: Variable offsets.** A wall with `variableOffset` emits a runtime `PARAMETER delta_<wall> = 0` and every field and formula of that wall with its reference point shifted by `delta_<wall>` along the offset direction: plane formulas `n.x = d + delta`; content fields keep the split `(y.n)/3 + (c0.n)/3` with `c0` as text containing `delta`; gravity fields use `G = g.c0` as text (FM3.1).
- [ ] **Step 2: Virtual work** (explicit, labelled "moves the wall by ±h, recalculates and restores; vertices are re-projected"): dispatches
```
delta_<w> := delta_<w> + <h>; recalc; fluid_vw_plus := total_energy;
delta_<w> := delta_<w> - 2*<h>; recalc; fluid_vw_minus := total_energy;
delta_<w> := delta_<w> + <h>; recalc;
printf "fluid_virtual_work <w> %.17g\n", -(fluid_vw_plus - fluid_vw_minus)/(2*<h>)
```
with `h = 1e-4` (dimensionless); Results shows the force times `sigma0 * L0`.
- [ ] **Step 3: Stability check**: dispatches the existing `analysis.eigenprobe` action with probe `-1e-6`, then `ritz(-1e-3, 5)`; parses the eigenvalue counts; shows "Stable: no negative eigenvalues" or "Unstable: N negative eigenvalue(s)" with the Ritz values listed. Refused (capability explanation) while the engine is running.
- [ ] **Step 4: Commit** — `git commit -am "Virtual work and stability check"`

### Task FM6.4: `--verify-fluid-results` route and phase gate

- [ ] **Step 1: Route checks**:
  - Sessile drop theta 60, no gravity: measured mean contact angle within 2 degrees of 60 after 3 refinements; wetted area within 1 percent of `pi a^2` from `sphericalCap`.
  - Pendant drop under a plate (gravity +Z relative to the plate normal pointing down) and a drop on a plate tilted 20 degrees: planar normal force equals the weight component `Bond * V * (g . m)` (dimensionless) within 1 percent.
  - Bridge between plates theta 90, no gravity, radius r: normal force on each plate `-pi r` within 1 percent; virtual work on the upper plate agrees with it within 2 percent.
  - Stability: bridge length 0.8 pi r reports Stable; 1.2 pi r reports Unstable with at least one negative eigenvalue.
  - CSV export contains every value shown, with units.
- [ ] **Step 2: Full batch; `FM6.txt`; STATUS pointer. Step 3: Commit.**

---

## Phase FM7 — Templates and release

### Task FM7.1: Template library

**Files:** Create `gui/fluid/templates/*.evfd` (12, spec section 12), add to resources; modify `gui/fluid/designpanel.cpp` (New from template dialog with a thumbnail rendered from `tessellate`).

- [ ] **Step 1:** Author each template in the Design workspace, save it, and commit the `.evfd`. Dimensions are design parameters (for example `drop_volume`, `theta`, `gap`) so a user edits one field. Template 9 (tank ring) reproduces `fe/tankex.fe`: tank radius 1 along +Y, floor at y = 0, the ring liquid as a revolved profile whose floor contact loop and wall contact loop match `tankex.fe`'s, volume 0.6, contact angles 45 degrees, gravity `(0, 0, -1)`, `convex` on the cylinder.
- [ ] **Step 2: Commit** — `git commit -m "Fluid template library"`

### Task FM7.2: `--verify-fluid-templates` route

- [ ] **Step 1: Route checks**: every template opens, generates with no errors, passes `DisposableValidation`, solves with a short schedule (`study.refinements = 1`), and its generated `.fe` plus program, run in the plain CLI, prints the same final energy as the GUI engine to 1e-12 relative; template 9 and `fe/tankex.fe` run to convergence with the same schedule agree in energy within 0.5 percent, excluding generated constants.
- [ ] **Step 2: Commit** — `git commit -am "Fluid templates route"`

### Task FM7.3: Documentation, licences, package, full matrix

**Files:** `gui/user-guide.html` (Fluid design chapter: workflow, roles, contact angles, units, results, limits from spec sections 6 and 15), `gui/README.md` (Design workspace section and the `--verify-fluid-*` routes), `CLAUDE.md` and `gui/AGENTS.md` (the `gui/fluid/` module, the `.evfd` kind, the physics-gate rule), `packaging/windows/NOTICES.txt` (earcut ISC), `planning/gui/release-checklist.md`, `planning/fluid/validation/FM7.txt`.

- [ ] **Step 1:** Write the documentation. **Step 2:** Rebuild the package (`stage.ps1`), `selftest.ps1` in ASCII and Unicode paths, record hashes. **Step 3:** Full regression batch (all routes, including every `--verify-fluid-*`), `24-numerical.py`, protocol tests, CLI smoke; `FM7.txt` lists the results. **Step 4: Commit** — `git commit -am "FM7: fluid documentation, package and full matrix"`
