#include "unit.h"
#include "fluid/designscene.h"
#include "fluid/vecmath.h"
#include "fluid/zerovanegen.h"
#include "zerovanefixture.h"
#include <cmath>
using namespace Fluid;
namespace {
Vec3 at(const DesignTriangle &t, int i) { return {t.p[i][0], t.p[i][1], t.p[i][2]}; }
Vec3 turn(Vec3 p, Vec3 point, Vec3 axis, double angle)
{
    const Vec3 x = p - point;
    return point + x * std::cos(angle) + cross(axis, x) * std::sin(angle) + axis * (dot(axis, x) * (1 - std::cos(angle)));
}
FluidDesign withSeed(const FluidDesign &base, const QString &prefix)
{
    auto d = base;
    for (auto &f : d.features)
        if (f.role == Role::Gas)
            for (const auto &v : standardSeeds(4))
                if (v.name.startsWith(prefix))
                    f.dims["seed_state"] = seedStateText(v.state);
    return d;
}
}
UNIT_SUITE(fluidZeroVaneScene)
{
    FluidDesign d;
    u.check(ZeroVaneFixture::build(&d).isEmpty(), "homework zero-vane fixture builds");
    const auto tokens = Theme::tokens(Theme::Scheme::Dark);
    const auto bytes = d.serialize();
    QStringList errors;
    const auto scene = tessellateDesign(d, tokens, {}, {}, &errors);
    const auto l = zeroVaneLayout(d);
    u.check(errors.isEmpty() && l.errors.isEmpty(), "valid layout has no diagnostics: " + (errors + l.errors).join("; "));
    u.check(d.serialize() == bytes, "tessellation leaves the document unchanged");
    if (!l.errors.isEmpty())
        return;
    const auto &set = l.set;
    QVector<QVector<const DesignTriangle *>> copies(set.count);
    int seed = 0, caps = 0, gasSolid = 0;
    for (const auto &t : scene.triangles) {
        if (t.feature == l.obstacleFeature && t.face >= 0 && t.face < set.count)
            copies[t.face] << &t;
        if (t.feature == l.bodyFeature) {
            if (t.face >= 0) ++gasSolid;
            else ++seed;
            if (t.face == -2) ++caps;
        }
    }
    u.check(gasSolid == 0 && seed == l.seed.mesh.triangles.size(), "seed mesh replaces the Gas extrusion");
    u.check(caps == 0, "W4 ring has no amber caps");
    bool sameCount = true;
    for (const auto &c : copies) sameCount &= !c.isEmpty() && c.size() == copies[0].size();
    u.check(sameCount, QString("four clipped copies with %1 triangles each").arg(copies[0].size()));
    // One common rigid transform: copy k is copy 0 turned by 2*pi*k/count.
    double turnError = 0, planeError = 0, outside = 0, inOpening = 0;
    const auto &w = set.window;
    for (int k = 0; k < set.count && sameCount; ++k)
        for (int i = 0; i < copies[k].size(); ++i) {
            Vec3 c;
            for (int j = 0; j < 3; ++j) {
                const Vec3 p = at(*copies[k][i], j);
                const Vec3 back = turn(p, set.point, set.axis, -2 * M_PI * k / set.count);
                turnError = std::max(turnError, norm(back - at(*copies[0][i], j)));
                planeError = std::max(planeError, std::fabs(dot(p - set.point, vaneNormal(set, k))));
                outside = std::max(outside, -containmentValue(l.container, p));
                c = c + p * (1.0 / 3);
            }
            const double s = dot(c - set.point, vaneDirection(set, k)), t = dot(c - set.point, set.axis);
            if (s > w.s0 + 1e-9 && s < w.s1 - 1e-9 && t > w.t0 + 1e-9 && t < w.t1 - 1e-9) ++inOpening;
        }
    u.check(turnError < 1e-6, QString("copies share one rigid turn (%1)").arg(turnError));
    u.check(planeError < 1e-6, QString("vane faces lie on their copy plane (%1)").arg(planeError));
    u.check(outside < 1e-6, QString("vane faces stay within the tank section (%1)").arg(outside));
    u.check(inOpening == 0, "no vane face inside the opening");
    u.check(!scene.contactLines.isEmpty() && scene.windowLines.size() >= 4 * set.count, QString("teal seam lines %1, window lines %2")
            .arg(scene.contactLines.size()).arg(scene.windowLines.size()));
    bool bounded = true;
    for (int k = 0; k < 3; ++k) bounded &= std::isfinite(scene.low[k]) && std::isfinite(scene.high[k]) && scene.low[k] < scene.high[k];
    for (const auto &t : scene.triangles)
        for (const auto &p : t.p)
            for (int k = 0; k < 3; ++k) bounded &= p[k] >= scene.low[k] - 1e-6 && p[k] <= scene.high[k] + 1e-6;
    for (const auto &list : {scene.contactLines, scene.windowLines})
        for (const auto &e : list)
            for (int k = 0; k < 6; ++k) bounded &= e[k] >= scene.low[k % 3] - 1e-6 && e[k] <= scene.high[k % 3] + 1e-6;
    u.check(bounded, "every finite vertex is inside the fit bounds");
    const QColor orange("#ffb454");
    u.near(copies[0].value(0) ? copies[0][0]->rgba[1] : 0, orange.greenF(), 1e-6, "vane orange");
    u.near(copies[0].value(0) ? copies[0][0]->rgba[3] : 0, 0.4, 1e-6, "vane alpha .40");

    // W2: two closed crossings give two caps, each on one vane plane.
    const auto w2 = withSeed(d, "W2");
    const auto l2 = zeroVaneLayout(w2);
    const auto scene2 = tessellateDesign(w2, tokens, {}, {}, &errors);
    QSet<int> capPlanes;
    int capTriangles = 0;
    const QColor amber("#f5a524");
    bool amberOk = true;
    for (const auto &t : scene2.triangles) {
        if (t.feature != l2.bodyFeature || t.face != -2) continue;
        ++capTriangles;
        amberOk &= std::fabs(t.rgba[0] - amber.redF()) < 1e-6 && std::fabs(t.rgba[1] - amber.greenF()) < 1e-6 && std::fabs(t.rgba[3] - 0.55) < 1e-6;
        for (int k = 0; k < l2.set.count; ++k) {
            bool on = true;
            for (int j = 0; j < 3; ++j)
                on &= std::fabs(dot(at(t, j) - l2.set.point, vaneNormal(l2.set, k))) < 1e-9 && dot(at(t, j) - l2.set.point, vaneDirection(l2.set, k)) > -1e-9;
            if (on) capPlanes.insert(k);
        }
    }
    u.check(errors.isEmpty() && capTriangles > 0 && capPlanes.size() == 2 && amberOk,
            QString("W2 has two amber cap boundaries (%1 triangles, planes %2)").arg(capTriangles).arg(capPlanes.size()));

    // Hidden and selected identities.
    const auto noVanes = tessellateDesign(d, tokens, {l.obstacleFeature}, {}, &errors);
    int vaneCount = 0, seedCount = 0;
    for (const auto &t : noVanes.triangles) (t.feature == l.obstacleFeature ? vaneCount : seedCount) += t.feature == l.obstacleFeature || t.feature == l.bodyFeature;
    u.check(vaneCount == 0 && noVanes.windowLines.isEmpty() && seedCount == seed, "hidden obstacle hides only vanes and windows");
    const auto noGas = tessellateDesign(d, tokens, {l.bodyFeature}, {}, &errors);
    int gas = 0, vanes = 0;
    for (const auto &t : noGas.triangles) { gas += t.feature == l.bodyFeature; vanes += t.feature == l.obstacleFeature; }
    u.check(gas == 0 && noGas.contactLines.isEmpty() && vanes == copies[0].size() * set.count, "hidden Gas hides only the seed");
    const auto chosen = tessellateDesign(d, tokens, {}, l.obstacleFeature, &errors);
    bool selectedOk = true, seedKept = true;
    for (const auto &t : chosen.triangles) {
        if (t.feature == l.obstacleFeature) selectedOk &= std::fabs(t.rgba[0] - tokens.selection.redF()) < 1e-6 && std::fabs(t.rgba[1] - tokens.selection.greenF()) < 1e-6;
        if (t.feature == l.bodyFeature) seedKept &= std::fabs(t.rgba[2] - QColor("#4b9cdb").blueF()) < 1e-6;
    }
    u.check(selectedOk && seedKept && chosen.contactLines.size() == scene.contactLines.size(), "selection recolours only the vanes");

    // An unsupported zero layout reports and draws no plate fallback.
    auto one = d;
    for (auto &f : one.features)
        if (f.role == Role::Obstacle) f.dims["copies"] = "1";
    const auto refused = tessellateDesign(one, tokens, {}, {}, &errors);
    int plates = 0;
    for (const auto &t : refused.triangles) plates += t.feature == l.obstacleFeature;
    u.check(plates == 0 && refused.windowLines.isEmpty() && !errors.isEmpty(), "invalid zero layout omits vanes: " + errors.value(0));
    FluidDesign finite;
    ZeroVaneFixture::Options options;
    options.finite = true;
    u.check(ZeroVaneFixture::build(&finite, options).isEmpty(), "finite fixture builds");
    const auto legacy = tessellateDesign(finite, tokens, {}, {}, &errors);
    int finitePlates = 0;
    for (const auto &t : legacy.triangles) finitePlates += t.feature == l.obstacleFeature;
    u.check(finitePlates > 0 && legacy.windowLines.isEmpty() && legacy.contactLines.isEmpty(), "finite plates keep the old preview");
}
