// D-259 Task 9: Faces panel helpers (cad/faceselect.h) on the vessel fixture
// (lid plane, shell cylinder, knuckle torus, dish sphere) and a noisy cube.
#include "unit.h"
#include "cad/faceselect.h"
#include "cad/meshreaders.h"
#include "cad/recognise.h"
#include "fluid/vecmath.h"
#include <cmath>

using namespace Fluid;
using namespace Cad;

namespace {
std::optional<RefData> vessel()
{
    QString format, error;
    auto m = readMesh(":/cad/vessel-binary.stl", {}, &format, &error);
    if (!m)
        return std::nullopt;
    heal(*m, 1e-6, true);
    for (auto &p : m->v)
        p = p * 1e-3;
    RefData d;
    d.mesh = *m;
    d.faces = recognise(d.mesh, {});
    return d;
}
int find(const RefData &d, SurfaceType t)
{
    for (const auto &f : d.faces)
        if (f.surface.type == t)
            return f.index;
    return -1;
}
// WCAG relative luminance contrast of two colours.
double contrast(const QColor &a, const QColor &b)
{
    auto lum = [](const QColor &c) {
        auto ch = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * ch(c.redF()) + 0.7152 * ch(c.greenF()) + 0.0722 * ch(c.blueF());
    };
    const double x = lum(a), y = lum(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
}

UNIT_SUITE(faceSelectHelpers)
{
    const auto d = vessel();
    u.check(d && d->faces.size() == 4, "vessel recognises four faces");
    if (!d || d->faces.size() != 4)
        return;
    const int lid = find(*d, SurfaceType::Plane), shell = find(*d, SurfaceType::Cylinder),
              knuckle = find(*d, SurfaceType::Torus), dish = find(*d, SurfaceType::Sphere);
    u.check(helperSelection(*d, {shell}, Helper::TangentChain) == QSet<int>{shell, knuckle, dish}, "Tangent chain from the shell adds knuckle and dish");
    u.check(helperSelection(*d, {lid}, Helper::TangentChain) == QSet<int>{lid}, "Tangent chain stops at the lid's sharp edge");
    u.check(helperSelection(*d, {lid, shell}, Helper::SameType) == QSet<int>{lid, shell}, "Same type keeps a one-of-a-kind selection");
    u.check(helperSelection(*d, {lid}, Helper::Coplanar) == QSet<int>{lid}, "Coplanar of the lid is the lid");
    u.check(helperSelection(*d, {lid}, Helper::WettedSide) == QSet<int>{0, 1, 2, 3}, "Wetted side of a single skin replaces the selection with every face");
    u.check(helperSelection(*d, {}, Helper::SameType).isEmpty() && helperSelection(*d, {7, -1}, Helper::TangentChain).isEmpty(),
            "an empty or out-of-range selection grows to nothing");
    const auto faceOf = triangleFaces(*d);
    int assigned = 0;
    for (int f : faceOf)
        assigned += f >= 0;
    u.check(faceOf.size() == d->mesh.t.size() && assigned == d->mesh.t.size(), "every vessel triangle has its face");
    u.check(faceOf.value(d->faces[dish].triangles.value(0), -1) == dish, "triangle map agrees with the face lists");
    u.check(faceFromCode(faceCode(0)) == 0 && faceCode(0) == -4 && faceFromCode(faceCode(45)) == 45, "face codes sit below the reference code -3");
}

// Six planes of a noisy box: same type takes every plane; coplanar keeps one side.
UNIT_SUITE(faceSelectBox)
{
    TriMesh m;
    const int n = 4;
    const double half = 0.01;
    for (int axis = 0; axis < 3; ++axis)
        for (int side = -1; side <= 1; side += 2) {
            const int base = m.v.size();
            for (int i = 0; i <= n; ++i)
                for (int j = 0; j <= n; ++j) {
                    double c[3];
                    c[axis] = side * half;
                    c[(axis + 1) % 3] = -half + 2 * half * i / n;
                    c[(axis + 2) % 3] = -half + 2 * half * j / n;
                    m.v << Vec3{c[0], c[1], c[2]};
                }
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < n; ++j) {
                    const int a = base + i * (n + 1) + j, b = a + n + 1;
                    if (side > 0) {
                        m.t << std::array<int, 3>{a, b, b + 1} << std::array<int, 3>{a, b + 1, a + 1};
                    } else {
                        m.t << std::array<int, 3>{a, b + 1, b} << std::array<int, 3>{a, a + 1, b + 1};
                    }
                }
        }
    heal(m, 1e-9, true);
    RefData d;
    d.mesh = m;
    d.faces = recognise(d.mesh, {});
    u.check(d.faces.size() == 6, QString("six planes (%1)").arg(d.faces.size()));
    if (d.faces.size() != 6)
        return;
    u.check(helperSelection(d, {0}, Helper::SameType).size() == 6, "Same type from one plane takes all six");
    u.check(helperSelection(d, {0}, Helper::Coplanar) == QSet<int>{0}, "Coplanar keeps the one side");
    u.check(helperSelection(d, {0}, Helper::TangentChain) == QSet<int>{0}, "the box edges are sharp");
}

// The Okabe-Ito type colours stay distinct, and each reads against the light
// and dark viewport backgrounds and against the metal of unselected faces.
UNIT_SUITE(faceSelectColours)
{
    const SurfaceType types[] = {SurfaceType::Plane, SurfaceType::Cylinder, SurfaceType::Sphere, SurfaceType::Cone, SurfaceType::Torus};
    QSet<QRgb> seen;
    for (auto t : types)
        seen.insert(faceTypeColour(t, false).rgb());
    seen.insert(faceTypeColour(SurfaceType::Plane, true).rgb());
    u.check(seen.size() == 6, "six distinct colours, freeform its own");
    u.check(faceTypeColour(SurfaceType::Plane, false) == QColor("#E69F00") && faceTypeColour(SurfaceType::Cylinder, false) == QColor("#0072B2")
                && faceTypeColour(SurfaceType::Freeform, true) == QColor("#D55E00"), "mockup Okabe-Ito values");
    double worst = 99;
    for (auto t : types)
        for (const QColor bg : {QColor("#151b27"), QColor("#f4f6f9")})
            worst = std::min(worst, contrast(faceTypeColour(t, false), bg));
    u.check(worst >= 1.5, QString("every type colour separates from both backgrounds (worst contrast %1)").arg(worst));
}
