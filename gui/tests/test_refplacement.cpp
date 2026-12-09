// D-259 Task 5: reference placement and the rule that references never reach
// evaluation, Checks or Generate.
#include "unit.h"
#include "cad/refplacement.h"
#include "fluid/designchecks.h"
#include "fluid/generator.h"
#include "fluid/templates.h"
#include <QRegularExpression>
#include <QSet>
#include <cmath>
using namespace Fluid;

namespace {
bool near(const Vec3 &a, const Vec3 &b, double tol = 1e-12)
{
    return std::abs(a.x - b.x) < tol && std::abs(a.y - b.y) < tol && std::abs(a.z - b.z) < tol;
}
ReferenceBody bracket()
{
    ReferenceBody r;
    r.id = "00000000-0000-4000-8000-0000000000a1";
    r.name = "bracket";
    r.source.path = "bracket.stl";
    r.source.format = "stl";
    r.source.units = "mm";
    r.cache = r.id + ".evref";
    return r;
}
QByteArray body(const QByteArray &datafile)
{
    // The design block carries the reference; the emitted model must not.
    QString text = QString::fromUtf8(datafile);
    text.remove(QRegularExpression("^// evolver-fluid-design[^\\n]*\\n", QRegularExpression::MultilineOption));
    // Provenance IDs hash the whole design, references included.
    text.replace(QRegularExpression("[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}"), "<id>");
    return text.toUtf8();
}
}

UNIT_SUITE(refPlacementTurnsUp)
{
    const Vec3 p{1, 2, 3};
    u.check(near(Cad::turnUp("+z", p), p), "+z leaves points alone");
    u.check(near(Cad::turnUp("+x", {1, 0, 0}), {0, 0, 1}), "+x maps the x axis to +z");
    u.check(near(Cad::turnUp("-x", {-1, 0, 0}), {0, 0, 1}), "-x maps the -x axis to +z");
    u.check(near(Cad::turnUp("+y", {0, 1, 0}), {0, 0, 1}), "+y maps the y axis to +z");
    u.check(near(Cad::turnUp("-y", {0, -1, 0}), {0, 0, 1}), "-y maps the -y axis to +z");
    u.check(near(Cad::turnUp("-z", {0, 0, -1}), {0, 0, 1}), "-z maps the -z axis to +z");
    for (const QString up : {"+x", "-x", "+y", "-y", "-z"}) {
        const auto q = Cad::turnUp(up, p);
        u.check(std::abs(q.x * q.x + q.y * q.y + q.z * q.z - 14) < 1e-12, up + " keeps lengths");
    }
}

UNIT_SUITE(refPlacementEvaluates)
{
    FluidDesign d;
    auto r = bracket();
    r.scale = "2";
    r.rotationDegrees = "90";
    r.origin = {"10", "0", "0"};   // design units (mm)
    QString why;
    const auto p = Cad::placement(d, r, &why);
    u.check(p.has_value(), "placement evaluates: " + why);
    if (p) {
        u.check(std::abs(p->scale - 2) < 1e-12, "scale evaluates");
        u.check(std::abs(p->radians - M_PI / 2) < 1e-12, "rotation is in degrees");
        u.check(std::abs(p->origin.x - 0.01) < 1e-12, "origin is SI");
        u.check(near(Cad::place(*p, {0.001, 0, 0}), {0.01, 0.002, 0}), "scale, turn about +z, then shift");
    }
    r.scale = "-1";
    u.check(!Cad::placement(d, r, &why) && why.contains("scale"), "negative scale refused: " + why);
    r.scale = "1";
    r.rotationDegrees = "nonsense(";
    u.check(!Cad::placement(d, r, &why) && why.contains("rotation"), "bad rotation refused: " + why);
}

UNIT_SUITE(refExcludedFromModel)
{
    int compared = 0;
    for (const auto &item : templateLibrary()) {
        QString why;
        auto d = loadTemplate(item.resource, &why);
        if (!d)
            continue;
        const auto plain = generate(*d);
        if (!plain.errors.isEmpty())
            continue;
        auto with = *d;
        with.references.push_back(bracket());
        auto hidden = bracket();
        hidden.id = "00000000-0000-4000-8000-0000000000a2";
        hidden.hidden = true;
        with.references.push_back(hidden);
        const auto g = generate(with);
        u.check(g.errors == plain.errors, item.resource + ": generate errors unchanged");
        const auto x = body(emitDatafile(g)).split('\n'), y = body(emitDatafile(plain)).split('\n');
        QString first;
        for (int i = 0; i < std::max(x.size(), y.size()) && first.isEmpty(); ++i)
            if (x.value(i) != y.value(i))
                first = QString::number(i) + ": " + QString::fromUtf8(x.value(i).left(160)) + " / " + QString::fromUtf8(y.value(i).left(160));
        u.check(first.isEmpty(), item.resource + ": emitted model unchanged " + first);
        QSet<QString> a, b;
        for (const auto &c : designChecks(*d)) a.insert(c.code + ":" + c.message);
        bool flagged = false;   // the unconverted reference is the one new row
        for (const auto &c : designChecks(with)) {
            if (c.code == "reference_only")
                flagged = true;
            else
                b.insert(c.code + ":" + c.message);
        }
        u.check(a == b && flagged, item.resource + ": checks unchanged but for the unconverted-reference warning");
        ++compared;
    }
    u.check(compared >= 3, "compared at least three templates: " + QString::number(compared));
}
