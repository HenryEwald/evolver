#include "stlpreview.h"
#include <QLocale>
#include <QHash>
#include <algorithm>
#include <cmath>
#include <map>

namespace StlExport {

Fluid::DesignScene previewScene(const Plan &plan, double scale, const Theme::Tokens &tokens, PreviewCounts *counts)
{
    Fluid::DesignScene scene;
    PreviewCounts c;
    if (!plan.problem.isEmpty() || plan.triangles.isEmpty()) { if (counts) *counts = c; return scene; }
    const double k = scale > 0 && std::isfinite(scale) ? 1.0 / scale : 1.0;
    const bool wire = plan.triangles.size() <= kPreviewWireframeTriangles;
    auto rgba = [](const QColor &q, float out[4]) { out[0] = q.redF(); out[1] = q.greenF(); out[2] = q.blueF(); out[3] = 1.f; };
    auto line = [&](const Vec3 &a, const Vec3 &b) {
        return std::array<float, 6>{float(a[0] * k), float(a[1] * k), float(a[2] * k),
                                    float(b[0] * k), float(b[1] * k), float(b[2] * k)};
    };
    for (int i = 0; i < 3; ++i) { scene.low[i] = plan.d.lo[i] * k; scene.high[i] = plan.d.hi[i] * k; }
    scene.triangles.reserve(plan.triangles.size());
    for (int n = 0; n < plan.triangles.size(); ++n) {
        const auto &t = plan.triangles[n];
        const int copy = n < plan.triangleCopy.size() ? plan.triangleCopy[n] : 0;
        Fluid::DesignTriangle d{};
        for (int v = 0; v < 3; ++v)
            for (int i = 0; i < 3; ++i) d.p[v][i] = float(t[v][i] * k);
        const Vec3 e1{t[1][0] - t[0][0], t[1][1] - t[0][1], t[1][2] - t[0][2]};
        const Vec3 e2{t[2][0] - t[0][0], t[2][1] - t[0][1], t[2][2] - t[0][2]};
        Vec3 nrm{e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
        const double len = std::sqrt(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2]);
        for (int i = 0; i < 3; ++i) d.n[i] = len > 0 ? float(nrm[i] / len) : 0.f;
        rgba(copy == 0 ? tokens.frontTint : tokens.finish, d.rgba);
        d.face = copy;
        scene.triangles.append(d);
        ++(copy == 0 ? c.original : c.copies);
        if (wire)
            for (int v = 0; v < 3; ++v) scene.meshLines.append(line(t[v], t[(v + 1) % 3]));
    }
    for (const auto &s : plan.boundarySegments) scene.windowLines.append(line(s[0], s[1]));
    for (const auto &s : plan.seamSegments) scene.pinnedLines.append(line(s[0], s[1]));
    c.boundary = plan.boundarySegments.size();
    c.seam = plan.seamSegments.size();
    if (counts) *counts = c;
    return scene;
}

QString previewChip(const Plan &plan, const QString &label)
{
    QLocale english(QLocale::English);
    return QString("STL preview / %1\n%2 triangles").arg(label, english.toString(qlonglong(plan.triangles.size())));
}

QStringList previewCopyNames(const Plan &plan)
{
    QStringList names{QStringLiteral("Original")};
    int reflected = 0, plain = 0;
    for (int c = 1; c < plan.copyMatrices.size(); ++c) ++(determinant(plan.copyMatrices[c]) < 0 ? reflected : plain);
    int r = 0, q = 0;
    for (int c = 1; c < plan.copyMatrices.size(); ++c) {
        if (determinant(plan.copyMatrices[c]) < 0)
            names << (reflected > 1 ? QString("Reflected copy %1").arg(++r) : QStringLiteral("Reflected copy"));
        else
            names << (plain > 1 ? QString("Copy %1").arg(++q) : QStringLiteral("Copy"));
    }
    return names;
}

QVector<QVector<int>> previewLoops(const QVector<std::array<float, 6>> &lines)
{
    std::map<std::array<float, 3>, int> ids;
    QVector<int> parent;
    auto vertex = [&](const float *p) {
        const std::array<float, 3> k{p[0], p[1], p[2]};
        const auto it = ids.find(k);
        if (it != ids.end()) return it->second;
        const int n = parent.size();
        parent.append(n);
        ids.emplace(k, n);
        return n;
    };
    auto root = [&](int a) {
        while (parent[a] != a) a = parent[a] = parent[parent[a]];
        return a;
    };
    for (const auto &l : lines) {
        const int a = root(vertex(l.data())), b = root(vertex(l.data() + 3));
        if (a != b) parent[b] = a;
    }
    QVector<QVector<int>> loops;
    QHash<int, int> loopOf;
    for (int i = 0; i < lines.size(); ++i) {
        const int r = root(vertex(lines[i].data()));
        auto it = loopOf.find(r);
        if (it == loopOf.end()) { it = loopOf.insert(r, loops.size()); loops.append(QVector<int>()); }
        loops[*it].append(i);
    }
    return loops;
}

QVector<PreviewLabel> previewLabels(const Fluid::DesignScene &scene, const QStringList &copyNames,
                                    const std::function<bool(const float *, QPointF *)> &project,
                                    const QRectF &area, const QFontMetricsF &metrics, const QVector<QRectF> &avoid)
{
    QVector<PreviewLabel> out;
    if (scene.triangles.isEmpty() || area.isEmpty()) return out;
    const float mid[3] = {float((scene.low[0] + scene.high[0]) / 2), float((scene.low[1] + scene.high[1]) / 2),
                          float((scene.low[2] + scene.high[2]) / 2)};
    QPointF centre;
    if (!project(mid, &centre)) centre = area.center();
    QVector<QRectF> taken = avoid;
    const double gap = 12, padX = 6, padY = 3;
    // Push the box from the anchor along dir; if it collides, step further
    // out, then try the opposite side. A label with no free place is omitted.
    auto place = [&](PreviewLabel l, QPointF dir) {
        const double len = std::hypot(dir.x(), dir.y());
        dir = len > 1e-9 ? dir / len : QPointF(0, -1);
        const QSizeF size(metrics.horizontalAdvance(l.text) + 2 * padX, metrics.height() + 2 * padY);
        for (const double side : {1.0, -1.0})
            for (int step = 0; step < 16; ++step) {
                const QPointF d = dir * side;
                const double reach = gap + step * (size.height() / 2 + 2);
                QRectF box(QPointF(), size);
                box.moveCenter(l.anchor + d * reach + QPointF(d.x() * size.width() / 2, d.y() * size.height() / 2));
                if (box.left() < area.left()) box.moveLeft(area.left());
                if (box.right() > area.right()) box.moveRight(area.right());
                if (box.top() < area.top()) box.moveTop(area.top());
                if (box.bottom() > area.bottom()) box.moveBottom(area.bottom());
                if (!area.contains(box)) return;
                bool clear = true;
                for (const auto &t : taken) clear = clear && !t.intersects(box);
                if (!clear) continue;
                l.box = box;
                taken.append(box);
                out.append(l);
                return;
            }
    };
    // Copies: centred under each copy's lowest projected vertex.
    const int stride = std::max<int>(1, scene.triangles.size() / 4000);
    int copies = 0;
    for (const auto &t : scene.triangles) copies = std::max(copies, t.face + 1);
    for (int c = 0; c < copies && c < copyNames.size(); ++c) {
        double sumX = 0, lowest = -1e300;
        int count = 0;
        for (int i = 0; i < scene.triangles.size(); ++i) {
            const auto &t = scene.triangles[i];
            if (t.face != c || (i % stride) != 0) continue;
            for (const auto &p : t.p) {
                QPointF q;
                if (!project(p, &q)) continue;
                sumX += q.x(); ++count; lowest = std::max(lowest, q.y());
            }
        }
        if (count) place({PreviewLabel::Copy, c, copyNames[c], QPointF(sumX / count, lowest), {}}, QPointF(0, 1));
    }
    // Loops and the seam: at the projected point farthest from the centre.
    auto farthest = [&](const QVector<int> &indices, const QVector<std::array<float, 6>> &lines, QPointF *at) {
        double best = -1;
        for (int i : indices)
            for (int e = 0; e < 2; ++e) {
                QPointF q;
                if (!project(lines[i].data() + 3 * e, &q)) continue;
                const double r = std::hypot(q.x() - centre.x(), q.y() - centre.y());
                if (r > best) { best = r; *at = q; }
            }
        return best >= 0;
    };
    const auto loops = previewLoops(scene.windowLines);
    for (int k = 0; k < loops.size(); ++k) {
        QPointF at;
        if (farthest(loops[k], scene.windowLines, &at))
            place({PreviewLabel::Loop, k, QString("Open loop %1").arg(k + 1), at, {}}, at - centre);
    }
    if (!scene.pinnedLines.isEmpty()) {
        QVector<int> all(scene.pinnedLines.size());
        for (int i = 0; i < all.size(); ++i) all[i] = i;
        QPointF at;
        if (farthest(all, scene.pinnedLines, &at))
            place({PreviewLabel::Seam, 0, QStringLiteral("Merged seam"), at, {}}, at - centre);
    }
    return out;
}

}
