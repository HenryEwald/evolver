#include "profiles.h"
#include "revolvedprofile.h"
#include "prismwall.h"
#include "sketchgeom.h"
#include "sketchsolver.h"
#include "vecmath.h"
#include "units.h"
#include "tankvolume.h"
#include "constraintrole.h"
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
// Bound preview sampling before the mesher applies the 200000-facet guard.
int boundedSamples(double count){return int(qBound(1.0,std::ceil(count),4096.0));}
double dot2(QPointF a,QPointF b){return QPointF::dotProduct(a,b);}
double cross2(QPointF a,QPointF b){return a.x()*b.y()-a.y()*b.x();}
double length(QPointF a){return std::hypot(a.x(),a.y());}
// Complete E(m) by the arithmetic-geometric mean; m is the parameter k^2.
double ellipseE(double m){
    if(m>=1)return 1;
    double a=1,b=std::sqrt(1-m),sum=m/2,weight=1;
    for(int i=0;i<64;++i){const double c=(a-b)/2,next=(a+b)/2;sum+=weight*c*c;b=std::sqrt(a*b);a=next;
        if(std::fabs(c)<=2e-16*a)break;weight*=2;}
    return M_PI/(2*a)*(1-sum);
}
using Segments=QVector<ProfileSegment>;
QVector<CubicSegment> pieces(const ProfileSegment &s)
{
    QVector<CubicSegment> out;
    for (int i = 0; i + 3 < s.ctrl.size(); i += 4)
        out << CubicSegment{s.ctrl[i], s.ctrl[i + 1], s.ctrl[i + 2], s.ctrl[i + 3]};
    return out;
}
double area(const Segments &loop)
{
    double a = 0;
    for (const auto &s : loop) {
        if (s.kind == EntityKind::Line) {
            a += cross2(s.a, s.b) / 2;
        } else if (s.kind == EntityKind::Ellipse) {
            a += (s.ccw?1:-1)*M_PI*s.radius*s.minor;
        } else if (s.kind == EntityKind::Spline) {
            for (const auto &piece : pieces(s))
                a += cubicAreaTerm(piece);
        } else {
            a += (cross2(s.centre, s.b - s.a) + s.radius * s.radius * profileSweep(s)) / 2;
        }
    }
    return a;
}
// A polyline along a segment for crossing tests; splines and arcs sampled.
QVector<QPointF> polyline(const ProfileSegment &s)
{
    QVector<QPointF> out;
    if (s.kind == EntityKind::Line) {
        out << s.a << s.b;
        return out;
    }
    const int count = s.kind == EntityKind::Spline ? 64 * int(qMax<qsizetype>(1, s.ctrl.size() / 4)) : 64;
    for (int i = 0; i <= count; ++i)
        out << profilePoint(s, double(i) / count);
    return out;
}
QVector<QPointF> segmentCrossings(QPointF a, QPointF b, QPointF c, QPointF d, double eps)
{
    QVector<QPointF> out;
    const QPointF u = b - a;
    const QPointF v = d - c;
    const double det = cross2(u, v);
    auto onSegment = [eps](QPointF p, QPointF x, QPointF y) {
        const QPointF w = y - x;
        const double l = length(w);
        if (l < eps)
            return length(p - x) <= eps;
        return std::fabs(cross2(w, p - x)) <= eps * l && dot2(p - x, p - y) <= eps * eps;
    };
    if (std::fabs(det) > eps * eps) {
        const QPointF p = a + u * (cross2(c - a, v) / det);
        if (onSegment(p, a, b) && onSegment(p, c, d))
            out << p;
        return out;
    }
    for (QPointF p : {a, b})
        if (onSegment(p, c, d))
            out << p;
    for (QPointF p : {c, d})
        if (onSegment(p, a, b))
            out << p;
    return out;
}
Segments reversed(Segments s){std::reverse(s.begin(),s.end());for(auto &p:s)flipSegment(p);return s;}
bool on(const ProfileSegment &s,QPointF p,double eps){
    if (s.kind == EntityKind::Spline || s.kind == EntityKind::Ellipse) {
        const QVector<QPointF> line = polyline(s);
        for (int i = 0; i + 1 < line.size(); ++i)
            if (!segmentCrossings(p, p, line[i], line[i + 1], eps).isEmpty())
                return true;
        return false;
    }
    if(s.kind==EntityKind::Line)return std::fabs(cross2(s.b-s.a,p-s.a))<=eps*length(s.b-s.a)&&dot2(p-s.a,p-s.b)<=eps*eps;
    if(std::fabs(length(p-s.centre)-s.radius)>eps)return false;if(s.kind==EntityKind::Circle)return true;
    double a=std::atan2(s.a.y()-s.centre.y(),s.a.x()-s.centre.x()),b=std::atan2(p.y()-s.centre.y(),p.x()-s.centre.x());double t=s.ccw?b-a:a-b;while(t<0)t+=2*M_PI;return t<=std::fabs(profileSweep(s))+eps/s.radius;
}
QVector<QPointF> intersections(ProfileSegment a,ProfileSegment b,double eps){QVector<QPointF> candidates,answer;
    if (a.kind == EntityKind::Spline || b.kind == EntityKind::Spline || a.kind == EntityKind::Ellipse || b.kind == EntityKind::Ellipse) {
        const QVector<QPointF> first = polyline(a);
        const QVector<QPointF> second = polyline(b);
        for (int i = 0; i + 1 < first.size(); ++i)
            for (int j = 0; j + 1 < second.size(); ++j)
                for (QPointF p : segmentCrossings(first[i], first[i + 1], second[j], second[j + 1], eps))
                    if (std::none_of(answer.cbegin(), answer.cend(), [&](QPointF q) { return length(p - q) < eps; }))
                        answer.append(p);
        return answer;
    }
    if(a.kind==EntityKind::Line&&b.kind==EntityKind::Line){auto u=a.b-a.a,v=b.b-b.a;double det=cross2(u,v);if(std::fabs(det)>eps*eps)candidates.append(a.a+u*(cross2(b.a-a.a,v)/det));else {for(auto p:{a.a,a.b,b.a,b.b})if(on(a,p,eps)&&on(b,p,eps))candidates.append(p);}}
    else if(a.kind==EntityKind::Line||b.kind==EntityKind::Line){if(b.kind==EntityKind::Line)std::swap(a,b);auto u=a.b-a.a,w=a.a-b.centre;double A=dot2(u,u),B=2*dot2(u,w),C=dot2(w,w)-b.radius*b.radius,D=B*B-4*A*C;if(D>=-eps*eps&&A>eps*eps){D=std::sqrt(qMax(0.0,D));candidates<<a.a+u*((-B+D)/(2*A))<<a.a+u*((-B-D)/(2*A));}}
    else {auto u=b.centre-a.centre;double d=length(u);if(d<eps&&std::fabs(a.radius-b.radius)<eps){candidates<<a.a<<a.b<<b.a<<b.b;}
        else if(d>eps&&d<=a.radius+b.radius+eps&&d>=std::fabs(a.radius-b.radius)-eps){double t=(a.radius*a.radius-b.radius*b.radius+d*d)/(2*d),h=std::sqrt(qMax(0.0,a.radius*a.radius-t*t));auto p=a.centre+u*(t/d),v=QPointF(-u.y(),u.x())*(h/d);candidates<<p+v<<p-v;}}
    for(auto p:candidates)if(on(a,p,eps)&&on(b,p,eps)&&std::none_of(answer.cbegin(),answer.cend(),[&](auto q){return length(p-q)<eps;}))answer.append(p);return answer;
}
// A spline crossing itself: two non-neighbouring polyline pieces meet.
bool selfCrosses(const ProfileSegment &s, double eps)
{
    const QVector<QPointF> line = polyline(s);
    const int n = int(line.size()) - 1;
    const bool closed = length(line.first() - line.last()) < eps;
    for (int i = 0; i < n; ++i)
        for (int j = i + 2; j < n; ++j) {
            if (closed && i == 0 && j == n - 1)
                continue;
            if (!segmentCrossings(line[i], line[i + 1], line[j], line[j + 1], eps).isEmpty())
                return true;
        }
    return false;
}
bool inside(const Segments &loop,QPointF p){bool result=false;QVector<QPointF> polygon;for(auto s:loop){int n=s.kind==EntityKind::Line?1:128;for(int i=0;i<n;++i)polygon.append(profilePoint(s,double(i)/n));}
    for(int i=0,j=polygon.size()-1;i<polygon.size();j=i++){auto a=polygon[i],b=polygon[j];if((a.y()>p.y())!=(b.y()>p.y())&&p.x()<(b.x()-a.x())*(p.y()-a.y())/(b.y()-a.y())+a.x())result=!result;}return result;
}
}
void flipSegment(ProfileSegment &s)
{
    std::swap(s.a, s.b);
    s.ccw = !s.ccw;
    std::reverse(s.ctrl.begin(), s.ctrl.end());
}
double segmentLength(const ProfileSegment &s)
{
    if (s.kind == EntityKind::Ellipse)
        return 4*s.radius*ellipseE(1-(s.minor/s.radius)*(s.minor/s.radius));
    if (s.kind == EntityKind::Line)
        return length(s.b - s.a);
    if (s.kind == EntityKind::Spline) {
        double total = 0;
        for (const auto &piece : pieces(s))
            total += cubicLength(piece);
        return total;
    }
    return s.radius * std::fabs(profileSweep(s));
}
QPointF profileDerivative(const ProfileSegment &s, double t)
{
    if(s.kind==EntityKind::Ellipse){const double angle=2*M_PI*t,sign=s.ccw?1:-1;return s.axis*(-2*M_PI*s.radius*std::sin(angle))+QPointF(-s.axis.y(),s.axis.x())*(sign*2*M_PI*s.minor*std::cos(angle));}
    if (s.kind == EntityKind::Line)
        return s.b - s.a;
    if (s.kind == EntityKind::Spline)
        return splineDerivative(pieces(s), t);
    const double sweep = profileSweep(s);
    const double angle = std::atan2(s.a.y() - s.centre.y(), s.a.x() - s.centre.x()) + sweep * t;
    return QPointF(-std::sin(angle), std::cos(angle)) * (s.radius * sweep);
}
double profileSweep(const ProfileSegment &s){if(s.kind==EntityKind::Spline||s.kind==EntityKind::Line)return 0;if(s.kind==EntityKind::Circle||s.kind==EntityKind::Ellipse)return s.ccw?2*M_PI:-2*M_PI;double a=std::atan2(s.a.y()-s.centre.y(),s.a.x()-s.centre.x()),b=std::atan2(s.b.y()-s.centre.y(),s.b.x()-s.centre.x());double t=b-a;if(s.ccw){while(t<=0)t+=2*M_PI;}else {while(t>=0)t-=2*M_PI;}return t;}
QPointF profilePoint(const ProfileSegment &s,double t){if(s.kind==EntityKind::Line)return s.a+(s.b-s.a)*t;if(s.kind==EntityKind::Spline)return splinePoint(pieces(s),t);if(s.kind==EntityKind::Ellipse)return s.centre+s.axis*(s.radius*std::cos(2*M_PI*t))+QPointF(-s.axis.y(),s.axis.x())*((s.ccw?1:-1)*s.minor*std::sin(2*M_PI*t));double a=std::atan2(s.a.y()-s.centre.y(),s.a.x()-s.centre.x())+profileSweep(s)*t;return s.centre+QPointF(std::cos(a),std::sin(a))*s.radius;}
// The sketch's non-construction entities as segments: open and closed paths in
// `lines`, whole circles and closed splines in `loops`. Shared by profiles() and
// openChains() so both read a sketch the same way.
struct SketchSegments{Segments lines;QVector<Segments> loops;double eps=1e-9;};
SketchSegments collectSegments(const Sketch &s,QStringList *why)
{
    SketchSegments out;
    QMap<int,QPointF> points;
    double scale=1;
    for(auto p:s.points){
        points[p.id]={p.x,p.y};
        scale=qMax(scale,qMax(std::fabs(p.x),std::fabs(p.y)));
    }
    out.eps=1e-9*scale;
    const double eps=out.eps;
    for(auto e:s.entities){
        if(e.construction)
            continue;
        if(e.kind!=EntityKind::Circle&&e.kind!=EntityKind::Ellipse&&(!points.contains(e.a)||!points.contains(e.b))){
            *why<<"profile missing point";
            continue;
        }
        if((e.kind==EntityKind::Arc||e.kind==EntityKind::Circle||e.kind==EntityKind::Ellipse)&&(!points.contains(e.centre)||!(e.radius>0)||!std::isfinite(e.radius))){
            *why<<"profile invalid circle";
            continue;
        }
        ProfileSegment p{e.kind,points.value(e.a),points.value(e.b),points.value(e.centre),e.radius,true};
        if(e.kind==EntityKind::Ellipse){
            const QPointF axis=points.value(e.a)-p.centre;const double major=length(axis);
            if(!points.contains(e.a)||!(major>0)||!std::isfinite(major)||e.radius>major){*why<<"profile invalid ellipse: the minor radius must not exceed the major radius";continue;}
            p.radius=major;p.minor=e.radius;p.axis=axis/major;p.a=p.b=points.value(e.a);out.loops.append({p});continue;
        }
        if(e.kind==EntityKind::Spline){
            bool known=true;
            for(int id:entityPointIds(e))
                known&=points.contains(id);
            if(!known){
                *why<<"profile missing point";
                continue;
            }
            for(const auto &piece:splineSegments(s,e))
                p.ctrl<<piece.p0<<piece.c0<<piece.c1<<piece.p1;
            if(e.a==e.b){
                out.loops.append({p});
                continue;
            }
        }
        if(e.kind==EntityKind::Circle){
            p.a=p.b=p.centre+QPointF(e.radius,0);
            out.loops.append({p});
        }else if(length(p.a-p.b)<eps){
            *why<<"profile has zero length segment";
        }else{
            if(e.kind==EntityKind::Arc&&(std::fabs(length(p.a-p.centre)-p.radius)>eps||std::fabs(length(p.b-p.centre)-p.radius)>eps))
                *why<<"profile arc endpoints are off circle";
            out.lines.append(p);
        }
    }
    return out;
}
QVector<Profile> profiles(const Sketch &s,QStringList *errors){QStringList why;QVector<Profile> result;
    const SketchSegments collected=collectSegments(s,&why);
    const double eps=collected.eps;
    QVector<Segments> loops=collected.loops;
    const Segments lines=collected.lines;
    QSet<int> used;
    for(int start=0;start<lines.size();++start){if(used.contains(start))continue;Segments loop;int next=start;QPointF first=lines[start].a,last=first;
        for(int steps=0;steps<=lines.size();++steps){if(used.contains(next))break;auto p=lines[next];if(length(last-p.a)>eps)flipSegment(p);loop.append(p);used.insert(next);last=p.b;if(length(last-first)<eps)break;
            next=-1;for(int i=0;i<lines.size();++i)if(!used.contains(i)&&(length(lines[i].a-last)<eps||length(lines[i].b-last)<eps)){if(next!=-1){why<<"profile branches at a point";break;}next=i;}if(next<0)break;}
        if(length(last-first)>=eps)why<<"profile is not closed";else loops.append(loop);
    }
    for(int i=0;i<loops.size();++i)for(int j=i;j<loops.size();++j)for(int a=0;a<loops[i].size();++a)for(int b=0;b<loops[j].size();++b){if(i==j&&b<=a)continue;
        for(auto p:intersections(loops[i][a],loops[j][b],eps)){const bool adjacent=i==j&&(b==a+1||(a==0&&b==loops[i].size()-1));const bool endpoint=(length(p-loops[i][a].a)<eps||length(p-loops[i][a].b)<eps)&&(length(p-loops[j][b].a)<eps||length(p-loops[j][b].b)<eps);if(!adjacent||!endpoint)why<<"profile crosses itself";}}
    for (const auto &l : loops)
        for (const auto &segment : l)
            if (segment.kind == EntityKind::Spline && selfCrosses(segment, eps))
                why << "profile crosses itself";
    for(auto l:loops)if(std::fabs(area(l))<=eps*eps)why<<"profile has zero area";
    if(!why.isEmpty()){why.removeDuplicates();if(errors)*errors=why;return {};}
    QVector<int> depth(loops.size(),0),parent(loops.size(),-1),profileIndex(loops.size(),-1);
    for(int i=0;i<loops.size();++i){double smallest=INFINITY;for(int j=0;j<loops.size();++j)if(i!=j&&inside(loops[j],loops[i][0].a)){++depth[i];double a=std::fabs(area(loops[j]));if(a<smallest){smallest=a;parent[i]=j;}}}
    for(int i=0;i<loops.size();++i)if(depth[i]%2==0){profileIndex[i]=result.size();result.append({area(loops[i])>0?loops[i]:reversed(loops[i]),{}});}
    for(int i=0;i<loops.size();++i)if(depth[i]%2==1)result[profileIndex[parent[i]]].holes.append(area(loops[i])<0?loops[i]:reversed(loops[i]));
    if(errors)*errors=why;return result;
}

QVector<Segments> openChains(const Sketch &s,QStringList *errors)
{
    QStringList ignored;
    const SketchSegments collected=collectSegments(s,&ignored);
    const Segments &segments=collected.lines;
    const double eps=collected.eps;
    auto touching=[&](int self,QPointF at,const QSet<int> &skip){
        QVector<int> found;
        for(int i=0;i<segments.size();++i){
            if(i==self||skip.contains(i))
                continue;
            if(length(segments[i].a-at)<eps||length(segments[i].b-at)<eps)
                found.append(i);
        }
        return found;
    };
    QVector<Segments> chains;
    QSet<int> used;
    const QSet<int> none;
    QStringList why;
    for(int start=0;start<segments.size();++start){
        if(used.contains(start))
            continue;
        const bool freeA=touching(start,segments[start].a,none).isEmpty();
        const bool freeB=touching(start,segments[start].b,none).isEmpty();
        if(!freeA&&!freeB)
            continue;
        auto first=segments[start];
        if(!freeA)
            flipSegment(first);
        Segments chain{first};
        used.insert(start);
        int self=start;
        bool branched=false;
        while(true){
            const QPointF last=chain.last().b;
            if(touching(self,last,none).size()>1){
                branched=true;
                break;
            }
            const auto next=touching(self,last,used);
            if(next.isEmpty())
                break;
            auto p=segments[next[0]];
            if(length(p.a-last)>=eps)
                flipSegment(p);
            chain.append(p);
            used.insert(next[0]);
            self=next[0];
        }
        if(branched)
            why<<"profile branches at a point";
        else
            chains.append(chain);
    }
    why.removeDuplicates();
    if(errors)
        *errors=why;
    return chains;
}
bool openProfileRole(Role role){
    return role == Role::Wall || role == Role::Film || role == Role::Constraint;
}

std::optional<PlaneFrame> sketchPlaneFrame(const FluidDesign &d,const Sketch &s,QString *error) {
    if(error)error->clear();auto fail=[&](QString why)->std::optional<PlaneFrame>{if(error)*error=why;return {};};
    Evaluator e(d);auto offset=e.length(s.offset,error);if(!offset)return {};
    SketchPlane planeBase=s.plane;
    if(!s.planeRef.isEmpty()&&s.plane!=SketchPlane::Face){
        // R5: the construction plane supplies the base and its own offset; the sketch offset adds to it.
        const ConstructionPlane *plane=nullptr;
        for(const auto &candidate:d.planes){
            if(candidate.id==s.planeRef)
                plane=&candidate;
        }
        if(!plane)
            return fail("sketch construction plane is missing");
        auto planeOffset=e.length(plane->offset,error);
        if(!planeOffset)
            return {};
        if(plane->base=="xy")
            planeBase=SketchPlane::XY;
        else if(plane->base=="xz")
            planeBase=SketchPlane::XZ;
        else if(plane->base=="yz")
            planeBase=SketchPlane::YZ;
        else
            return fail("construction plane base must be xy, xz or yz");
        *offset+=*planeOffset;
    }
    if(planeBase==SketchPlane::XY)return PlaneFrame{{0,0,*offset},{1,0,0},{0,1,0},{0,0,1}};
    if(planeBase==SketchPlane::XZ)return PlaneFrame{{0,*offset,0},{1,0,0},{0,0,1},{0,-1,0}};
    if(planeBase==SketchPlane::YZ)return PlaneFrame{{*offset,0,0},{0,1,0},{0,0,1},{1,0,0}};
    const auto target=d.feature(s.faceFeature);if(!target)return fail("sketch face is missing");
    QSet<Id> visited;QVector<Feature> dependencies;const Feature *current=target;
    while(current){if(visited.contains(current->id))return fail("sketch face dependency cycle");visited.insert(current->id);dependencies.prepend(*current);const Sketch *sketch=nullptr;for(const auto &candidate:d.sketches)if(candidate.id==current->sketch)sketch=&candidate;
        if(!sketch||sketch->plane!=SketchPlane::Face)break;current=d.feature(sketch->faceFeature);if(!current)return fail("sketch face dependency is missing");}
    auto base=d;base.features=dependencies;QStringList diagnostics;auto solids=evaluate(base,&diagnostics);
    if(!diagnostics.isEmpty())return fail(diagnostics.join("; "));
    for(const auto &solid:solids)if(solid.feature==target->id){if(s.faceIndex<0||s.faceIndex>=solid.faces.size())return fail("sketch face is missing");const auto &face=solid.faces[s.faceIndex];if(face.surface.type!=SurfaceType::Plane)return fail("sketch face must be planar");auto fr=frame(face.surface.point,face.outward);fr.origin=fr.origin+fr.n*(*offset);return fr;}
    return fail("sketch face is suppressed or missing");
}

// R4: a Freeform patch keeps the grid's own orientation, cross(P_u, P_v),
// when that points with the face's outward normal at the middle of the
// first column (meshers and the Design scene orient its triangles so).
static bool patchOutwardAway(const Face &face)
{
    const double h = 1e-4;
    for (double u : {0.5, 0.25, 0.75}) {
        const Vec3 pu = face.patch(u + h, 0) - face.patch(u - h, 0);
        const Vec3 pv = face.patch(u, h) - face.patch(u, 0);
        const Vec3 n = cross(pu, pv);
        if (norm(n) > 1e-30)
            return dot(n, face.outward) > 0;
    }
    return true;
}
static Loop patchBoundary(const Face &face)
{
    Loop boundary;
    for (int i = 0; i < face.patchCols; ++i)
        boundary.points.append(face.patch(double(i) / face.patchCols, 0));
    for (int j = 0; j < face.patchRows; ++j)
        boundary.points.append(face.patch(1, double(j) / face.patchRows));
    for (int i = face.patchCols; i > 0; --i)
        boundary.points.append(face.patch(double(i) / face.patchCols, 1));
    for (int j = face.patchRows; j > 0; --j)
        boundary.points.append(face.patch(0, double(j) / face.patchRows));
    boundary.curveKind = QVector<int>(boundary.points.size(), 0);
    boundary.sampled = true;
    return boundary;
}
const QVector<ConstructionAxis> &globalRevolveAxes()
{
    static const QVector<ConstructionAxis> axes{
        {"global:x", "Global X", {}, {"1", "0", "0"}},
        {"global:y", "Global Y", {}, {"0", "1", "0"}},
        {"global:z", "Global Z", {}, {"0", "0", "1"}}
    };
    return axes;
}

const ConstructionAxis *revolveAxis(const FluidDesign &d, const Id &id)
{
    for (const auto &axis : globalRevolveAxes())
        if (axis.id == id)
            return &axis;
    for (const auto &axis : d.axes)
        if (axis.id == id)
            return &axis;
    return nullptr;
}

// R5: a referenced axis as a line in sketch coordinates (origin, direction),
// in sketch units. The axis must lie in the sketch plane to 1e-9.
static std::optional<QPair<QPointF,QPointF>> axisInSketch(const FluidDesign &d,const Evaluator &e,const Id &id,const PlaneFrame &basis,double unitLength,QString *why)
{
    const auto *axis=revolveAxis(d,id);
    if(!axis){*why="revolve construction axis is missing";return {};}
    QString problem;
    const auto px=e.length(axis->point.x,&problem);
    const auto py=e.length(axis->point.y,&problem);
    const auto pz=e.length(axis->point.z,&problem);
    const auto dx=e.value(axis->direction.x,&problem);
    const auto dy=e.value(axis->direction.y,&problem);
    const auto dz=e.value(axis->direction.z,&problem);
    if(!px||!py||!pz||!dx||!dy||!dz){*why="revolve construction axis: "+problem;return {};}
    const Vec3 point{*px,*py,*pz};
    const Vec3 direction{*dx,*dy,*dz};
    if(norm(direction)<1e-12){*why="revolve construction axis has zero length";return {};}
    const Vec3 along=unit(direction);
    const Vec3 offset=point-basis.origin;
    const double off=dot(offset,basis.n)/unitLength;
    const double scale=qMax(1.0,norm(offset)/unitLength);
    if(std::fabs(off)>1e-9*scale||std::fabs(dot(along,basis.n))>1e-9){*why=axis->name+" axis must lie in the sketch plane";return {};}
    const QPointF origin2(dot(offset,basis.eu)/unitLength,dot(offset,basis.ev)/unitLength);
    const QPointF direction2(dot(along,basis.eu),dot(along,basis.ev));
    return QPair<QPointF,QPointF>(origin2,direction2);
}
std::optional<double> extrudeExtentLength(const FluidDesign &d, const Feature &f,
    const Evaluator &e, double areaSI, QString *error)
{
    if (error)
        error->clear();
    auto fail = [&](const QString &why) -> std::optional<double> {
        if (error)
            *error = why;
        return {};
    };
    const QString mode = f.dims.value("extent", "distance");
    // Distance also serves legacy open wall profiles, which have no enclosed area.
    if (mode == "distance") {
        if (!f.profileOpen && (!(areaSI > 0) || !std::isfinite(areaSI)))
            return fail("extrude distance extent needs positive finite net area");
        const auto distance = e.length(f.distance, nullptr);
        if (!distance || !std::isfinite(*distance) || !(*distance > 0))
            return fail("extrude distance must be positive and finite");
        return distance;
    }
    // D-259 Task 17: Two sides is the distance each way (sketchSolid centres it).
    if (mode == "two") {
        const auto distance = e.length(f.distance, nullptr);
        if (!distance || !std::isfinite(*distance) || !(*distance > 0))
            return fail("extrude distance each side must be positive and finite");
        return 2 * *distance;
    }
    if (mode == "face" || mode == "next")
        return fail("extrude up to a face is resolved against the design");
    if (mode != "volume" && mode != "fill")
        return fail("unknown extrude extent mode: " + mode);
    if (f.profileOpen || !(areaSI > 0) || !std::isfinite(areaSI))
        return fail("extrude " + mode + " extent needs a closed profile with positive finite net area");
    const auto value = e.value(f.dims.value("extent_value"), nullptr);
    if (!value || !std::isfinite(*value))
        return fail("invalid extrude " + mode + " extent expression");
    const double scale = toSI(Quantity::Length, effectiveUnits(d.units).length, 1);
    double volume = 0;
    if (mode == "volume") {
        volume = *value * scale * scale * scale;
    } else {
        if (!(*value > 0 && *value < 1))
            return fail("extrude liquid fill fraction must be strictly between 0 and 1");
        const Feature *tank = nullptr;
        for (const auto &feature : d.features) {
            if (feature.suppressed || feature.role != Role::Wall || feature.kind != FeatureKind::DomedTank)
                continue;
            if (tank)
                return fail("extrude fill extent needs exactly one active DomedTank wall");
            tank = &feature;
        }
        if (!tank)
            return fail("extrude fill extent needs exactly one active DomedTank wall");
        auto real = [&](const QString &text) { return e.value(text, nullptr).value_or(NAN); };
        const Vec3 origin{real(tank->origin.x) * scale, real(tank->origin.y) * scale, real(tank->origin.z) * scale};
        const Vec3 rotation{real(tank->rotationAxis.x), real(tank->rotationAxis.y), real(tank->rotationAxis.z)};
        const double magnitude = std::hypot(rotation.x, rotation.y, rotation.z);
        const double degrees = real(tank->rotationDegrees);
        if (!(magnitude > 0) || !std::isfinite(magnitude) || !std::isfinite(degrees))
            return fail(tank->name + ": invalid DomedTank placement for fill extent");
        const Vec3 k{rotation.x / magnitude, rotation.y / magnitude, rotation.z / magnitude};
        const Vec3 z{0, 0, 1};
        const double angle = degrees * (std::acos(-1.0) / 180);
        const Vec3 axis = z * std::cos(angle) + cross(k, z) * std::sin(angle)
            + k * (dot(k, z) * (1 - std::cos(angle)));
        const auto moments = domedTankMoments(real(tank->dims.value("radius")) * scale,
            real(tank->dims.value("length")) * scale, real(tank->dims.value("low_aspect")),
            real(tank->dims.value("high_aspect")), origin, axis);
        if (!moments)
            return fail(tank->name + ": invalid DomedTank dimensions or placement for fill extent");
        volume = (1 - *value) * moments->volume;
    }
    const double length = volume / areaSI;
    if (!(volume > 0) || !std::isfinite(volume) || !(length > 0) || !std::isfinite(length))
        return fail("extrude " + mode + " extent must give positive finite volume and length");
    return length;
}
namespace {
// D-259 Task 17: Up to face and Up to next end the extrusion on a planar face
// of an earlier feature, parallel to the sketch plane and in front of it.
// Up to next takes the nearest such face over the profile's centre.
template<class Embed>
std::optional<double> upToDistance(const FluidDesign &d, const Feature &f, const Vec3 &origin, const Vec3 &normal,
                                   const QVector<QVector<ProfileSegment>> &loops, const Embed &embed, QString *why)
{
    const auto fail = [&](const QString &text) -> std::optional<double> { if (why) *why = text; return std::nullopt; };
    FluidDesign before = d;
    before.features.clear();
    for (const auto &g : d.features) {
        if (g.id == f.id)
            break;
        before.features << g;
    }
    QStringList ignored;
    const auto solids = evaluate(before, &ignored);
    Vec3 centre;
    int n = 0;
    for (const auto &s : loops.value(0)) {
        centre = centre + embed(s.a);
        ++n;
    }
    if (!n)
        return fail("extrude up to a face needs a profile");
    centre = centre * (1.0 / n);
    const bool next = f.dims.value("extent") == "next";
    const QString target = f.extentTo.section(':', 0, 0);
    const int index = f.extentTo.section(':', 1).toInt();
    std::optional<double> best;
    for (const auto &s : solids)
        for (const auto &face : s.faces) {
            if (!next && !(face.feature == target && face.index == index))
                continue;
            const bool parallel = face.surface.type == SurfaceType::Plane && std::fabs(std::fabs(dot(unit(face.surface.axis), normal)) - 1) < 1e-9;
            if (!next && !parallel)
                return fail("Up to face needs a planar face parallel to the sketch plane");
            if (!parallel)
                continue;
            const double distance = dot(face.surface.point - origin, normal);
            if (!next) {
                if (!(distance > 0))
                    return fail("Up to face: the face lies behind the sketch plane");
                return distance;
            }
            if (distance > 1e-12 && (!best || distance < *best) && insideFace(centre + normal * distance, face, 1e-9))
                best = distance;
        }
    if (!next)
        return fail("Up to face: the face no longer exists");
    if (!best)
        return fail("Up to next: no planar face in front of the profile");
    return best;
}
}
namespace {
// FIX-012: the liquid a Revolve wall holds below a fill height. The wall's
// open chain runs from its lower end, which must be on the axis, up to the
// first point at the fill height; the free surface goes across to the axis
// and the axis back down. Each kept piece is the wall's own line, arc or
// spline piece (the crossing piece cut at the height), so every wetted face
// of the revolved liquid lies exactly on a wall face. Heights are measured
// along the axis, upward (`up` is +1 or -1), from the chain's lowest point;
// `height` is SI, or a fraction of the chain's height range.
std::optional<Segments> fillLoop(Segments chain,QPointF origin,QPointF axis,double unitLength,double up,double height,bool fraction,QString *why)
{
    auto fail=[&](const QString &text)->std::optional<Segments>{if(why)*why=text;return std::nullopt;};
    const QPointF radial{axis.y(),-axis.x()};
    auto heightOf=[&](QPointF p){return up*dot2(p-origin,axis)*unitLength;};
    auto rhoOf=[&](QPointF p){return std::fabs(dot2(p-origin,radial))*unitLength;};
    if(chain.isEmpty())return fail("the wall has no profile");
    for(const auto &s:chain)if(s.kind==EntityKind::Ellipse||s.kind==EntityKind::Circle)return fail("a fill follows lines, arcs and splines only");
    if(heightOf(chain.last().b)<heightOf(chain.first().a))chain=reversed(chain);
    double low=INFINITY,high=-INFINITY,size=0;
    for(const auto &s:chain)for(int i=0;i<=64;++i){const auto p=profilePoint(s,i/64.0);low=std::min(low,heightOf(p));high=std::max(high,heightOf(p));size=std::max(size,rhoOf(p));}
    size=std::max(size,high-low);
    const double eps=1e-9*size;
    if(rhoOf(chain.first().a)>eps)return fail("the wall's profile does not reach the axis at its bottom, so it holds no liquid");
    if(heightOf(chain.first().a)>low+eps)return fail("the wall's profile dips below its end on the axis");
    const double target=low+(fraction?height*(high-low):height);
    if(!std::isfinite(target)||!(target>low+eps&&target<high-eps))return fail("Fill must be strictly between the bottom and the top of the wall");
    Segments loop;
    for(const auto &s:chain){
        if(heightOf(s.b)<target-eps&&(s.kind==EntityKind::Line||[&]{for(int i=1;i<64;++i)if(heightOf(profilePoint(s,i/64.0))>=target)return false;return true;}())){loop<<s;continue;}
        // The first parameter where the piece reaches the target height.
        const int n=s.kind==EntityKind::Line?1:256;
        double a=0,b=1;
        for(int i=1;i<=n;++i)if(heightOf(profilePoint(s,double(i)/n))>=target){a=double(i-1)/n;b=double(i)/n;break;}
        for(int k=0;k<80&&b-a>1e-15;++k){const double m=(a+b)/2;(heightOf(profilePoint(s,m))>=target?b:a)=m;}
        const double t=(a+b)/2;
        const QPointF p=profilePoint(s,t);
        if(length(p-s.a)*unitLength<=1e-6*size||length(p-s.b)*unitLength<=1e-6*size)
            return fail("the fill height is at a corner of the wall's profile; move it slightly");
        ProfileSegment cut=s;
        cut.b=p;
        if(s.kind==EntityKind::Spline){
            // Keep the pieces before the crossing and the first half of the
            // crossing piece (de Casteljau), on the spline's uniform piece map.
            const int count=s.ctrl.size()/4;
            const double scaled=t*count;
            const int piece=std::min(count-1,int(std::floor(scaled)));
            const double u=scaled-piece;
            cut.ctrl=s.ctrl.mid(0,4*piece);
            const QPointF p0=s.ctrl[4*piece],p1=s.ctrl[4*piece+1],p2=s.ctrl[4*piece+2],p3=s.ctrl[4*piece+3];
            const QPointF q0=p0+(p1-p0)*u,q1=p1+(p2-p1)*u,q2=p2+(p3-p2)*u,r0=q0+(q1-q0)*u,r1=q1+(q2-q1)*u;
            cut.ctrl<<p0<<q0<<r0<<r0+(r1-r0)*u;
            cut.b=cut.ctrl.last();
        }
        loop<<cut;
        const QPointF top=cut.b,centre=origin+axis*dot2(top-origin,axis);
        ProfileSegment across;across.kind=EntityKind::Line;across.a=top;across.b=centre;
        ProfileSegment down;down.kind=EntityKind::Line;down.a=centre;down.b=chain.first().a;
        loop<<across<<down;
        return area(loop)>0?loop:reversed(loop);
    }
    return fail("the wall's profile never reaches the fill height");
}
}
std::optional<Solid> sketchSolid(const FluidDesign &d,const Feature &f,const Evaluator &e,QStringList *errors){
    auto fail=[&](QString why)->std::optional<Solid>{if(errors)errors->append(f.name+": "+why);return {};};
    const Sketch *original=nullptr;for(const auto &s:d.sketches)if(s.id==f.sketch)original=&s;if(!original)return fail("missing sketch");Sketch sketch=*original;
    // FIX-012: a fill of a Revolve wall reads the wall's open chain.
    const Feature *fillHost=nullptr;
    if(f.kind==FeatureKind::Revolve&&f.dims.contains("fill_of")){
        fillHost=d.feature(f.dims.value("fill_of"));
        if(!fillHost||fillHost->kind!=FeatureKind::Revolve||!fillHost->profileOpen||fillHost->sketch!=f.sketch)
            return fail("the Revolve wall this fill follows is missing or changed");
    }
    const bool open=f.profileOpen;
    const bool tube=f.kind==FeatureKind::Extrude&&f.role==Role::Wall&&f.dims.value("tube")=="inside";
    if(f.kind==FeatureKind::Extrude&&f.role==Role::Wall&&f.dims.value("tube")=="outside")return fail("Tube walls with the liquid outside are not supported yet");
    if(tube&&open)return fail("a Tube wall needs one closed profile");
    if(tube&&(f.wallSurface=="exact"||f.wallSurface=="boundary"))return fail("Tube walls use the profile level set");
    if(open&&!openProfileRole(f.role))return fail("an open profile makes a surface; use Wall, Film or Constraint");
    auto status=solve(sketch,e);
    if(status.status==SketchStatus::Conflicting)
        return fail("conflicting sketch constraints");
    QStringList why;
    QVector<Profile> ps;
    QVector<Segments> chains;
    QStringList chainNotes;
    const bool chained=open||fillHost;
    if(chained){
        // A branching point drops only its own chain; the others stay selectable.
        chains=openChains(sketch,&chainNotes);
    }else{
        ps=profiles(sketch,&why);
    }
    if(tube&&(ps.size()!=1||!ps[0].holes.isEmpty()))return fail("a Tube wall needs one closed profile");
    if(!why.isEmpty())
        return fail(why.join("; "));
    const int available=chained?int(chains.size()):int(ps.size());
    auto index=e.value((fillHost?*fillHost:f).dims.value("profile_index","0"),nullptr);
    if(!index||*index<0||std::floor(*index)!=*index||*index>=available){
        if(!chained)
            return fail("select a closed profile");
        return fail(("select an open chain; "+chainNotes.join("; ")).remove(QRegularExpression("; $")));
    }
    QVector<Segments> loops;
    if(chained){
        loops={chains[int(*index)]};
    }else{
        const auto &profile=ps[int(*index)];
        loops={profile.outer};
        for(auto hole:profile.holes)
            loops.append(hole);
    }
    const double unitLength=toSI(Quantity::Length,effectiveUnits(d.units).length,1);QString frameError;auto basis=sketchPlaneFrame(d,sketch,&frameError);if(!basis)return fail(frameError);
    Vec3 o=basis->origin,eu=basis->eu,ev=basis->ev,normal=basis->n;
    auto embed=[=](QPointF p){return o+eu*(p.x()*unitLength)+ev*(p.y()*unitLength);};
    Solid solid;solid.feature=f.id;solid.role=f.role;
    auto addPlane=[&](Vec3 n,QVector<Loop> boundary){Face face;face.feature=f.id;face.surface={SurfaceType::Plane,boundary[0].points[0],n};face.outward=n;face.loops=boundary;solid.faces.append(face);};
    auto h=e.length(f.meshLength.isEmpty()?d.mesh.targetLength:f.meshLength,nullptr);if(!h||*h<=0)return fail("invalid mesh length");
    auto sampledLoop=[&](const Segments &segments,std::function<Vec3(QPointF)> position,bool force=false){Loop loop;bool curved=force;for(auto p:segments)curved|=p.kind!=EntityKind::Line;
        for(auto p:segments){int count=curved?qMax(1,boundedSamples(std::sqrt(2.0)*segmentLength(p)*unitLength/(*h))):1;
            for(int i=0;i<count;++i){loop.points.append(position(profilePoint(p,double(i)/count)));loop.curveKind.append(0);}}loop.sampled=curved;return loop;};
    if(f.role==Role::PinnedEdge){QVector<Loop> boundary;for(auto l:loops)boundary.append(sampledLoop(l,embed));addPlane(normal,boundary);return solid;}
    if(tube){
        QStringList profileErrors;auto profile=prismProfile(ps[0],*basis,unitLength,&profileErrors);if(!profile)return fail(profileErrors.join("; "));profile->host=f.id;
        // CC-5 (Task 36): user patch names, one per patch in profile order; absent keeps the auto names.
        if(f.dims.contains("patch_names")){QStringList names;for(const auto &n:f.dims["patch_names"].split(','))names<<n.trimmed();if(names.size()!=profile->patchNames.size()||names.contains(QString())||QSet<QString>(names.begin(),names.end()).size()!=names.size())return fail(QString("Tube wall patch names need %1 distinct names").arg(profile->patchNames.size()));profile->patchNames=names;}
        profile->infinite=f.dims.value("extent")=="infinite";double distance=0;
        if(profile->infinite){
            if(f.dims.contains("display_length")){const auto length=e.length(f.dims["display_length"],nullptr);if(!length||!std::isfinite(*length)||!(*length>0))return fail("Tube wall display length must be positive and finite");distance=*length;}
            else {
                double lo[2]={INFINITY,INFINITY},hi[2]={-INFINITY,-INFINITY};auto include=[&](QPointF q){const double v[]={q.x(),q.y()};for(int i=0;i<2;++i){lo[i]=std::min(lo[i],v[i]);hi[i]=std::max(hi[i],v[i]);}};
                for(const auto &s:profile->segments){include(s.a);include(s.b);
                    if(s.kind==EntityKind::Ellipse){const double A=s.radius,B=s.minor;const double dx=std::hypot(A*s.axis.x(),B*s.axis.y()),dy=std::hypot(A*s.axis.y(),B*s.axis.x());include(s.centre+QPointF(dx,dy));include(s.centre-QPointF(dx,dy));}
                    else if(s.kind==EntityKind::Arc||s.kind==EntityKind::Circle)for(int k=0;k<4;++k){const double angle=k*M_PI/2,start=std::atan2((s.a-s.centre).y(),(s.a-s.centre).x());double step=(s.ccw?1:-1)*(angle-start);while(step<0)step+=2*M_PI;if(s.kind==EntityKind::Circle||step<=std::fabs(profileSweep(s))+1e-12)include(s.centre+QPointF(std::cos(angle),std::sin(angle))*s.radius);}
                }
                distance=4*std::max(hi[0]-lo[0],hi[1]-lo[1]);
            }
        }else {QString extentError;const auto length=extrudeExtentLength(d,f,e,prismArea(*profile),&extentError);if(!length)return fail(extentError);distance=*length;}
        profile->w0=f.symmetric||f.dims.value("extent")=="two"?-distance/2:0;profile->w1=profile->w0+distance;
        const auto prism=std::make_shared<const PrismProfile>(*profile);Face face;face.feature=f.id;face.surface.type=SurfaceType::Prism;face.surface.prism=prism;face.surface.point=prism->c;face.surface.axis=prism->a;face.outwardAway=false;
        face.patch=[prism](double u,double v){return prismPoint(*prism,u,prism->w0+v*(prism->w1-prism->w0));};face.outward=prismNormal(*prism,face.patch(0.5,0.5))*(-1);
        face.patchWidth=prismPerimeter(*prism);face.patchHeight=distance;face.patchCols=qMax(1,boundedSamples(std::sqrt(2.0)*face.patchWidth/(*h)));face.patchRows=qMax(1,boundedSamples(std::sqrt(2.0)*distance/(*h)));
        if(!prism->infinite)for(int end=0;end<2;++end){Loop loop;loop.sampled=true;const int count=qMax(3,face.patchCols);for(int i=0;i<count;++i){loop.points<<face.patch(double(i)/count,end);loop.curveKind<<0;}if(!end)std::reverse(loop.points.begin(),loop.points.end());face.loops<<loop;}
        solid.faces<<face;solid.volume=0;return solid;
    }
    if(f.kind==FeatureKind::Extrude){double a=0;if(!open)for(auto l:loops)a+=area(l);QString extentError;auto distance=f.dims.value("extent")=="face"||f.dims.value("extent")=="next"?upToDistance(d,f,o,normal,loops,embed,&extentError):extrudeExtentLength(d,f,e,a*unitLength*unitLength,&extentError);if(!distance)return fail(extentError);double bottom=f.symmetric||f.dims.value("extent")=="two"?-*distance/2:0,top=bottom+*distance;
        for(int cap=0;cap<(open?0:2);++cap){QVector<Loop> boundary;for(auto l:loops){auto loop=sampledLoop(l,[&](QPointF p){return embed(p)+normal*(cap?top:bottom);});if(!cap)std::reverse(loop.points.begin(),loop.points.end());boundary.append(loop);}addPlane(normal*(cap?1:-1),boundary);}
        for(auto l:loops)for(auto p:l){if(p.kind==EntityKind::Line){auto a=embed(p.a),b=embed(p.b);addPlane(unit(cross(b-a,normal)),{{{a+normal*bottom,b+normal*bottom,b+normal*top,a+normal*top},QVector<int>(4,0)}});}
            else if (p.kind == EntityKind::Spline || p.kind == EntityKind::Ellipse) {
                Face face;
                face.feature = f.id;
                face.surface.type = SurfaceType::Freeform;
                face.patchWidth = segmentLength(p) * unitLength;
                face.patchHeight = *distance;
                face.patchCols = qMax(1, boundedSamples(std::sqrt(2.0) * face.patchWidth / (*h)));
                face.patchRows = qMax(1, boundedSamples(std::sqrt(2.0) * (*distance) / (*h)));
                face.patch = [=](double u, double v) {
                    return embed(profilePoint(p, u)) + normal * (bottom + (top - bottom) * v);
                };
                const QPointF d = profileDerivative(p, 0.5);
                face.outward = unit(cross(eu * d.x() + ev * d.y(), normal));
                face.surface.point = face.patch(0.5, 0.5);
                face.outwardAway = patchOutwardAway(face);
                face.loops = {patchBoundary(face)};
                solid.faces.append(face);
            }
            else {Face face;face.feature=f.id;face.surface={SurfaceType::Cylinder,embed(p.centre),normal,p.radius*unitLength};face.outward=unit(embed(profilePoint(p,0.5))-embed(p.centre))*(p.ccw?1:-1);face.outwardAway=p.ccw;
                const int cols=qMax(1,boundedSamples(std::sqrt(2.0)*p.radius*std::fabs(profileSweep(p))*unitLength/(*h))),rows=qMax(1,boundedSamples(std::sqrt(2.0)*(*distance)/(*h)));
                face.patch=[=](double u,double v){return embed(profilePoint(p,u))+normal*(bottom+(top-bottom)*v);};face.patchCols=cols;face.patchRows=rows;face.patchWidth=p.radius*std::fabs(profileSweep(p))*unitLength;face.patchHeight=*distance;
                Loop boundary;for(int i=0;i<cols;++i)boundary.points.append(face.patch(double(i)/cols,0));for(int j=0;j<rows;++j)boundary.points.append(face.patch(1,double(j)/rows));for(int i=cols;i>0;--i)boundary.points.append(face.patch(double(i)/cols,1));for(int j=rows;j>0;--j)boundary.points.append(face.patch(0,double(j)/rows));boundary.curveKind=QVector<int>(boundary.points.size(),0);boundary.sampled=true;face.loops={boundary};solid.faces.append(face);}}
        solid.volume=a*unitLength*unitLength*(*distance);return solid;
    }
    for(const auto &loop:loops)for(const auto &p:loop)if(p.kind==EntityKind::Ellipse)return fail("revolving ellipses is not supported yet");
    QPointF axisOrigin,axisDirection;
    if(f.axisEntity<0&&!f.axisRef.isEmpty()){
        QString axisWhy;
        auto line=axisInSketch(d,e,f.axisRef,*basis,unitLength,&axisWhy);
        if(!line)
            return fail(axisWhy);
        axisOrigin=line->first;
        axisDirection=line->second;
    }else{
        const SketchEntity *axis=nullptr;
        for(const auto &a:sketch.entities){
            if(a.id==f.axisEntity&&a.kind==EntityKind::Line)
                axis=&a;
        }
        if(!axis)
            return fail("revolve needs an axis line");
        QMap<int,QPointF> points;
        for(auto p:sketch.points)
            points[p.id]={p.x,p.y};
        axisOrigin=points.value(axis->a);
        axisDirection=points.value(axis->b)-axisOrigin;
    }
    double axisLength=length(axisDirection);if(axisLength<1e-12)return fail("revolve axis has zero length");axisDirection/=axisLength;QPointF radial{axisDirection.y(),-axisDirection.x()};
    auto rz=[=](QPointF p){auto y=p-axisOrigin;return QPointF(dot2(y,radial)*unitLength,dot2(y,axisDirection)*unitLength);};
    if(fillHost){
        // Up is against gravity, or +z without gravity; a level free surface
        // across the axis needs the axis along gravity.
        Vec3 up{0,0,1};
        if(d.gravity.enabled){
            const auto gx=e.value(d.gravity.direction.x,nullptr),gy=e.value(d.gravity.direction.y,nullptr),gz=e.value(d.gravity.direction.z,nullptr);
            if(gx&&gy&&gz&&norm(Vec3{*gx,*gy,*gz})>0)up=Vec3{*gx,*gy,*gz}*(-1/norm(Vec3{*gx,*gy,*gz}));
        }
        const double along=dot(eu*axisDirection.x()+ev*axisDirection.y(),up);
        if(d.gravity.enabled&&std::fabs(along)<1-1e-9)
            return fail("a fill needs the wall's axis along gravity");
        const bool fraction=f.dims.value("fill_fraction")=="true";
        QString heightWhy;
        const auto height=fraction?e.value(f.dims.value("fill_height"),&heightWhy):e.length(f.dims.value("fill_height"),&heightWhy);
        if(!height)return fail(heightWhy);
        QString fillWhy;
        const auto loop=fillLoop(loops[0],axisOrigin,axisDirection,unitLength,along<0?-1:1,*height,fraction,&fillWhy);
        if(!loop)return fail(fillWhy);
        loops={*loop};
    }
    // Require the whole profile on one side. Axis endpoints themselves are valid.
    double minimum=INFINITY,maximum=-INFINITY;for(auto l:loops)for(auto p:l)for(int i=0;i<=128;++i){double r=rz(profilePoint(p,double(i)/128)).x();minimum=qMin(minimum,r);maximum=qMax(maximum,r);}if(minimum<-1e-12&&maximum>1e-12)return fail("revolve profile crosses axis");if(maximum<=1e-12){radial=-radial;}
    auto radialAx=eu*radial.x()+ev*radial.y(),axisAx=eu*axisDirection.x()+ev*axisDirection.y(),axisPoint=embed(axisOrigin);auto azimuth=cross(axisAx,radialAx);
    auto local=[=](QPointF p){auto y=p-axisOrigin;return QPointF(dot2(y,radial)*unitLength,dot2(y,axisDirection)*unitLength);};
    auto degrees=e.value(f.revolveDegrees,nullptr);if(!degrees||*degrees<=0||*degrees>360)return fail("revolve angle must be in (0,360]");double sweep=*degrees*M_PI/180;bool full=*degrees==360;
    auto revolved=[=](QPointF p,double phi){auto q=local(p);return axisPoint+axisAx*q.y()+(radialAx*std::cos(phi)+azimuth*std::sin(phi))*q.x();};
    const int angularCount=qMax(full?8:1,boundedSamples(std::sqrt(2.0)*qMax(std::fabs(minimum),std::fabs(maximum))*sweep/(*h)));
    bool simpleRing=full;for(auto l:loops)for(auto p:l){auto a=local(p.a),b=local(p.b);simpleRing&=p.kind==EntityKind::Line&&(std::fabs(a.x()-b.x())<1e-14||std::fabs(a.y()-b.y())<1e-14);}
    for(auto l:loops)for(auto p:l){auto a=local(p.a),b=local(p.b);if(p.kind==EntityKind::Line&&std::fabs(a.x())<1e-14&&std::fabs(b.x())<1e-14)continue;Face face;face.feature=f.id;
        auto delta=local(profilePoint(p,0.50001))-local(profilePoint(p,0.49999));double handed=cross2(radial,axisDirection);bool away=delta.y()*handed>0;
        face.outward=unit(radialAx*delta.y()-axisAx*delta.x())*handed;face.outwardAway=away;
        if(p.kind==EntityKind::Line){if(std::fabs(b.y()-a.y())<1e-14)face.surface={SurfaceType::Plane,axisPoint+axisAx*a.y(),axisAx*((b.x()>a.x()?-1:1)*handed)};
            else if(std::fabs(b.x()-a.x())<1e-14)face.surface={SurfaceType::Cylinder,axisPoint,axisAx,a.x()};
            else {double k=(b.x()-a.x())/(b.y()-a.y());face.surface={SurfaceType::Cone,axisPoint,axisAx,0,k,a.y()-a.x()/k};}}
        else if (p.kind == EntityKind::Spline) {
            face.surface.type = SurfaceType::Revolved;
            face.surface.point = axisPoint;
            face.surface.axis = axisAx;
        }
        else {auto c=local(p.centre);if(std::fabs(c.x())<1e-12)face.surface={SurfaceType::Sphere,axisPoint+axisAx*c.y(),axisAx,p.radius*unitLength};else face.surface={SurfaceType::Torus,axisPoint+axisAx*c.y(),axisAx,std::fabs(c.x()),0,0,p.radius*unitLength};}
        if(face.surface.type==SurfaceType::Sphere)face.outwardAway=dot(face.outward,revolved(profilePoint(p,0.5),0)-face.surface.point)>0;
        if(face.surface.type==SurfaceType::Torus){auto mid=revolved(profilePoint(p,0.5),0),y=mid-face.surface.point;auto c=face.surface.point+unit(y-axisAx*dot(y,axisAx))*face.surface.radius;face.outwardAway=dot(face.outward,mid-c)>0;}
        double maxR=0;for(int i=0;i<=64;++i)maxR=qMax(maxR,std::fabs(local(profilePoint(p,double(i)/64)).x()));
        face.patchWidth=segmentLength(p)*unitLength;face.patchHeight=maxR*sweep;
        face.patchCols=qMax(1,boundedSamples(std::sqrt(2.0)*face.patchWidth/(*h)));face.patchRows=angularCount;
        face.patch=[=](double u,double v){return revolved(profilePoint(p,u),v*sweep);};
        if (face.surface.type == SurfaceType::Revolved)
            face.patchForward = patchOutwardAway(face);
        if (face.surface.type != SurfaceType::Plane) {
            ProfileSegment section = p;
            auto sr = [&](QPointF q) {
                const auto r = local(q);
                return QPointF(r.y() - dot(face.surface.point - axisPoint, axisAx), r.x());
            };
            section.a = sr(p.a);
            section.b = sr(p.b);
            section.centre = sr(p.centre);
            section.radius *= unitLength;
            section.ccw = handed > 0 ? !p.ccw : p.ccw;
            for (auto &control : section.ctrl)
                control = sr(control);
            auto profile = RevolvedProfile::make({section}, errors);
            if (!profile)
                return std::nullopt;
            face.surface.profile = std::make_shared<const RevolvedProfile>(*profile);
        }
        // Full planar and cylindrical rings use the established exact mesher.
        if(simpleRing&&p.kind==EntityKind::Line){auto ring=[&](QPointF q,bool reverse){Loop loop;if(std::fabs(local(q).x())<1e-14)return loop;for(int i=0;i<64;++i){loop.points.append(revolved(q,(reverse?-1:1)*2*M_PI*i/64));loop.curveKind.append(1);}return loop;};
            if(face.surface.type==SurfaceType::Plane){auto outer=a.x()>b.x()?p.a:p.b,inner=a.x()>b.x()?p.b:p.a;face.loops={ring(outer,dot(face.outward,axisAx)<0)};auto hole=ring(inner,dot(face.outward,axisAx)>0);if(!hole.points.isEmpty())face.loops.append(hole);face.patch={};}
            else if(face.surface.type==SurfaceType::Cylinder){face.loops={ring(p.a,false),ring(p.b,false)};face.patch={};}}
        if(face.loops.isEmpty()){Loop boundary;for(int i=0;i<face.patchCols;++i)boundary.points.append(face.patch(double(i)/face.patchCols,0));for(int j=0;j<face.patchRows;++j)boundary.points.append(face.patch(1,double(j)/face.patchRows));for(int i=face.patchCols;i>0;--i)boundary.points.append(face.patch(double(i)/face.patchCols,1));for(int j=face.patchRows;j>0;--j)boundary.points.append(face.patch(0,double(j)/face.patchRows));boundary.curveKind=QVector<int>(boundary.points.size(),0);boundary.sampled=true;face.loops={boundary};}
        solid.faces.append(face);
    }
    if(!full&&!open)for(int cap=0;cap<2;++cap){QVector<Loop> boundary;for(auto l:loops)boundary.append(sampledLoop(l,[&](QPointF p){return revolved(p,cap?sweep:0);},true));Vec3 n=(radialAx*(-std::sin(cap?sweep:0))+azimuth*std::cos(cap?sweep:0))*(cap?1:-1);addPlane(n,boundary);}
    // Green: V = sweep/2 integral rho^2 ds. Gauss-Legendre on each arc.
    static const double gx[]={0.09501250983763744,0.2816035507792589,0.4580167776572274,0.6178762444026438,0.755404408355003,0.8656312023878318,0.9445750230732326,0.9894009349916499};
    static const double gw[]={0.1894506104550685,0.1826034150449236,0.1691565193950025,0.1495959888165767,0.1246289712555339,0.0951585116824928,0.0622535239386479,0.0271524594117541};double integral=0;
    for (const auto &loop : loops) {
        for (const auto &segment : loop) {
            const int count = segment.kind == EntityKind::Spline ? int(segment.ctrl.size() / 4) : 1;
            for (int piece = 0; piece < count; ++piece) {
                for (int i = 0; i < 8; ++i) {
                    for (double sign : {-1., 1.}) {
                        const double t = (piece + (1 + sign * gx[i]) / 2) / count;
                        const auto q = local(profilePoint(segment, t));
                        const QPointF derivative = profileDerivative(segment, t);
                        integral += gw[i] / (2 * count) * q.x() * q.x() * dot2(derivative, axisDirection) * unitLength;
                    }
                }
            }
        }
    }
    solid.volume=open?0:std::fabs(sweep/2*integral);return solid;
}
}
