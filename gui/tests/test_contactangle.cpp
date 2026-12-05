// Plan 2026-12-05 R7: second-order contact-angle estimators on an exact
// spherical cap that meets the plane z = 0 at a known angle. The audit dumps
// (planes 01 and 06, spheres 07) are compared with angle_est.py in
// planning/fluid/validation/2026-12-05-step-3.
#include "unit.h"
#include "fluid/contactangle.h"
#include <QMap>
#include <cmath>

namespace {
// Cap of a sphere of radius 1 cut by z = 0 with contact angle theta through
// the liquid: centre (0,0,-cos theta), polar angle 0..theta. `rings` rings of
// `around` vertices; quadratic adds a midpoint on the sphere for every edge.
Fluid::AngleMesh cap(double thetaDeg, int rings, int around, bool quadratic)
{
    using namespace Fluid;
    const double th = thetaDeg*M_PI/180, zc = -std::cos(th);
    AngleMesh m;
    auto onSphere = [&](double polar, double az) { return AnglePoint{std::sin(polar)*std::cos(az), std::sin(polar)*std::sin(az), zc + std::cos(polar)}; };
    QVector<QVector<int>> ring;
    m.vertices.append(onSphere(0, 0)); ring.append(QVector<int>{0});
    for(int j = 1; j <= rings; ++j) {
        QVector<int> r;
        for(int k = 0; k < around; ++k) {
            AnglePoint p = onSphere(th*j/rings, 2*M_PI*(k + 0.5*(j%2))/around);
            if(j == rings) p.z = 0;   // exactly on the wall
            r.append(m.vertices.size()); m.vertices.append(p);
        }
        ring.append(r);
    }
    QMap<QPair<int,int>, int> edgeIndex;
    auto edge = [&](int a, int b) {
        const auto key = qMakePair(qMin(a,b), qMax(a,b));
        if(!edgeIndex.contains(key)) { edgeIndex[key] = m.edges.size(); m.edges.append({key.first, key.second}); }
        const int e = edgeIndex[key] + 1;
        return m.edges[e-1][0] == a ? e : -e;
    };
    auto tri = [&](int a, int b, int c) { m.facets.append({edge(a,b), edge(b,c), edge(c,a)}); };
    for(int k = 0; k < around; ++k) tri(0, ring[1][k], ring[1][(k+1)%around]);
    for(int j = 1; j < rings; ++j)
        for(int k = 0; k < around; ++k) {
            const int a = ring[j][k], b = ring[j][(k+1)%around];
            const int c = ring[j+1][(k + (j%2))%around], d = ring[j+1][(k + (j%2) + around - 1)%around];
            tri(a, d, c); tri(a, c, b);
        }
    m.vertexOnWall = QVector<bool>(m.vertices.size(), false);
    for(int v: ring[rings]) m.vertexOnWall[v] = true;
    m.edgeOnWall = QVector<bool>(m.edges.size(), false);
    for(int e = 0; e < m.edges.size(); ++e) m.edgeOnWall[e] = m.vertexOnWall[m.edges[e][0]] && m.vertexOnWall[m.edges[e][1]];
    if(quadratic) {
        // Midpoints on the sphere (or on the wall circle for contact edges).
        const int count = m.edges.size();
        m.midpoints = QVector<int>(count, -1);
        for(int e = 0; e < count; ++e) {
            const auto a = m.vertices[m.edges[e][0]], b = m.vertices[m.edges[e][1]];
            AnglePoint p{(a.x+b.x)/2, (a.y+b.y)/2, (a.z+b.z)/2 - zc};
            const double n = std::sqrt(p.x*p.x + p.y*p.y + p.z*p.z);
            p = {p.x/n, p.y/n, p.z/n + zc};
            if(m.edgeOnWall[e]) p.z = 0;
            m.midpoints[e] = m.vertices.size(); m.vertices.append(p); m.vertexOnWall.append(m.edgeOnWall[e]);
        }
    }
    return m;
}
}

UNIT_SUITE(fluidContactAngleEstimators)
{
    using namespace Fluid;
    const auto down = [](const AnglePoint &) { return AnglePoint{0, 0, -1}; };
    for(const double theta: {45.0, 60.0, 90.0, 120.0}) {
        const auto m = cap(theta, 8, 48, false);
        const auto e = estimateContactAngles(m, down, {0, 0, 0.05});
        const QString t = QString::number(theta);
        u.check(e.facet && e.fit && !e.patch, t+" deg linear: facet and fit, no patch");
        if(!e.facet || !e.fit) continue;
        u.check(e.facet->count == 48 && e.fit->count == 48, t+" deg: one value per contact edge and vertex");
        const double facetError = std::fabs(e.facet->mean - theta), fitError = std::fabs(e.fit->mean - theta);
        u.check(fitError < 0.1 && fitError < 0.25*facetError,
                QString("%1 deg: fit error %2 below 0.1 and a quarter of the facet error %3").arg(t).arg(fitError).arg(facetError));
        u.check(e.fit->max - e.fit->min < 1e-6, t+" deg: axisymmetric cap gives one fitted angle");
        // Halving the mesh size: the facet error falls about 2x (first order), the fit faster.
        const auto fine = estimateContactAngles(cap(theta, 16, 96, false), down, {0, 0, 0.05});
        if(fine.facet && fine.fit) {
            const double facetRatio = facetError/std::fabs(fine.facet->mean - theta);
            u.check(facetRatio > 1.6 && facetRatio < 2.6, QString("%1 deg: facet error ratio %2 is first order").arg(t).arg(facetRatio));
            u.check(std::fabs(fine.fit->mean - theta) < 0.5*fitError + 1e-9, QString("%1 deg: fit error falls faster (%2)").arg(t).arg(std::fabs(fine.fit->mean - theta)));
        }
        const auto q = estimateContactAngles(cap(theta, 4, 24, true), down, {0, 0, 0.05});
        u.check(q.patch && !q.fit, t+" deg quadratic: patch, no fit");
        if(q.patch && q.facet)
            u.check(std::fabs(q.patch->mean - theta) < 0.25*std::fabs(q.facet->mean - theta),
                    QString("%1 deg quadratic: patch %2 closer than facet %3").arg(t).arg(q.patch->mean).arg(q.facet->mean));
    }
    // A tilted wall: rotate the 60 deg cap so the wall normal is general.
    auto m = cap(60, 8, 48, false);
    const double a = 0.7, c = std::cos(a), s = std::sin(a);
    for(auto &p: m.vertices) p = {p.x, c*p.y - s*p.z, s*p.y + c*p.z};
    const auto tilted = estimateContactAngles(m, [&](const AnglePoint &) { return AnglePoint{0, s, -c}; }, {0, -s*0.05, c*0.05});
    u.check(tilted.fit && std::fabs(tilted.fit->mean - 60) < 0.1, "rotated wall gives the same fitted angle");
    // No contact edges, no estimates.
    auto dry = cap(60, 4, 12, false); dry.edgeOnWall.fill(false); dry.vertexOnWall.fill(false);
    const auto none = estimateContactAngles(dry, down, {0, 0, 0.05});
    u.check(!none.facet && !none.fit && !none.patch, "no contact line, no estimate");
}
