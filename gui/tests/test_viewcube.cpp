#include "unit.h"
#include "viewcube.h"
static void rows(const double from[3], double r[3][3]) { ViewCube::rotationFromBasis(ViewCube::basisFrom(from), r); }
UNIT_SUITE(viewCube)
{
    double r[3][3];
    const double front[3] = {1, 0, 0}; rows(front, r);
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j)
        u.near(r[i][j], i == j ? 1 : 0, 1e-15, QString("FRONT is identity [%1][%2]").arg(i).arg(j));
    const double top[3] = {0, 0, 1}; rows(top, r);
    u.near(r[2][0], -1, 1e-15, "TOP up is -X"); u.near(r[1][1], 1, 1e-15, "TOP right is +Y");
    const double bottom[3] = {0, 0, -1}; rows(bottom, r);
    u.near(r[2][0], 1, 1e-15, "BOTTOM up is +X"); u.near(r[1][1], 1, 1e-15, "BOTTOM right is +Y");
    const double right[3] = {0, 1, 0}; rows(right, r);
    u.near(r[1][0], -1, 1e-15, "RIGHT: screen right is -X");
    u.check(ViewCube::targets().size() == 26, "26 targets");
    for (const auto &d : ViewCube::targets()) {
        rows(d.data(), r);
        // right-handed: right = up x from (rows 1 = row 2 x row 0)
        const double c[3] = {r[2][1]*r[0][2]-r[2][2]*r[0][1], r[2][2]*r[0][0]-r[2][0]*r[0][2], r[2][0]*r[0][1]-r[2][1]*r[0][0]};
        u.near(c[0]-r[1][0] + c[1]-r[1][1] + c[2]-r[1][2], 0, 1e-12, "target basis is right-handed");
    }
    // Hit-testing with the identity camera: the centre is FRONT, just under the
    // top edge of the front face is the FRONT/TOP edge.
    double identity[3][3] = {{1,0,0},{0,1,0},{0,0,1}};
    const auto l = ViewCube::layout(QRectF(0, 0, 800, 600));
    u.near(l.cube.top(),16,0,"cube has the specified top margin");
    u.near(800-l.cube.right(),16,0,"cube has the specified right margin");
    auto hit = ViewCube::hitTest(identity, l, l.cube.center());
    u.check(hit.kind == ViewCube::HitKind::Target && hit.direction[0] > 0.99, "centre click is FRONT");
    const QPointF nearTop = l.cube.center() - QPointF(0, 0.8 * l.pixelsPerUnit);
    hit = ViewCube::hitTest(identity, l, nearTop);
    u.near(hit.direction[0], M_SQRT1_2, 1e-12, "upper band is FRONT/TOP edge (x)");
    u.near(hit.direction[2], M_SQRT1_2, 1e-12, "upper band is FRONT/TOP edge (z)");
    hit = ViewCube::hitTest(identity, l, l.home.center());
    u.check(hit.kind == ViewCube::HitKind::Home, "home button");
    u.check(ViewCube::hitTest(identity,l,l.rollLeft.center()).kind==ViewCube::HitKind::RollLeft &&
            ViewCube::hitTest(identity,l,l.rollRight.center()).kind==ViewCube::HitKind::RollRight,
            "both roll buttons retain their targets");
    u.check(ViewCube::hitTest(identity,l,(l.home.center()+l.rollLeft.center())/2).kind==ViewCube::HitKind::None,
            "gap between buttons stays available to the scene");
}
