#include "unit.h"
#include "fluid/wallfields.h"
using namespace Fluid;
static Vec3 add(Vec3 a, Vec3 b, double t = 1) { return {a.x + t * b.x, a.y + t * b.y, a.z + t * b.z}; }
UNIT_SUITE(planeFields)
{
    // Tilted plane through (0.3,-0.2,0.5): orthonormal eu, ev, n = eu x ev.
    const double s = 1 / std::sqrt(2.0);
    const PlaneFrame f{{0.3, -0.2, 0.5}, {s, 0, s}, {0, 1, 0}, {-s, 0, s}};
    const Vec3 g{0.2, -0.3, -std::sqrt(1 - 0.13)};
    for (Density d : {Density::Wetting, Density::Content, Density::Gravity}) {
        const FieldText w = planeField(d, f, g);
        // Triangle counter-clockwise about n.
        const Vec3 a = add(f.origin, f.eu, 0.1), b = add(add(f.origin, f.eu, 1.2), f.ev, 0.3), c = add(add(f.origin, f.eu, 0.4), f.ev, 1.1);
        const double circulation = lineIntegral(w, a, b) + lineIntegral(w, b, c) + lineIntegral(w, c, a);
        // Area integral: 4^5 subtriangles, 3-point midpoint rule (exact for degree 2 per subtriangle).
        double area = 0;
        std::function<void(Vec3, Vec3, Vec3, int)> split = [&](Vec3 p, Vec3 q, Vec3 r, int depth) {
            if (depth == 0) {
                const Vec3 pq = add(p, add(q, p, -1), 0.5), qr = add(q, add(r, q, -1), 0.5), rp = add(r, add(p, r, -1), 0.5);
                const Vec3 e1 = add(q, p, -1), e2 = add(r, p, -1);
                const double cx = e1.y * e2.z - e1.z * e2.y, cy = e1.z * e2.x - e1.x * e2.z, cz = e1.x * e2.y - e1.y * e2.x;
                const double A = 0.5 * std::sqrt(cx * cx + cy * cy + cz * cz);
                area += A / 3 * (densityAt(d, pq, f.n, g) + densityAt(d, qr, f.n, g) + densityAt(d, rp, f.n, g));
                return;
            }
            const Vec3 pq = add(p, add(q, p, -1), 0.5), qr = add(q, add(r, q, -1), 0.5), rp = add(r, add(p, r, -1), 0.5);
            split(p, pq, rp, depth - 1); split(pq, q, qr, depth - 1); split(rp, qr, r, depth - 1); split(pq, qr, rp, depth - 1);
        };
        split(a, b, c, 5);
        u.near(circulation, area, 1e-12 * qMax(1.0, std::fabs(area)),
               QString("Stokes exact on a tilted plane, density %1").arg(int(d)));
    }
}
