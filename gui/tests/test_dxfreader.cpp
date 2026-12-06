// D-259 Task 3: DXF to sketch on the fixtures of scripts/cad/make-mesh-fixtures.py.
#include "unit.h"
#include "cad/dxfreader.h"
#include "fluid/sketchgeom.h"
#include <QBuffer>
#include <QFile>
using namespace Cad;
using namespace Fluid;
namespace {
QByteArray bytes(const QString &name)
{
    QFile f(":/cad/" + name);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
std::optional<DxfResult> read(QByteArray data, const DxfOptions &options, QString *error)
{
    QBuffer buffer(&data);
    buffer.open(QIODevice::ReadOnly);
    return readDxf(buffer, options, error);
}
int count(const Sketch &s, EntityKind kind)
{
    int n = 0;
    for (const auto &e : s.entities)
        n += e.kind == kind;
    return n;
}
}

UNIT_SUITE(dxfReaderBracket)
{
    QString error;
    DxfOptions outline;
    outline.layer = "OUTLINE";
    const auto r = read(bytes("bracket.dxf"), outline, &error);
    u.check(r.has_value(), "bracket OUTLINE layer reads: " + error);
    if (!r)
        return;
    const auto &s = r->sketch;
    u.check(count(s, EntityKind::Line) == 5 && count(s, EntityKind::Arc) == 2 && count(s, EntityKind::Circle) == 1,
            QString("5 lines, 2 arcs, 1 circle (%1 entities)").arg(s.entities.size()));
    u.check(r->layers == QStringList{"CURVES", "OUTLINE", "POLY"}, "layers listed: " + r->layers.join(','));
    u.check(r->fileUnits == "mm", "file units mm");
    u.check(r->warnings.join(';').contains("Skipped 1 TEXT entity"), "TEXT is counted, not fatal: " + r->warnings.join(';'));
    u.check(s.source.kind == "dxf" && !s.id.isEmpty(), "sketch is marked as a DXF source with an id");
    int coincident = 0;
    for (const auto &c : s.constraints)
        coincident += c.kind == ConstraintKind::Coincident;
    u.check(coincident == 7, QString("7 coincident constraints join the 7 outline corners (%1)").arg(coincident));
    u.check(danglingReferences(s).isEmpty(), "no dangling references: " + danglingReferences(s).join(';'));
    for (const auto &e : s.entities)
        if (e.kind == EntityKind::Arc) {
            const QPointF c = pointAt(s, e.centre), a = pointAt(s, e.a), b = pointAt(s, e.b);
            const bool fillet = std::fabs(e.radius - 14) < 1e-9;
            u.check(std::fabs(std::hypot(a.x() - c.x(), a.y() - c.y()) - e.radius) < 1e-9 && std::fabs(std::hypot(b.x() - c.x(), b.y() - c.y()) - e.radius) < 1e-9,
                    QString("arc R%1 ends lie on the circle").arg(e.radius));
            const double sweep = arcSweep(s, e);
            u.near(sweep, fillet ? M_PI / 2 : M_PI, 1e-9, QString("arc R%1 sweep").arg(e.radius));
        }
    // Round trip through the sketch JSON.
    QString why;
    const auto back = Sketch::fromJson(s.toJson(), &why);
    u.check(back && back->toJson() == s.toJson(), "the sketch survives its JSON: " + why);
}

UNIT_SUITE(dxfReaderPolylineBulges)
{
    QString error;
    DxfOptions poly;
    poly.layer = "POLY";
    const auto r = read(bytes("bracket.dxf"), poly, &error);
    u.check(r.has_value(), "POLY layer reads: " + error);
    if (!r)
        return;
    const auto &s = r->sketch;
    u.check(count(s, EntityKind::Line) == 5 && count(s, EntityKind::Arc) == 2, QString("bulges give 5 lines and 2 arcs (%1 entities)").arg(s.entities.size()));
    QVector<double> radii;
    for (const auto &e : s.entities)
        if (e.kind == EntityKind::Arc) {
            radii.append(e.radius);
            const QPointF c = pointAt(s, e.centre);
            // The fixture writes bulges with 9 significant digits, as DXF exporters do.
            const bool fillet = std::fabs(e.radius - 14) < 1e-6;
            u.check(fillet ? std::hypot(c.x() - 74, c.y() - 52) < 1e-6 : std::hypot(c.x() - 30, c.y() - 190) < 1e-9,
                    QString("bulge arc R%1 centre (%2, %3)").arg(e.radius).arg(c.x()).arg(c.y()));
            u.near(arcSweep(s, e), fillet ? M_PI / 2 : M_PI, 1e-7, QString("bulge arc R%1 sweep").arg(e.radius));
        }
    std::sort(radii.begin(), radii.end());
    u.check(radii.size() == 2 && std::fabs(radii[0] - 14) < 1e-6 && std::fabs(radii[1] - 30) < 1e-9, "bulge radii 14 and 30");
    u.check(s.constraints.isEmpty(), "a closed polyline shares its corner points: no constraints needed");
}

UNIT_SUITE(dxfReaderCurvesAndUnits)
{
    QString error;
    DxfOptions curves;
    curves.layer = "CURVES";
    const auto r = read(bytes("bracket.dxf"), curves, &error);
    u.check(r && count(r->sketch, EntityKind::Spline) == 3 && count(r->sketch, EntityKind::Ellipse) == 1,
            QString("%1 splines, %2 ellipses: ").arg(r ? count(r->sketch, EntityKind::Spline) : -1).arg(r ? count(r->sketch, EntityKind::Ellipse) : -1) + "two SPLINEs and the partial ELLIPSE are splines, the full ELLIPSE is an ellipse: " + error);
    if (r) {
        u.check(r->warnings.join(';').contains("Partial ELLIPSE"), "partial ellipse is reported");
        for (const auto &e : r->sketch.entities)
            if (e.kind == EntityKind::Ellipse)
                u.near(e.radius, 15, 1e-9, "ellipse minor radius = ratio x major");
        // The control-point spline is clamped: it starts and ends on its end control points.
        bool clamped = false;
        for (const auto &e : r->sketch.entities)
            if (e.kind == EntityKind::Spline && std::hypot(pointAt(r->sketch, e.a).x() - 300, pointAt(r->sketch, e.a).y() - 100) < 1e-9)
                clamped = std::hypot(pointAt(r->sketch, e.b).x() - 360, pointAt(r->sketch, e.b).y() - 100) < 1e-9 && e.fit.size() == 9;
        u.check(clamped, "control-point SPLINE is sampled from (300, 100) to (360, 100) in 9 points");
        QString why;
        u.check(Sketch::fromJson(r->sketch.toJson(), &why).has_value(), "spline and ellipse sketch is valid: " + why);
    }
    DxfOptions mm;
    const auto inch = read(bytes("units-inch.dxf"), mm, &error);
    u.check(inch.has_value(), "inch file reads: " + error);
    if (inch) {
        u.check(inch->fileUnits == "in", "file units in");
        double maxY = 0;
        for (const auto &p : inch->sketch.points)
            maxY = std::max(maxY, p.y);
        u.near(maxY, 50.8, 1e-9, "2 in is 50.8 mm");
        for (const auto &e : inch->sketch.entities)
            if (e.kind == EntityKind::Circle)
                u.near(e.radius, 12.7, 1e-9, "0.5 in radius is 12.7 mm");
        u.check(count(inch->sketch, EntityKind::Line) == 4, "R12 POLYLINE with VERTEX and SEQEND gives 4 lines");
    }
    DxfOptions toInch;
    toInch.targetUnits = "in";
    const auto same = read(bytes("units-inch.dxf"), toInch, &error);
    double maxY = 0;
    if (same)
        for (const auto &p : same->sketch.points)
            maxY = std::max(maxY, p.y);
    u.check(same && std::fabs(maxY - 2) < 1e-12, "inch to inch keeps the numbers");
    QByteArray unitless = bytes("units-inch.dxf");
    unitless.replace("$INSUNITS\r\n70\r\n1\r\n", "$INSUNITS\r\n70\r\n0\r\n");
    const auto none = read(unitless, mm, &error);
    u.check(none && none->fileUnits == "unitless" && none->warnings.join(';').contains("does not state its units"), "unitless file warns");
}

UNIT_SUITE(dxfReaderErrors)
{
    QString error;
    QByteArray data = bytes("bracket.dxf");
    QList<QByteArray> lines = data.split('\n');
    // Line 21 holds a group code in the ENTITIES section; replace it with text.
    int index = -1;
    for (int i = 0; i < lines.size(); ++i)
        if (lines[i].trimmed() == "LINE") {
            index = i + 1;                    // the "8" group code after the first LINE
            break;
        }
    lines[index] = "eight\r";
    u.check(!read(lines.join('\n'), {}, &error) && error.startsWith(QString("line %1:").arg(index + 1)) && error.contains("group code"),
            "malformed pair stream names the line: " + error);
    u.check(!read("0\r\nSECTION\r\n2\r\nENTITIES\r\n0\r\nLINE\r\n10", {}, &error) && error.contains("ends before the value"), "value missing at end: " + error);
    u.check(!read("0\r\nSECTION\r\n2\r\nENTITIES\r\n0\r\nARC\r\n10\r\n0\r\n20\r\n0\r\n40\r\n-1\r\n0\r\nENDSEC\r\n0\r\nEOF\r\n", {}, &error)
                && error.startsWith("line 5:") && error.contains("positive radius"),
            "ARC with a negative radius names the line of its entity code");
    u.check(!read("0\r\nSECTION\r\n2\r\nENTITIES\r\n0\r\nTEXT\r\n0\r\nENDSEC\r\n0\r\nEOF\r\n", {}, &error) && error.contains("no LINE"), "nothing importable: " + error);
    DxfOptions missing;
    missing.layer = "NOPE";
    u.check(!read(bytes("bracket.dxf"), missing, &error) && error.contains("no layer 'NOPE'"), "unknown layer: " + error);
    DxfOptions badUnits;
    badUnits.targetUnits = "furlong";
    u.check(!read(bytes("bracket.dxf"), badUnits, &error) && error.contains("furlong"), "unknown target units: " + error);
    DxfOptions stop;
    stop.cancelled = [] { return true; };
    u.check(!read(bytes("bracket.dxf"), stop, &error) && error == "Cancelled", "cancel stops the read");
}
