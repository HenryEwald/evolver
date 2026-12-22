#include "stlpreview.h"
#include <QLocale>
#include <cmath>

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

}
