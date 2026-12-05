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

// Plan 2026-12-05 R7 in Results: the explicit listing after fluid_report()
// reproduces the estimator on the same mesh, and Results takes fit on linear
// meshes and patch on quadratic ones, on plane and sphere walls only.
#include "fluid/report.h"
#include "fluid/results.h"
namespace {
// The engine's listing of a cap mesh: 1-based ids, body 1, wall 1 (z = 0).
QString listing(const Fluid::AngleMesh &m)
{
    QString t;auto g=[](double v){return QString::number(v,'g',17);};
    for(int i=0;i<m.vertices.size();++i)t+=QString("fluid_angle v %1 %2 %3 %4\n").arg(i+1).arg(g(m.vertices[i].x),g(m.vertices[i].y),g(m.vertices[i].z));
    for(int e=0;e<m.edges.size();++e)t+=QString("fluid_angle e %1 %2 %3 %4\n").arg(e+1).arg(m.edges[e][0]+1).arg(m.edges[e][1]+1).arg(m.midpoints.isEmpty()?0:m.midpoints[e]+1);
    for(const auto &f:m.facets)t+=QString("fluid_angle f 1 %1 %2 %3\n").arg(f[0]).arg(f[1]).arg(f[2]);
    for(int e=0;e<m.edges.size();++e)if(m.edgeOnWall[e])t+=QString("fluid_angle w 1 1 %1 0 0 1\n").arg(e+1);
    for(int v=0;v<m.vertices.size();++v)if(m.vertexOnWall[v])t+=QString("fluid_angle n 1 1 %1 0 0 1\n").arg(v+1);
    return t+"fluid_angle end\n";
}
Fluid::GeneratedStudy planeStudy(Fluid::SurfaceType type=Fluid::SurfaceType::Plane)
{
    Fluid::GeneratedStudy s;Fluid::GeneratedStudy::Wall w;w.label="1";w.body="1";w.name="Plate";w.normal={"0","0","1"};w.planar=type==Fluid::SurfaceType::Plane;
    w.face.surface.type=type;s.reportWalls.append(w);s.bodyNames["1"]="Drop";return s;
}
}
UNIT_SUITE(fluidContactAngleResults)
{
    using namespace Fluid;
    const auto study=planeStudy();
    for(const bool quadratic:{false,true}) {
        const auto m=cap(60,8,48,quadratic);
        AnglePoint centroid;for(const auto &p:m.vertices){centroid.x+=p.x;centroid.y+=p.y;centroid.z+=p.z;}
        centroid={centroid.x/m.vertices.size(),centroid.y/m.vertices.size(),centroid.z/m.vertices.size()};
        const auto direct=estimateContactAngles(m,[](const AnglePoint &){return AnglePoint{0,0,1};},centroid);
        QString why;const auto parsed=parseContactAngles(listing(m),study,&why);
        const QString kind=quadratic?"quadratic":"linear";
        u.check(parsed.size()==1&&why.isEmpty(),kind+" listing parses "+why);
        if(parsed.size()!=1)continue;
        const auto &e=parsed[0].estimates;
        u.check(parsed[0].missingNormals==0,kind+": a normal for every queried point");
        u.check(e.facet&&direct.facet&&e.facet->mean==direct.facet->mean&&e.facet->count==direct.facet->count,kind+": facet estimate identical to the direct one");
        const auto &second=quadratic?e.patch:e.fit;const auto &reference=quadratic?direct.patch:direct.fit;
        // The listing renumbers vertices, so the fit's two-ring sums run in another order: 1e-12, not bits.
        auto near=[](double a,double b){return std::fabs(a-b)<=1e-12*std::fabs(b);};
        u.check(second&&reference&&second->count==reference->count&&near(second->mean,reference->mean)&&near(second->min,reference->min)&&near(second->max,reference->max),
                kind+QString(": second-order estimate matches the direct one at 1e-12 (%1, %2)").arg(second?second->mean:NAN,0,'g',17).arg(reference?reference->mean:NAN,0,'g',17));
        PhysicalResults r;r.walls.append(PhysicalResults::Wall{});r.walls[0].name="Plate";
        addContactAngles(r,study,parsed,kind);
        const auto &a=r.walls[0].secondOrder;
        u.check(a.method==(quadratic?"patch":"fit")&&a.unavailable.isEmpty()&&second&&a.mean==second->mean,kind+": Results takes "+(quadratic?"patch":"fit"));
        u.check(e.facet&&std::fabs(a.mean-60)<0.25*std::fabs(e.facet->mean-60),QString("%1: second-order mean %2 within a quarter of the facet error (facet %3)").arg(kind).arg(a.mean).arg(e.facet?e.facet->mean:NAN));
        const auto rows=resultRows(r,{});
        u.check(std::any_of(rows.cbegin(),rows.cend(),[&](const ResultRow &x){return x.quantity=="Plate angle second-order ("+a.method+") spread"&&x.unit=="deg";}),kind+": second-order rows with spread");
    }
    const auto m=cap(60,4,16,false);const auto parsed=parseContactAngles(listing(m),study,nullptr);
    auto unavailable=[&](const GeneratedStudy &s,const QVector<ContactAngleResult> &angles,const QString &model,const QString &error={}) {
        PhysicalResults r;r.walls.append(PhysicalResults::Wall{});r.walls[0].name="Plate";addContactAngles(r,s,angles,model,error);return r.walls[0].secondOrder;};
    u.check(unavailable(study,parsed,"lagrange").unavailable.contains("Lagrange")&&unavailable(study,parsed,"lagrange").method.isEmpty(),"Lagrange model: unavailable");
    u.check(unavailable(planeStudy(SurfaceType::Cylinder),parsed,"linear").unavailable.contains("not validated for cylinder"),"cylinder wall: not validated");
    u.check(unavailable(planeStudy(SurfaceType::Sphere),parsed,"linear").method=="fit","sphere wall: available");
    u.check(unavailable(study,parsed,QString()).unavailable.contains("model type"),"no published model type: unavailable");
    QString why;auto text=listing(m);
    u.check(parseContactAngles(text.left(text.lastIndexOf("fluid_angle end")),study,&why).isEmpty()&&why.contains("incomplete"),"listing without its end is refused");
    u.check(parseContactAngles(text+"fluid_angle v 1 2 3\n",study,&why).isEmpty()&&why.contains("after its end"),"text after the end is refused");
    u.check(parseContactAngles(text.replace("fluid_angle w 1 1 ","fluid_angle w 1 1 x"),study,&why).isEmpty()&&why.contains("Malformed"),"malformed line refused");
    u.check(unavailable(study,{},"linear","Contact-angle listing is incomplete").unavailable=="Contact-angle listing is incomplete","listing error reported");
    // The command: midpoints only when quadratic, one wall block per report wall, boundary walls by on_boundary.
    auto s2=study;s2.reportWalls[0].boundaries={"2","3"};
    const auto linear=contactAngleCommand(study,false),quad=contactAngleCommand(study,true),boundary=contactAngleCommand(s2,true);
    u.check(!linear.contains("midv")&&quad.contains("fluid_ae.midv")&&linear.contains("where on_constraint 1 do printf \"fluid_angle w 1 1 ")&&linear.endsWith("printf \"fluid_angle end\\n\"; }"),"listing command shape");
    u.check(boundary.contains("where on_boundary 2 or on_boundary 3 do printf \"fluid_angle n 1 1 "),"boundary wall selector");
    u.check(!linear.contains('\n'),"one line, so the report block keeps it inside the redirection");
    // The report parser ignores the listing.
    u.check(parseReport("fluid_report body 1 height 0.5\n"+listing(m)).errors.isEmpty(),"parseReport ignores fluid_angle lines");
}
