#include "seamseed.h"
#include "vecmath.h"
#include <QSet>
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
const double Pi = std::acos(-1.0);
double wrapped(double angle)
{
    while (angle <= -Pi)
        angle += 2 * Pi;
    while (angle > Pi)
        angle -= 2 * Pi;
    return angle;
}
double ccwFrom(double from, double angle)
{
    double d = std::fmod(angle - from, 2 * Pi);
    if (d < 0)
        d += 2 * Pi;
    return d;
}
double angleOf(QPointF p)
{
    return std::atan2(p.y(), p.x());
}
double cross2(QPointF a, QPointF b)
{
    return a.x() * b.y() - a.y() * b.x();
}
std::optional<QVector<QPointF>> aroundAxis(QVector<QPointF> loop, const QString &name, QStringList *errors)
{
    if (loop.size() > 1 && std::hypot(loop.first().x() - loop.last().x(), loop.first().y() - loop.last().y()) < 1e-12)
        loop.removeLast();
    if (loop.size() < 3) {
        errors->append(name + " needs at least three points");
        return std::nullopt;
    }
    double total = 0;
    int sign = 0;
    for (int i = 0; i < loop.size(); ++i) {
        const QPointF a = loop[i];
        const QPointF b = loop[(i + 1) % loop.size()];
        if (std::hypot(a.x(), a.y()) < 1e-9) {
            errors->append(name + " touches the vane axis");
            return std::nullopt;
        }
        const double step = wrapped(angleOf(b) - angleOf(a));
        const int s = step > 1e-15 ? 1 : (step < -1e-15 ? -1 : 0);
        if (s == 0 || (sign != 0 && s != sign)) {
            errors->append(name + " must go once around the vane axis without turning back");
            return std::nullopt;
        }
        sign = s;
        total += step;
    }
    if (std::fabs(std::fabs(total) - 2 * Pi) > 1e-6) {
        errors->append(name + " must go once around the vane axis");
        return std::nullopt;
    }
    if (total < 0)
        std::reverse(loop.begin(), loop.end());
    return loop;
}
QPointF hit(const QVector<QPointF> &loop, double angle)
{
    const QPointF d(std::cos(angle), std::sin(angle));
    for (int i = 0; i < loop.size(); ++i) {
        const QPointF a = loop[i];
        const QPointF b = loop[(i + 1) % loop.size()];
        const double from = angleOf(a);
        if (ccwFrom(from, angle) <= ccwFrom(from, angleOf(b)) + 1e-15) {
            const double denominator = cross2(d, b - a);
            if (std::fabs(denominator) < 1e-300)
                continue;
            const double lambda = -cross2(d, a) / denominator;
            return a + (b - a) * lambda;
        }
    }
    return QPointF();
}
QVector<QPointF> chain(const QVector<QPointF> &loop, double from, double span)
{
    QVector<QPointF> out{hit(loop, from)};
    QVector<QPair<double, QPointF>> inner;
    for (const auto &p : loop) {
        const double offset = ccwFrom(from, angleOf(p));
        if (offset > 1e-12 && offset < span - 1e-12)
            inner.append({offset, p});
    }
    std::sort(inner.begin(), inner.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    for (const auto &item : inner)
        out.append(item.second);
    out.append(hit(loop, from + span));
    QVector<QPointF> unique;
    for (const auto &p : out) {
        if (unique.isEmpty() || std::hypot(p.x() - unique.last().x(), p.y() - unique.last().y()) > 1e-12)
            unique.append(p);
    }
    return unique;
}
}
SeedState ringState(int count)
{
    return {QVector<bool>(count, true), QVector<bool>(count, true)};
}
QVector<SeedVariant> standardSeeds(int count)
{
    QVector<SeedVariant> out;
    if (count < 2)
        return out;
    out.append({"W" + QString::number(count) + " ring", ringState(count), true});
    SeedState c = ringState(count);
    c.open[count - 1] = false;
    out.append({"W" + QString::number(count - 1), c, true});
    for (int k = count - 2; k >= 1; --k) {
        SeedState s{QVector<bool>(count, false), QVector<bool>(count, false)};
        for (int g = 2 - k; g <= 1; ++g) {
            const int gate = ((g % count) + count) % count;
            s.open[gate] = true;
            s.keep[gate] = true;
            s.keep[(gate + count - 1) % count] = true;
        }
        out.append({"W" + QString::number(k), s, true});
    }
    return out;
}
SeedSummary summarizeSeed(const SeedState &state, int count)
{
    SeedSummary out;
    if (count < 2 || state.keep.size() != count || state.open.size() != count) {
        out.why = "the seed does not match the vane count";
        return out;
    }
    QVector<int> parent(count);
    for (int i = 0; i < count; ++i)
        parent[i] = i;
    auto find = [&](int a) {
        while (parent[a] != a)
            a = parent[a] = parent[parent[a]];
        return a;
    };
    out.effectiveOpen = QVector<bool>(count, false);
    for (int k = 0; k < count; ++k) {
        const int before = (k + count - 1) % count;
        out.effectiveOpen[k] = state.open[k] && state.keep[before] && state.keep[k];
        if (out.effectiveOpen[k]) {
            parent[find(before)] = find(k);
            ++out.crossings;
        }
    }
    QSet<int> roots;
    for (int q = 0; q < count; ++q) {
        if (!state.keep[q])
            continue;
        ++out.kept;
        roots.insert(find(q));
    }
    out.components = int(roots.size());
    out.euler = out.kept == count && out.crossings == count ? 0 : 2;
    out.volumeFraction = double(out.kept) / count;
    if (out.kept == 0)
        out.why = "Keep at least one sector.";
    else if (out.components != 1)
        out.why = "The kept sectors form " + QString::number(out.components) + " separate pieces. Open a crossing between them or drop one.";
    out.valid = out.why.isEmpty();
    out.name = "custom";
    for (const auto &standard : standardSeeds(count)) {
        if (standard.state.keep == state.keep && standard.state.open == state.open)
            out.name = standard.name;
    }
    return out;
}
QString seedStateText(const SeedState &state)
{
    QString keep;
    QString open;
    for (bool k : state.keep)
        keep += k ? '1' : '0';
    for (bool o : state.open)
        open += o ? '1' : '0';
    return "keep=" + keep + ";open=" + open;
}
std::optional<SeedState> parseSeedState(const QString &text, int count)
{
    const auto parts = text.trimmed().split(';');
    if (parts.size() != 2 || !parts[0].startsWith("keep=") || !parts[1].startsWith("open="))
        return std::nullopt;
    const QString keep = parts[0].mid(5);
    const QString open = parts[1].mid(5);
    if (keep.size() != count || open.size() != count)
        return std::nullopt;
    SeedState state;
    for (int i = 0; i < count; ++i) {
        if ((keep[i] != '0' && keep[i] != '1') || (open[i] != '0' && open[i] != '1'))
            return std::nullopt;
        state.keep.append(keep[i] == '1');
        state.open.append(open[i] == '1');
    }
    return state;
}
QString seedVariantsText(const QVector<SeedVariant> &variants)
{
    QStringList lines;
    for (const auto &v : variants)
        lines.append(v.name + "|" + seedStateText(v.state) + "|" + (v.sweep ? "1" : "0"));
    return lines.join('\n');
}
QVector<SeedVariant> parseSeedVariants(const QString &text, int count)
{
    QVector<SeedVariant> out;
    for (const auto &line : text.split('\n', Qt::SkipEmptyParts)) {
        const auto parts = line.split('|');
        if (parts.size() != 3 || parts[0].trimmed().isEmpty())
            continue;
        const auto state = parseSeedState(parts[1], count);
        if (!state)
            continue;
        out.append({parts[0].trimmed(), *state, parts[2].trimmed() == "1"});
    }
    return out;
}
SeamSeed seamSeed(const VaneSet &set, const VaneConstraints &constraints, const QVector<Vec3> &outer3,
                  const QVector<Vec3> &hole3, double t0, double t1, const SeedState &state)
{
    SeamSeed out;
    const int n = set.count;
    const auto summary = summarizeSeed(state, n);
    if (!summary.valid) {
        out.errors.append(summary.why);
        return out;
    }
    if (!(t1 > t0)) {
        out.errors.append("the starting gas needs a positive height");
        return out;
    }
    if (constraints.sectorLocks.size() != n || constraints.seam.size() != n) {
        out.errors.append("vane constraints do not match the vane count");
        return out;
    }
    auto flat = [&](const QVector<Vec3> &loop) {
        QVector<QPointF> points;
        for (const auto &p : loop) {
            const Vec3 r = p - set.point;
            if (std::fabs(dot(r, set.axis) - dot(loop.first() - set.point, set.axis)) > 1e-9 * std::max(1.0, norm(r)))
                return QVector<QPointF>();
            points.append(QPointF(dot(r, set.e1), dot(r, set.e2)));
        }
        return points;
    };
    const auto outerFlat = flat(outer3);
    const auto holeFlat = flat(hole3);
    if (outerFlat.isEmpty() || holeFlat.isEmpty()) {
        out.errors.append("sketch the starting gas on a plane perpendicular to the vane axis, as one loop with one hole");
        return out;
    }
    const auto outer = aroundAxis(outerFlat, "the outer loop", &out.errors);
    const auto hole = aroundAxis(holeFlat, "the inner loop", &out.errors);
    if (!outer || !hole)
        return out;
    const double span = 2 * Pi / n;
    QVector<double> rays;
    for (int k = 0; k < n; ++k)
        rays.append(std::atan2(dot(vaneDirection(set, k), set.e2), dot(vaneDirection(set, k), set.e1)));
    for (int k = 0; k < n; ++k) {
        const QPointF o = hit(*outer, rays[k]);
        const QPointF i = hit(*hole, rays[k]);
        out.outerRadius.append(std::hypot(o.x(), o.y()));
        out.innerRadius.append(std::hypot(i.x(), i.y()));
        if (!(out.innerRadius[k] < out.outerRadius[k] - 1e-12))
            out.errors.append("the inner loop must stay inside the outer loop");
    }
    for (const auto &p : *hole) {
        const double r = std::hypot(p.x(), p.y());
        const QPointF o = hit(*outer, angleOf(p));
        if (!(r < std::hypot(o.x(), o.y()) - 1e-12))
            out.errors.append("the inner loop must stay inside the outer loop");
    }
    out.errors.removeDuplicates();
    if (!out.errors.isEmpty())
        return out;
    // Vertex identity: a ray point is shared when its crossing is open.
    QMap<QString, int> index;
    auto vertex = [&](const QString &key, QPointF p, double t, const QStringList &tags) {
        if (index.contains(key))
            return index.value(key);
        MeshVertex v;
        v.p = set.point + set.e1 * p.x() + set.e2 * p.y() + set.axis * t;
        const double size = std::max(1.0, norm(v.p));
        for (double *component : {&v.p.x, &v.p.y, &v.p.z}) {
            if (std::fabs(*component) < 1e-14 * size)
                *component = 0;
        }
        out.mesh.vertices.append(v);
        out.vertexConstraints.append(tags);
        index[key] = int(out.mesh.vertices.size()) - 1;
        return index.value(key);
    };
    int faceId = 0;
    auto addFace = [&](const QVector<int> &corners, int sector, bool cap, const QPointF *fan = nullptr) {
        Vec3 centre;
        for (int c : corners)
            centre = centre + out.mesh.vertices[c].p;
        centre = centre * (1.0 / corners.size());
        if (fan)
            centre = set.point + set.e1 * fan->x() + set.e2 * fan->y() + set.axis * dot(centre - set.point, set.axis);
        MeshVertex middle;
        middle.p = centre;
        out.mesh.vertices.append(middle);
        out.vertexConstraints.append(constraints.sectorLocks[sector]);
        const int c = int(out.mesh.vertices.size()) - 1;
        for (int i = 0; i < corners.size(); ++i) {
            MeshTriangle triangle;
            triangle.v[0] = c;
            triangle.v[1] = corners[i];
            triangle.v[2] = corners[(i + 1) % corners.size()];
            triangle.face = faceId;
            out.mesh.triangles.append(triangle);
            out.triangleConstraints.append(constraints.sectorLocks[sector]);
            out.triangleSector.append(sector);
            out.triangleCap.append(cap);
        }
        ++faceId;
    };
    out.sectorPolygons.resize(n);
    for (int q = 0; q < n; ++q) {
        const auto oc = chain(*outer, rays[q], span);
        const auto ic = chain(*hole, rays[q], span);
        QVector<QPointF> polygon = oc;
        for (int i = ic.size() - 1; i >= 0; --i)
            polygon.append(ic[i]);
        out.sectorPolygons[q] = polygon;
        if (!state.keep[q])
            continue;
        QPointF middle;
        for (const auto &p : polygon)
            middle += p;
        middle /= polygon.size();
        auto margin = [&](QPointF c) {
            double m = INFINITY;
            for (int i = 0; i < polygon.size(); ++i)
                m = std::min(m, cross2(polygon[i] - c, polygon[(i + 1) % polygon.size()] - c));
            return m;
        };
        bool shifted = false;
        if (margin(middle) <= 1e-15) {
            // When the gas corners miss the vane planes, a sector need not be
            // star-shaped from its vertex average; fan the caps from the
            // sampled interior point that sees every edge best instead.
            QPointF low = polygon.first(), high = low;
            for (const auto &p : polygon) {
                low = QPointF(std::min(low.x(), p.x()), std::min(low.y(), p.y()));
                high = QPointF(std::max(high.x(), p.x()), std::max(high.y(), p.y()));
            }
            double best = margin(middle);
            const int samples = 64;
            for (int i = 1; i < samples; ++i)
                for (int j = 1; j < samples; ++j) {
                    const QPointF c(low.x() + (high.x() - low.x()) * i / samples, low.y() + (high.y() - low.y()) * j / samples);
                    const double m = margin(c);
                    if (m > best) {
                        best = m;
                        middle = c;
                        shifted = true;
                    }
                }
        }
        if (margin(middle) <= 1e-15) {
            out.errors.append("sector " + QString::number(q + 1) + " of the starting gas cannot be fanned from its centre; add corners on the vane planes");
            return out;
        }
        const int next = (q + 1) % n;
        const QStringList &locks = constraints.sectorLocks[q];
        auto key = [&](bool isOuter, int j, int last, bool top) {
            const QString level = top ? "t" : "b";
            const QString loop = isOuter ? "o" : "i";
            if (j == 0 || j == last) {
                const int ray = j == 0 ? q : next;
                const QString base = "R" + QString::number(ray) + loop + level;
                return summary.effectiveOpen[ray] ? base : base + "S" + QString::number(q);
            }
            return "S" + QString::number(q) + loop + QString::number(j) + level;
        };
        auto tags = [&](int j, int last) {
            if (j == 0 || j == last) {
                const int ray = j == 0 ? q : next;
                if (summary.effectiveOpen[ray])
                    return constraints.seam[ray];
            }
            return locks;
        };
        auto at = [&](bool isOuter, int j, bool top) {
            const auto &c = isOuter ? oc : ic;
            const int last = c.size() - 1;
            return vertex(key(isOuter, j, last, top), c[j], top ? t1 : t0, tags(j, last));
        };
        const int lastOuter = oc.size() - 1;
        const int lastInner = ic.size() - 1;
        QVector<int> top;
        for (int j = 0; j <= lastOuter; ++j)
            top.append(at(true, j, true));
        for (int j = lastInner; j >= 0; --j)
            top.append(at(false, j, true));
        addFace(top, q, false, shifted ? &middle : nullptr);
        QVector<int> bottom;
        for (int j = 0; j <= lastOuter; ++j)
            bottom.append(at(true, j, false));
        for (int j = lastInner; j >= 0; --j)
            bottom.append(at(false, j, false));
        std::reverse(bottom.begin(), bottom.end());
        addFace(bottom, q, false, shifted ? &middle : nullptr);
        for (int j = 0; j < lastOuter; ++j)
            addFace({at(true, j, false), at(true, j + 1, false), at(true, j + 1, true), at(true, j, true)}, q, false);
        for (int j = 0; j < lastInner; ++j)
            addFace({at(false, j + 1, false), at(false, j, false), at(false, j, true), at(false, j + 1, true)}, q, false);
        if (!summary.effectiveOpen[q])
            addFace({at(true, 0, false), at(true, 0, true), at(false, 0, true), at(false, 0, false)}, q, true);
        if (!summary.effectiveOpen[next])
            addFace({at(false, lastInner, false), at(false, lastInner, true), at(true, lastOuter, true), at(true, lastOuter, false)}, q, true);
    }
    // Edge constraints: corner-corner edges on one open ray carry its seam; every other edge its sector's locks.
    QMap<int, int> rayOfVertex;
    for (auto it = index.cbegin(); it != index.cend(); ++it) {
        if (it.key().startsWith('R') && !it.key().contains('S'))
            rayOfVertex[it.value()] = it.key().mid(1, it.key().size() - 3).toInt();
    }
    for (int t = 0; t < out.mesh.triangles.size(); ++t) {
        const auto &triangle = out.mesh.triangles[t];
        for (int j = 0; j < 3; ++j) {
            const int a = triangle.v[j];
            const int b = triangle.v[(j + 1) % 3];
            const auto edgeKey = qMakePair(std::min(a, b), std::max(a, b));
            QStringList tags = out.triangleConstraints[t];
            if (rayOfVertex.contains(a) && rayOfVertex.contains(b) && rayOfVertex.value(a) == rayOfVertex.value(b))
                tags = constraints.seam[rayOfVertex.value(a)];
            if (!out.edgeConstraints.contains(edgeKey))
                out.edgeConstraints[edgeKey] = tags;
        }
    }
    for (const auto &triangle : out.mesh.triangles) {
        const Vec3 a = out.mesh.vertices[triangle.v[0]].p - set.point;
        const Vec3 b = out.mesh.vertices[triangle.v[1]].p - set.point;
        const Vec3 c = out.mesh.vertices[triangle.v[2]].p - set.point;
        out.volume += dot(a, cross(b, c)) / 6;
    }
    out.edges = int(out.edgeConstraints.size());
    out.euler = int(out.mesh.vertices.size()) - out.edges + int(out.mesh.triangles.size());
    if (!(out.volume > 0))
        out.errors.append("the starting gas faces are not oriented outward");
    return out;
}
}
