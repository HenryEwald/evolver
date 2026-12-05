#include "contactangle.h"
#include <QHash>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace Fluid {
namespace {
using P = AnglePoint;
P operator+(P a, P b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
P operator-(P a, P b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
P operator*(double s, P a) { return {s*a.x, s*a.y, s*a.z}; }
double dot(P a, P b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
P cross(P a, P b) { return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; }
double norm(P a) { return std::sqrt(dot(a,a)); }
P unit(P a) { const double n = norm(a); return n > 0 ? (1/n)*a : a; }

// Wall direction under the liquid, perpendicular to the line (angle_est.py wall_dir).
P wallDirection(P at, P line, P n, P interior)
{
    P w = unit(cross(n, line));
    P toward = interior - at;
    toward = toward - dot(toward, n)*n;
    return dot(w, toward) > 0 ? w : -1*w;
}
double angleBetween(P t, P line, P w)
{
    t = t - dot(t, line)*line;
    const double c = dot(t, w)/norm(t);
    return std::acos(std::max(-1.0, std::min(1.0, c)))*180/M_PI;
}
AngleSummary summarize(const QVector<std::pair<double,double>> &values)
{
    AngleSummary s; s.count = values.size();
    double weight = 0, sum = 0; s.min = INFINITY; s.max = -INFINITY;
    for(const auto &[w, a]: values) { weight += w; sum += w*a; s.min = std::min(s.min, a); s.max = std::max(s.max, a); }
    s.mean = weight > 0 ? sum/weight : NAN;
    return s;
}
// Least squares by normal equations, 5 unknowns (Gaussian elimination with
// partial pivoting); empty when singular.
std::optional<std::array<double,5>> leastSquares(const QVector<std::array<double,5>> &rows, const QVector<double> &rhs)
{
    double a[5][6] = {};
    for(int k = 0; k < rows.size(); ++k)
        for(int i = 0; i < 5; ++i) {
            for(int j = 0; j < 5; ++j) a[i][j] += rows[k][i]*rows[k][j];
            a[i][5] += rows[k][i]*rhs[k];
        }
    for(int c = 0; c < 5; ++c) {
        int pivot = c;
        for(int r = c+1; r < 5; ++r) if(std::fabs(a[r][c]) > std::fabs(a[pivot][c])) pivot = r;
        if(!(std::fabs(a[pivot][c]) > 1e-300)) return {};
        for(int j = 0; j < 6; ++j) std::swap(a[c][j], a[pivot][j]);
        for(int r = 0; r < 5; ++r) if(r != c) {
            const double f = a[r][c]/a[c][c];
            for(int j = c; j < 6; ++j) a[r][j] -= f*a[c][j];
        }
    }
    std::array<double,5> x{};
    for(int i = 0; i < 5; ++i) x[i] = a[i][5]/a[i][i];
    return x;
}
}

AngleEstimates estimateContactAngles(const AngleMesh &m, const std::function<AnglePoint(const AnglePoint &)> &wallNormal,
                                     const AnglePoint &interior)
{
    AngleEstimates out;
    const auto &V = m.vertices;
    const bool quadratic = !m.midpoints.isEmpty();
    auto ends = [&](int signedEdge) {
        const auto &e = m.edges[std::abs(signedEdge)-1];
        return signedEdge > 0 ? std::array<int,2>{e[0], e[1]} : std::array<int,2>{e[1], e[0]};
    };
    QHash<int, QVector<std::pair<int,int>>> edgeFacets;   // edge index -> (facet, signed edge)
    for(int f = 0; f < m.facets.size(); ++f)
        for(int se: m.facets[f]) edgeFacets[std::abs(se)-1].append({f, se});
    QVector<QSet<int>> adjacent(V.size());
    for(const auto &e: m.edges) { adjacent[e[0]].insert(e[1]); adjacent[e[1]].insert(e[0]); }
    QSet<int> midpointSet;
    for(int v: m.midpoints) if(v >= 0) midpointSet.insert(v);

    QVector<std::pair<double,double>> facet, patch, fit;
    QSet<int> contact;
    for(int e = 0; e < m.edges.size(); ++e) {
        if(!m.edgeOnWall.value(e)) continue;
        const auto faces = edgeFacets.value(e);
        if(faces.size() != 1) continue;
        const auto [f, se] = faces.first();
        const auto [A, B] = ends(se);
        const auto &loop = m.facets[f];
        const int i = int(std::find(loop.cbegin(), loop.cend(), se) - loop.cbegin());
        const int next = loop[(i+1)%3], previous = loop[(i+2)%3];
        const int C = ends(next)[1];
        P line = V[B] - V[A];
        const double L = norm(line);
        line = unit(line);
        const P M = 0.5*(V[A] + V[B]);
        facet.append({L, angleBetween(V[C] - M, line, wallDirection(M, line, wallNormal(M), interior))});
        contact.insert(A); contact.insert(B);
        if(quadratic) {
            const int mAB = m.midpoints.value(std::abs(se)-1, -1), mBC = m.midpoints.value(std::abs(next)-1, -1),
                      mCA = m.midpoints.value(std::abs(previous)-1, -1);
            if(mAB < 0 || mBC < 0 || mCA < 0) continue;
            const P dx = -0.5*V[A] - 0.5*V[B] - 1.0*V[C] - 2.0*V[mAB] + 2.0*V[mBC] + 2.0*V[mCA];
            patch.append({L, angleBetween(dx, line, wallDirection(V[mAB], line, wallNormal(V[mAB]), interior))});
        }
    }
    if(!quadratic) {
        for(int p: contact) {
            QSet<int> ring{p};
            for(int k = 0; k < 2; ++k) { auto grown = ring; for(int q: ring) grown.unite(adjacent[q]); ring = grown; }
            QVector<int> onLine;
            for(int q: adjacent[p]) if(m.vertexOnWall.value(q) && q != p) onLine.append(q);
            if(onLine.size() != 2) continue;
            std::sort(onLine.begin(), onLine.end());
            const P n = wallNormal(V[p]);
            P line = V[onLine[0]] - V[onLine[1]];
            line = unit(line - dot(line, n)*n);
            const P w = wallDirection(V[p], line, n, interior);
            P d{}; int free = 0;
            for(int q: ring) if(!midpointSet.contains(q) && !m.vertexOnWall.value(q)) { d = d + (V[q] - V[p]); ++free; }
            if(!free) continue;
            P t0 = d - dot(d, line)*line;
            t0 = unit(t0);
            const P s0 = cross(line, t0);
            QVector<std::array<double,5>> rows; QVector<double> rhs;
            for(int q: ring) if(q != p && !midpointSet.contains(q)) {
                const P r = V[q] - V[p];
                const double a = dot(r, t0), b = dot(r, line);
                rows.append({a, b, a*a, a*b, b*b}); rhs.append(dot(r, s0));
            }
            if(rows.size() < 5) continue;
            const auto c = leastSquares(rows, rhs);
            if(!c) continue;
            fit.append({1.0, angleBetween(t0 + (*c)[0]*s0, line, w)});
        }
    }
    if(!facet.isEmpty()) out.facet = summarize(facet);
    if(!fit.isEmpty()) out.fit = summarize(fit);
    if(!patch.isEmpty()) out.patch = summarize(patch);
    return out;
}
}
