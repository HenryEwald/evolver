#include "dxfreader.h"
#include <QHash>
#include <QMap>
#include <QPointF>
#include <QSet>
#include <cmath>

namespace Cad {
using namespace Fluid;
namespace {
constexpr qint64 MaxBytes = 256LL << 20;      // 256 MB of DXF text
constexpr int MaxEntities = 1000000;
constexpr double Pi = 3.14159265358979323846;
struct Pair { int code; QByteArray value; qint64 line; };
struct Raw {                                  // one entity's group codes in order
    QByteArray type;
    qint64 line = 0;
    QVector<Pair> codes;
    QByteArray layer() const { for (const auto &p : codes) if (p.code == 8) return p.value; return "0"; }
};
double unitMetres(const QString &name)
{
    static const QHash<QString, double> units{{"m", 1}, {"cm", 0.01}, {"mm", 0.001}, {"um", 1e-6}, {"in", 0.0254}, {"ft", 0.3048}};
    return units.value(name, 0);
}
// $INSUNITS code -> (name, metres); 0 is unitless.
QPair<QString, double> insunits(int code)
{
    static const QMap<int, QPair<QString, double>> units{
        {1, {"in", 0.0254}}, {2, {"ft", 0.3048}}, {3, {"mi", 1609.344}}, {4, {"mm", 0.001}}, {5, {"cm", 0.01}}, {6, {"m", 1}},
        {7, {"km", 1000}}, {8, {"uin", 2.54e-8}}, {9, {"mil", 2.54e-5}}, {10, {"yd", 0.9144}}, {11, {"A", 1e-10}},
        {12, {"nm", 1e-9}}, {13, {"um", 1e-6}}, {14, {"dm", 0.1}}};
    return units.value(code, {"unitless", 0});
}
SketchEntity newEntity(EntityKind kind)
{
    SketchEntity e{};
    e.kind = kind;
    return e;
}
class Builder {
public:
    Sketch sketch;
    double scale = 1;
    bool mirror = false;                      // OCS with extrusion (0, 0, -1)
    QVector<int> ends;                        // endpoint point ids, for joining
    int point(double x, double y)
    {
        const int id = sketch.points.size();
        sketch.points.append({id, (mirror ? -x : x) * scale, y * scale});
        return id;
    }
    QPointF at(int id) const { return {sketch.points[id].x, sketch.points[id].y}; }
    int entity(SketchEntity e)
    {
        e.id = sketch.entities.size();
        sketch.entities.append(e);
        return e.id;
    }
    void line(int a, int b)
    {
        SketchEntity e = newEntity(EntityKind::Line);
        e.a = a; e.b = b;
        entity(e);
    }
    // A counterclockwise arc from a to b about c (sketch coordinates).
    void arc(int a, int b, int c, double radius)
    {
        SketchEntity e = newEntity(EntityKind::Arc);
        e.a = a; e.b = b; e.centre = c; e.radius = radius;
        entity(e);
    }
};
}

std::optional<DxfResult> readDxf(QIODevice &device, const DxfOptions &options, QString *error)
{
    const auto fail = [&](const QString &why) -> std::optional<DxfResult> {
        if (error)
            *error = why;
        return std::nullopt;
    };
    const auto at = [](qint64 line, const QString &why) { return QString("line %1: %2").arg(line).arg(why); };
    const auto cancelled = [&] { return options.cancelled && options.cancelled(); };
    const double target = unitMetres(options.targetUnits);
    if (!(target > 0))
        return fail("Unknown target units '" + options.targetUnits + "'");
    if (!device.isSequential() && device.size() > MaxBytes)
        return fail(QString("The file is %1 bytes; the DXF limit is %2 bytes").arg(device.size()).arg(MaxBytes));
    // 1. Group code / value pairs.
    QVector<Pair> pairs;
    qint64 line = 0, bytes = 0;
    while (!device.atEnd()) {
        QByteArray code = device.readLine(4096);
        ++line;
        bytes += code.size();
        if (bytes > MaxBytes)
            return fail(QString("The file is over the DXF limit of %1 bytes").arg(MaxBytes));
        if (line % 8192 == 0 && cancelled())
            return fail("Cancelled");
        code = code.trimmed();
        if (code.isEmpty() && device.atEnd())
            break;
        bool ok = false;
        const int number = code.toInt(&ok);
        if (!ok)
            return fail(at(line, "expected a group code, found '" + QString::fromLatin1(code.left(40)) + "'"));
        if (device.atEnd())
            return fail(at(line + 1, "the file ends before the value of group code " + QString::number(number)));
        QByteArray value = device.readLine(1 << 16);
        ++line;
        bytes += value.size();
        while (value.endsWith('\n') || value.endsWith('\r'))
            value.chop(1);
        pairs.append({number, value.trimmed(), line - 1});
        if (number == 0 && value.trimmed() == "EOF")
            break;
    }
    // 2. Sections: header units and the entities.
    DxfResult out;
    double fileMetres = 0;
    QVector<Raw> entities;
    QString section;
    for (int i = 0; i < pairs.size(); ++i) {
        const auto &p = pairs[i];
        if (p.code == 0 && p.value == "SECTION" && i + 1 < pairs.size() && pairs[i + 1].code == 2) {
            section = QString::fromLatin1(pairs[++i].value);
            continue;
        }
        if (p.code == 0 && p.value == "ENDSEC") {
            section.clear();
            continue;
        }
        if (section == "HEADER" && p.code == 9 && p.value == "$INSUNITS") {
            if (i + 1 >= pairs.size() || pairs[i + 1].code != 70)
                return fail(at(p.line, "$INSUNITS without its group 70 value"));
            bool ok = false;
            const int code = pairs[i + 1].value.toInt(&ok);
            if (!ok)
                return fail(at(pairs[i + 1].line, "$INSUNITS is not an integer"));
            const auto unit = insunits(code);
            out.fileUnits = unit.first;
            fileMetres = unit.second;
            ++i;
            continue;
        }
        if (section == "ENTITIES") {
            if (p.code == 0) {
                if (entities.size() >= MaxEntities)
                    return fail(at(p.line, QString("more than %1 entities (the limit)").arg(MaxEntities)));
                entities.append({p.value, p.line, {}});
            } else if (!entities.isEmpty()) {
                entities.last().codes.append(p);
            }
        }
    }
    if (out.fileUnits.isEmpty())
        out.fileUnits = "unitless";
    Builder b;
    b.scale = fileMetres > 0 ? fileMetres / target : 1;
    if (fileMetres <= 0)
        out.warnings << "The file does not state its units; coordinates are read as " + options.targetUnits;
    QSet<QString> layers;
    QMap<QString, int> skipped;
    const auto number = [](const Raw &e, int code, double fallback, bool *ok) {
        for (const auto &p : e.codes)
            if (p.code == code) {
                bool good = false;
                const double x = p.value.toDouble(&good);
                if (!good || !std::isfinite(x)) {
                    *ok = false;
                    return fallback;
                }
                return x;
            }
        return fallback;
    };
    const auto all = [](const Raw &e, int code) {
        QVector<double> values;
        for (const auto &p : e.codes)
            if (p.code == code)
                values.append(p.value.toDouble());
        return values;
    };
    // A polyline vertex list with bulges; shared point ids along the chain.
    const auto polyline = [&](const QVector<QPointF> &v, const QVector<double> &bulge, bool closed) {
        if (v.size() < 2)
            return false;
        QVector<int> ids;
        for (const auto &p : v)
            ids.append(b.point(p.x(), p.y()));
        const int n = v.size(), segments = closed ? n : n - 1;
        for (int k = 0; k < segments; ++k) {
            const int i = ids[k], j = ids[(k + 1) % n];
            double bu = bulge.value(k);
            if (b.mirror)
                bu = -bu;
            const QPointF p0 = b.at(i), p1 = b.at(j);
            const QPointF d = p1 - p0;
            const double c = std::hypot(d.x(), d.y());
            if (c == 0)
                continue;
            if (std::fabs(bu) < 1e-12) {
                b.line(i, j);
                continue;
            }
            const QPointF normal(-d.y() / c, d.x() / c);
            const QPointF centre = (p0 + p1) / 2 + normal * (c / 2 * (1 - bu * bu) / (2 * bu));
            const double radius = std::fabs(c * (1 + bu * bu) / (4 * bu));
            const int ci = b.sketch.points.size();
            b.sketch.points.append({ci, centre.x(), centre.y()});
            bu > 0 ? b.arc(i, j, ci, radius) : b.arc(j, i, ci, radius);
        }
        b.ends << ids;
        return true;
    };
    for (int index = 0; index < entities.size(); ++index) {
        if (index % 4096 == 0 && cancelled())
            return fail("Cancelled");
        const Raw &e = entities[index];
        const QString type = QString::fromLatin1(e.type);
        if (type == "VERTEX" || type == "SEQEND" || type == "EOF" || type == "ENDSEC")
            continue;                         // consumed with their POLYLINE
        const QString layer = QString::fromLatin1(e.layer());
        static const QStringList known{"LINE", "ARC", "CIRCLE", "LWPOLYLINE", "POLYLINE", "SPLINE", "ELLIPSE"};
        if (!known.contains(type)) {
            ++skipped[type];
            continue;
        }
        layers.insert(layer);
        if (!options.layer.isEmpty() && layer != options.layer)
            continue;
        bool ok = true;
        const double nz = number(e, 230, 1, &ok);
        if (std::fabs(number(e, 210, 0, &ok)) > 1e-9 || std::fabs(number(e, 220, 0, &ok)) > 1e-9 || std::fabs(std::fabs(nz) - 1) > 1e-9) {
            ++skipped[type + " out of the XY plane"];
            continue;
        }
        // LINE, SPLINE and ELLIPSE are in world coordinates; the rest in the
        // entity's object coordinate system, mirrored in x for extrusion -z.
        b.mirror = nz < 0 && type != "LINE" && type != "SPLINE" && type != "ELLIPSE";
        if (type == "LINE") {
            const double x0 = number(e, 10, 0, &ok), y0 = number(e, 20, 0, &ok), x1 = number(e, 11, 0, &ok), y1 = number(e, 21, 0, &ok);
            if (!ok)
                return fail(at(e.line, "LINE has a coordinate that is not a number"));
            if (x0 == x1 && y0 == y1) {
                ++skipped["zero-length LINE"];
                continue;
            }
            const int a = b.point(x0, y0), c = b.point(x1, y1);
            b.line(a, c);
            b.ends << a << c;
        } else if (type == "CIRCLE" || type == "ARC") {
            const double cx = number(e, 10, 0, &ok), cy = number(e, 20, 0, &ok), r = number(e, 40, 0, &ok);
            if (!ok || !(r > 0))
                return fail(at(e.line, type + " needs a centre and a positive radius"));
            const int c = b.point(cx, cy);
            if (type == "CIRCLE") {
                SketchEntity circle = newEntity(EntityKind::Circle);
                circle.centre = c;
                circle.radius = r * b.scale;
                b.entity(circle);
                continue;
            }
            double a0 = number(e, 50, 0, &ok) * Pi / 180, a1 = number(e, 51, 0, &ok) * Pi / 180;
            if (!ok)
                return fail(at(e.line, "ARC has an angle that is not a number"));
            const int p0 = b.point(cx + r * std::cos(a0), cy + r * std::sin(a0));
            const int p1 = b.point(cx + r * std::cos(a1), cy + r * std::sin(a1));
            b.mirror ? b.arc(p1, p0, c, r * b.scale) : b.arc(p0, p1, c, r * b.scale);
            b.ends << p0 << p1;
        } else if (type == "LWPOLYLINE") {
            QVector<QPointF> v;
            QVector<double> bulge;
            for (const auto &p : e.codes) {
                bool good = true;
                const double x = p.value.toDouble(&good);
                if ((p.code == 10 || p.code == 20 || p.code == 42) && (!good || !std::isfinite(x)))
                    return fail(at(p.line, "LWPOLYLINE value is not a number"));
                if (p.code == 10) {
                    v.append({x, 0});
                    bulge.append(0);
                } else if (p.code == 20 && !v.isEmpty()) {
                    v.last().setY(x);
                } else if (p.code == 42 && !v.isEmpty()) {
                    bulge.last() = x;
                }
            }
            const bool closed = int(number(e, 70, 0, &ok)) & 1;
            if (!polyline(v, bulge, closed))
                return fail(at(e.line, "LWPOLYLINE needs at least two vertices"));
        } else if (type == "POLYLINE") {
            const int flags = int(number(e, 70, 0, &ok));
            if (flags & (16 | 64)) {
                ++skipped["POLYLINE mesh"];
                continue;
            }
            QVector<QPointF> v;
            QVector<double> bulge;
            int k = index + 1;
            for (; k < entities.size() && entities[k].type == "VERTEX"; ++k) {
                bool good = true;
                const auto &vertex = entities[k];
                v.append({number(vertex, 10, 0, &good), number(vertex, 20, 0, &good)});
                bulge.append(number(vertex, 42, 0, &good));
                if (!good)
                    return fail(at(vertex.line, "VERTEX value is not a number"));
            }
            if (k >= entities.size() || entities[k].type != "SEQEND")
                return fail(at(e.line, "POLYLINE without SEQEND"));
            if (!polyline(v, bulge, flags & 1))
                return fail(at(e.line, "POLYLINE needs at least two vertices"));
        } else if (type == "ELLIPSE") {
            const double cx = number(e, 10, 0, &ok), cy = number(e, 20, 0, &ok), mx = number(e, 11, 0, &ok), my = number(e, 21, 0, &ok);
            const double ratio = number(e, 40, 1, &ok), t0 = number(e, 41, 0, &ok), t1 = number(e, 42, 2 * Pi, &ok);
            if (!ok || !(ratio > 0) || ratio > 1 || (mx == 0 && my == 0))
                return fail(at(e.line, "ELLIPSE needs a centre, a major axis and a ratio in (0, 1]"));
            const double major = std::hypot(mx, my);
            const bool full = std::fabs(std::fabs(t1 - t0) - 2 * Pi) < 1e-6 || (t0 == 0 && t1 == 0);
            if (full) {
                SketchEntity ellipse = newEntity(EntityKind::Ellipse);
                ellipse.centre = b.point(cx, cy);
                ellipse.a = b.point(cx + mx, cy + my);
                ellipse.radius = ratio * major * b.scale;
                b.entity(ellipse);
                continue;
            }
            // A partial ellipse becomes a spline through 17 points of the arc.
            double sweep = t1 - t0;
            while (sweep <= 0)
                sweep += 2 * Pi;
            const double ux = mx, uy = my, vx = -my * ratio, vy = mx * ratio;
            SketchEntity spline = newEntity(EntityKind::Spline);
            for (int k = 0; k <= 16; ++k) {
                const double t = t0 + sweep * k / 16;
                spline.fit.append(b.point(cx + ux * std::cos(t) + vx * std::sin(t), cy + uy * std::cos(t) + vy * std::sin(t)));
                spline.handles.append(-1);
            }
            spline.a = spline.fit.first();
            spline.b = spline.fit.last();
            b.entity(spline);
            b.ends << spline.a << spline.b;
            out.warnings << QString("Partial ELLIPSE at line %1 is a spline through 17 points").arg(e.line);
        } else if (type == "SPLINE") {
            const int flags = int(number(e, 70, 0, &ok));
            const int degree = int(number(e, 71, 3, &ok));
            QVector<QPointF> fit, control;
            const auto fx = all(e, 11), fy = all(e, 21), cxs = all(e, 10), cys = all(e, 20);
            for (int k = 0; k < std::min(fx.size(), fy.size()); ++k)
                fit.append({fx[k], fy[k]});
            for (int k = 0; k < std::min(cxs.size(), cys.size()); ++k)
                control.append({cxs[k], cys[k]});
            if (fit.size() < 2) {
                // Sample the B-spline from its control points and knots (de Boor).
                const auto knots = all(e, 40);
                auto weights = all(e, 41);
                const int n = control.size();
                if (degree < 1 || n <= degree || knots.size() != n + degree + 1)
                    return fail(at(e.line, QString("SPLINE knot count %1 does not match %2 control points of degree %3").arg(knots.size()).arg(n).arg(degree)));
                if (weights.size() != n)
                    weights = QVector<double>(n, 1.0);
                const double u0 = knots[degree], u1 = knots[n];
                const int samples = std::max(8, 2 * n);
                for (int s = 0; s <= samples; ++s) {
                    const double t = s == samples ? u1 : u0 + (u1 - u0) * s / samples;
                    int span = degree;
                    while (span < n - 1 && knots[span + 1] <= t)
                        ++span;
                    QVector<double> wx(degree + 1), wy(degree + 1), ww(degree + 1);
                    for (int j = 0; j <= degree; ++j) {
                        const int c = span - degree + j;
                        ww[j] = weights[c];
                        wx[j] = control[c].x() * ww[j];
                        wy[j] = control[c].y() * ww[j];
                    }
                    for (int r = 1; r <= degree; ++r)
                        for (int j = degree; j >= r; --j) {
                            const int i = span - degree + j;
                            const double denom = knots[i + degree - r + 1] - knots[i];
                            const double alpha = denom > 0 ? (t - knots[i]) / denom : 0;
                            wx[j] = (1 - alpha) * wx[j - 1] + alpha * wx[j];
                            wy[j] = (1 - alpha) * wy[j - 1] + alpha * wy[j];
                            ww[j] = (1 - alpha) * ww[j - 1] + alpha * ww[j];
                        }
                    if (!(std::fabs(ww[degree]) > 0))
                        return fail(at(e.line, "SPLINE has a zero weight"));
                    fit.append({wx[degree] / ww[degree], wy[degree] / ww[degree]});
                }
            }
            for (const auto &p : fit)
                if (!std::isfinite(p.x()) || !std::isfinite(p.y()))
                    return fail(at(e.line, "SPLINE has a coordinate that is not a number"));
            bool closed = (flags & 1) || (fit.size() > 2 && fit.first() == fit.last());
            if (closed && fit.first() == fit.last())
                fit.removeLast();
            if (fit.size() < 2 || (closed && fit.size() < 3))
                return fail(at(e.line, "SPLINE needs at least two points"));
            SketchEntity spline = newEntity(EntityKind::Spline);
            for (const auto &p : fit) {
                spline.fit.append(b.point(p.x(), p.y()));
                spline.handles.append(-1);
            }
            if (closed) {
                spline.fit.append(spline.fit.first());
                spline.handles.append(-1);
            }
            spline.a = spline.fit.first();
            spline.b = spline.fit.last();
            b.entity(spline);
            if (!closed)
                b.ends << spline.a << spline.b;
        }
        if (!ok)
            return fail(at(e.line, type + " has a value that is not a number"));
    }
    // 3. Join endpoints within the tolerance: snap to the first and record
    // a coincident constraint (points already shared by a polyline are one id).
    const double h = options.joinTolerance > 0 ? options.joinTolerance : 0;
    QHash<QPair<qint64, qint64>, QVector<int>> grid;
    QSet<int> seen;
    int constraintId = 0;
    for (int id : b.ends) {
        if (seen.contains(id))
            continue;
        seen.insert(id);
        auto &p = b.sketch.points[id];
        const qint64 gx = h > 0 ? qint64(std::floor(p.x / h)) : 0, gy = h > 0 ? qint64(std::floor(p.y / h)) : 0;
        int found = -1;
        for (int dx = -1; dx <= 1 && found < 0; ++dx)
            for (int dy = -1; dy <= 1 && found < 0; ++dy)
                for (int other : grid.value({gx + dx, gy + dy}))
                    if (std::hypot(b.sketch.points[other].x - p.x, b.sketch.points[other].y - p.y) <= h) {
                        found = other;
                        break;
                    }
        if (found < 0) {
            grid[{gx, gy}].append(id);
            continue;
        }
        p.x = b.sketch.points[found].x;
        p.y = b.sketch.points[found].y;
        SketchConstraint join{};
        join.id = constraintId++;
        join.kind = ConstraintKind::Coincident;
        join.refs = {found, id};
        b.sketch.constraints.append(join);
    }
    for (auto i = skipped.cbegin(); i != skipped.cend(); ++i)
        out.warnings << QString("Skipped %1 %2 %3").arg(i.value()).arg(i.key()).arg(i.value() == 1 ? "entity" : "entities");
    out.layers = QStringList(layers.cbegin(), layers.cend());
    out.layers.sort();
    if (!options.layer.isEmpty() && !layers.contains(options.layer))
        return fail("The file has no layer '" + options.layer + "'");
    if (b.sketch.entities.isEmpty())
        return fail("The file has no LINE, ARC, CIRCLE, polyline, SPLINE or ELLIPSE to import");
    b.sketch.id = Authoring::newAuthorId();
    b.sketch.name = "DXF import";
    b.sketch.source.kind = "dxf";
    out.sketch = b.sketch;
    return out;
}
}
