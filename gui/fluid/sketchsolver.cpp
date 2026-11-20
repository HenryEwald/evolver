#include "sketchsolver.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace Fluid {
namespace {
using Vector=QVector<double>;
using Matrix=QVector<Vector>;
// Forward analytic differentiation applies the chain rule to each residual.
// No finite differences, external solver, or engine expression evaluation.
struct D {double v=0;Vector g;};
D operator+(D a,const D &b){a.v+=b.v;for(int i=0;i<a.g.size();++i)a.g[i]+=b.g[i];return a;}
D operator-(D a,const D &b){a.v-=b.v;for(int i=0;i<a.g.size();++i)a.g[i]-=b.g[i];return a;}
D operator*(const D &a,const D &b){D c{a.v*b.v,a.g};for(int i=0;i<c.g.size();++i)c.g[i]=a.g[i]*b.v+a.v*b.g[i];return c;}
D operator/(const D &a,const D &b){if(std::fabs(b.v)<1e-30)throw std::runtime_error("degenerate entity");D c{a.v/b.v,a.g};for(int i=0;i<c.g.size();++i)c.g[i]=(a.g[i]-c.v*b.g[i])/b.v;return c;}
D root(const D &a){if(a.v<=1e-30)throw std::runtime_error("degenerate entity");D c{std::sqrt(a.v),a.g};for(auto &v:c.g)v/=2*c.v;return c;}
D angle(const D &y,const D &x){const double n=x.v*x.v+y.v*y.v;if(n<1e-30)throw std::runtime_error("degenerate angle");D c{std::atan2(y.v,x.v),x.g};for(int i=0;i<c.g.size();++i)c.g[i]=(x.v*y.g[i]-y.v*x.g[i])/n;return c;}
struct P {D x,y;};
P operator+(P a,P b){return {a.x+b.x,a.y+b.y};}
P operator-(P a,P b){return {a.x-b.x,a.y-b.y};}
D dot(P a,P b){return a.x*b.x+a.y*b.y;}
D cross(P a,P b){return a.x*b.y-a.y*b.x;}
D length(P a){return root(dot(a,a));}
struct Rows {Vector r;Matrix j;QVector<int> owners;};
double norm2(const Vector &v){double n=0;for(double x:v)n+=x*x;return n;}
// Householder QR with column pivoting. Permutation retained for null vectors.
struct QR {Matrix r;QVector<int> order;int rank=0;};
QR qr(Matrix a,int columns) {
    QR q{a,{},0};for(int i=0;i<columns;++i)q.order.append(i);
    const int rows=a.size();double reference=0;
    for(int k=0;k<qMin(rows,columns);++k){int pivot=k;double best=-1;
        for(int c=k;c<columns;++c){double n=0;for(int r=k;r<rows;++r)n+=q.r[r][c]*q.r[r][c];if(n>best){best=n;pivot=c;}}
        for(auto &row:q.r)std::swap(row[k],row[pivot]);std::swap(q.order[k],q.order[pivot]);
        double n=std::sqrt(qMax(0.0,best));if(k==0)reference=n;
        if(n<=reference*1e-10||n<1e-30)break;
        Vector v(rows-k);for(int r=k;r<rows;++r)v[r-k]=q.r[r][k];v[0]+=std::copysign(n,v[0]);const double vv=norm2(v);
        for(int c=k;c<columns;++c){double d=0;for(int r=k;r<rows;++r)d+=v[r-k]*q.r[r][c];d*=2/vv;for(int r=k;r<rows;++r)q.r[r][c]-=d*v[r-k];}
        ++q.rank;
    }return q;
}
bool linear(Matrix a,Vector b,Vector *x) {
    const int n=b.size();
    for(int k=0;k<n;++k){int p=k;for(int i=k+1;i<n;++i)if(std::fabs(a[i][k])>std::fabs(a[p][k]))p=i;
        if(std::fabs(a[p][k])<1e-30)return false;std::swap(a[p],a[k]);std::swap(b[p],b[k]);
        for(int i=k+1;i<n;++i){double t=a[i][k]/a[k][k];for(int j=k;j<n;++j)a[i][j]-=t*a[k][j];b[i]-=t*b[k];}}
    x->fill(0,n);for(int i=n-1;i>=0;--i){double v=b[i];for(int j=i+1;j<n;++j)v-=a[i][j]*(*x)[j];(*x)[i]=v/a[i][i];}return true;
}
}
QString sketchStatusName(SketchStatus s) {
    switch(s){case SketchStatus::UnderConstrained:return "Under-constrained";case SketchStatus::FullyConstrained:return "Fully constrained";case SketchStatus::Conflicting:return "Conflicting";case SketchStatus::Redundant:return "Redundant";}return {};
}
static SolveResult solveWithDamping(Sketch &s, const Evaluator &e, const SolveOptions &options, bool uniformDamping) {
    SolveResult result;Vector x;QMap<int,int> points,radii;QMap<int,SketchEntity> entities;
    for(const auto &p:s.points){if(points.contains(p.id)){result.status=SketchStatus::Conflicting;return result;}points[p.id]=x.size();x<<p.x<<p.y;}
    for(const auto &en:s.entities){entities[en.id]=en;if(en.kind==EntityKind::Arc||en.kind==EntityKind::Circle||en.kind==EntityKind::Ellipse){radii[en.id]=x.size();x<<en.radius;}}
    const int n=x.size();result.freedoms=n;int owner=-1;
    auto rows=[&](const Vector &values){Rows out;QVector<D> vars;for(int i=0;i<n;++i){D a{values[i],Vector(n,0)};a.g[i]=1;vars.append(a);}
        auto constant=[&](double v){return D{v,Vector(n,0)};};
        auto point=[&](int id){if(!points.contains(id))throw std::runtime_error("missing point");const int i=points[id];return P{vars[i],vars[i+1]};};
        auto entity=[&](int id){if(!entities.contains(id))throw std::runtime_error("missing entity");return entities[id];};
        auto direction=[&](int id){auto en=entity(id);if(en.kind!=EntityKind::Line)throw std::runtime_error("line required");return point(en.b)-point(en.a);};
        auto radius=[&](int id){if(!radii.contains(id))throw std::runtime_error("circle required");return vars[radii[id]];};
        auto row=[&](D a){if(!std::isfinite(a.v))throw std::runtime_error("nonfinite residual");out.r.append(a.v);out.j.append(a.g);out.owners.append(owner);};
        auto dimension=[&](QString expr){QString why;auto v=e.value(expr,&why);if(!v)throw std::runtime_error("invalid dimension");return constant(*v);};
        // R4: spline end geometry. A fit point's tangent is its handle,
        // 3 (H - P), or the Catmull-Rom rule with quadratic ends (spline.h).
        auto scaled = [&](P p, double k) {
            return P{p.x * constant(k), p.y * constant(k)};
        };
        auto splineTangent = [&](const SketchEntity &sp, int i, auto &self) -> P {
            const bool closed = sp.a == sp.b;
            const int count = int(sp.fit.size());
            if (i < sp.handles.size() && sp.handles[i] >= 0)
                return scaled(point(sp.handles[i]) - point(sp.fit[i]), 3);
            if (closed) {
                // Wrap the automatic tangent before overriding each fit entry
                // with its own handle, including the separate closing entry.
                const int n = count - 1;
                return scaled(point(sp.fit[(i + 1) % n]) - point(sp.fit[(i + n - 1) % n]), 0.5);
            }
            if (count == 2)
                return point(sp.fit[1]) - point(sp.fit[0]);
            if (i == 0)
                return scaled(point(sp.fit[1]) - point(sp.fit[0]), 2) - self(sp, 1, self);
            if (i == count - 1)
                return scaled(point(sp.fit[i]) - point(sp.fit[i - 1]), 2) - self(sp, i - 1, self);
            return scaled(point(sp.fit[i + 1]) - point(sp.fit[i - 1]), 0.5);
        };
        struct End {
            P at;
            P d1;
            P d2;
        };
        // First and second derivative of the spline piece at its start or
        // end: B''(0) = 6 (P1 - P0) - 4 T0 - 2 T1, B''(1) = 6 (P0 - P1) + 2 T0 + 4 T1.
        auto splineEnd = [&](const SketchEntity &sp, bool atEnd) {
            const int count = int(sp.fit.size());
            const int i0 = atEnd ? count - 2 : 0;
            const P p0 = point(sp.fit[i0]);
            const P p1 = point(sp.fit[i0 + 1]);
            const P t0 = splineTangent(sp, i0, splineTangent);
            const P t1 = splineTangent(sp, i0 + 1, splineTangent);
            if (atEnd)
                return End{p1, t1, scaled(p0 - p1, 6) + scaled(t0, 2) + scaled(t1, 4)};
            return End{p0, t0, scaled(p1 - p0, 6) - scaled(t0, 4) - scaled(t1, 2)};
        };
        auto curvature = [&](const End &e) {
            const D speed = length(e.d1);
            return cross(e.d1, e.d2) / (speed * speed * speed);
        };
        // Which end of a spline a constraint means: "start" or "end" by
        // position in the expression, else the end sharing a point id with
        // the other entity.
        auto chooseEnd = [&](const SketchConstraint &c, int index, const SketchEntity &sp, const SketchEntity &other) {
            const QString word = c.expression.split(',').value(index).trimmed();
            if (word == "start")
                return false;
            if (word == "end")
                return true;
            const QVector<int> shared = {other.a, other.b};
            if (shared.contains(sp.b) && !shared.contains(sp.a))
                return true;
            if (shared.contains(sp.a))
                return false;
            throw std::runtime_error("spline end not shared");
        };
        auto splineJoin = [&](const SketchConstraint &c, bool withCurvature) {
            SketchEntity first = entity(c.refs.value(0));
            SketchEntity second = entity(c.refs.value(1));
            int firstIndex = 0;
            int secondIndex = 1;
            if (first.kind != EntityKind::Spline) {
                std::swap(first, second);
                std::swap(firstIndex, secondIndex);
            }
            if (first.kind != EntityKind::Spline) {
                std::swap(first, second);
                std::swap(firstIndex, secondIndex);
            }
            if (first.kind != EntityKind::Spline)
                throw std::runtime_error("a tangent or curvature join needs a spline");
            const End a = splineEnd(first, chooseEnd(c, firstIndex, first, second));
            if (second.kind == EntityKind::Line) {
                const P d = direction(second.id);
                row(cross(d, a.d1) / (length(d) * length(a.d1)));
                if (withCurvature)
                    row(curvature(a));
                return;
            }
            if (second.kind == EntityKind::Spline) {
                const End b = splineEnd(second, chooseEnd(c, secondIndex, second, first));
                row(cross(a.d1, b.d1) / (length(a.d1) * length(b.d1)));
                if (withCurvature) {
                    const double sign = c.expression.split(',').value(2).trimmed() == "-" ? -1 : 1;
                    row(curvature(a) - curvature(b) * constant(sign));
                }
                return;
            }
            const P radial = a.at - point(second.centre);
            row(dot(radial, a.d1) / (length(radial) * length(a.d1)));
            if (withCurvature) {
                const D r = radius(second.id);
                const D k = curvature(a);
                row(k * k - constant(1) / (r * r));
            }
        };
        // Arcs carry intrinsic endpoint incidence, even before user constraints.
        for(auto en:s.entities)if(en.kind==EntityKind::Arc){owner=-1;row(length(point(en.a)-point(en.centre))-radius(en.id));row(length(point(en.b)-point(en.centre))-radius(en.id));}
        for(const auto &c:s.constraints){
            if (c.driven)
                continue;
            owner=c.id;auto ref=[&](int i){if(i>=c.refs.size())throw std::runtime_error("missing reference");return c.refs[i];};
            if(c.kind==ConstraintKind::Tangent||c.kind==ConstraintKind::Equal||c.kind==ConstraintKind::Concentric)
                for(int id:c.refs)if(entity(id).kind==EntityKind::Ellipse)throw std::runtime_error("not supported for ellipses yet");
            switch(c.kind){
            case ConstraintKind::Coincident:{auto p=point(ref(0))-point(ref(1));row(p.x);row(p.y);break;}
            case ConstraintKind::Fixed:{auto xy=c.expression.split(',');if(xy.size()!=2)throw std::runtime_error("fixed coordinates required");auto p=point(ref(0));row(p.x-dimension(xy[0]));row(p.y-dimension(xy[1]));break;}
            case ConstraintKind::Horizontal:row(direction(ref(0)).y);break;
            case ConstraintKind::Vertical:row(direction(ref(0)).x);break;
            case ConstraintKind::Parallel:case ConstraintKind::Perpendicular:{auto a=direction(ref(0)),b=direction(ref(1));row((c.kind==ConstraintKind::Parallel?cross(a,b):dot(a,b))/(length(a)*length(b)));break;}
            case ConstraintKind::Tangent:{auto a=entity(ref(0)),b=entity(ref(1));
                if (a.kind == EntityKind::Spline || b.kind == EntityKind::Spline) {
                    splineJoin(c, false);
                    break;
                }
                if(b.kind==EntityKind::Line)std::swap(a,b);
                if(a.kind==EntityKind::Line){auto d=direction(a.id);
                    // A line sharing an end point with the arc: that point lies on both, so the
                    // distance row sits at an extremum there (zero gradient, Redundant). Use the
                    // perpendicularity of the line and the radius at the shared point instead.
                    int shared=-1;
                    if(b.kind==EntityKind::Arc){if(a.a==b.a||a.a==b.b)shared=a.a;else if(a.b==b.a||a.b==b.b)shared=a.b;}
                    if(shared>=0)row(dot(d,point(shared)-point(b.centre))/(length(d)*radius(b.id)));
                    else row(cross(d,point(b.centre)-point(a.a))/length(d)-radius(b.id)*constant(c.expression=="-"?-1:1));}
                else {auto rr=radius(a.id)-radius(b.id);if(rr.v<0)rr=rr*constant(-1);row(length(point(a.centre)-point(b.centre))-(c.expression=="internal"?rr:radius(a.id)+radius(b.id)));}break;}
            case ConstraintKind::Equal:{auto a=entity(ref(0)),b=entity(ref(1));if(a.kind==EntityKind::Line&&b.kind==EntityKind::Line)row(length(direction(a.id))-length(direction(b.id)));else row(radius(a.id)-radius(b.id));break;}
            case ConstraintKind::Symmetric:{auto p=point(ref(0)),q=point(ref(1));auto a=entity(ref(2));auto d=direction(a.id);P mid{(p.x+q.x)/constant(2),(p.y+q.y)/constant(2)};row(cross(d,mid-point(a.a))/length(d));row(dot(q-p,d)/length(d));break;}
            case ConstraintKind::PointOnEntity:{auto a=entity(ref(1));if(a.kind==EntityKind::Spline)throw std::runtime_error("point on a spline: Constrain a fit point instead");auto p=point(ref(0));if(a.kind==EntityKind::Line){auto d=direction(a.id);row(cross(d,p-point(a.a))/length(d));}else if(a.kind==EntityKind::Ellipse){const auto axis=point(a.a)-point(a.centre),delta=p-point(a.centre);const auto major=length(axis);const P unit{axis.x/major,axis.y/major};const auto along=dot(delta,unit)/major,across=cross(unit,delta)/radius(a.id);row(along*along+across*across-constant(1));}else row(length(p-point(a.centre))-radius(a.id));break;}
            case ConstraintKind::Distance:case ConstraintKind::HorizontalDistance:case ConstraintKind::VerticalDistance:{auto p=point(ref(1))-point(ref(0));auto d=dimension(c.expression);if(c.kind==ConstraintKind::Distance&&d.v<=0)throw std::runtime_error("distance must be positive");row((c.kind==ConstraintKind::Distance?length(p):c.kind==ConstraintKind::HorizontalDistance?p.x:p.y)-d);break;}
            case ConstraintKind::Radius:case ConstraintKind::Diameter:{auto d=dimension(c.expression);if(d.v<=0)throw std::runtime_error("radius must be positive");row(radius(ref(0))*constant(c.kind==ConstraintKind::Diameter?2:1)-d);break;}
            case ConstraintKind::Angle:{auto a=direction(ref(0)),b=direction(ref(1));D r=angle(cross(a,b),dot(a,b))-dimension(c.expression)*constant(M_PI/180);r.v=std::remainder(r.v,2*M_PI);row(r);break;}
            case ConstraintKind::Midpoint: {
                const auto line = entity(ref(1));
                if (line.kind != EntityKind::Line)
                    throw std::runtime_error("line required");
                const auto p = point(ref(0));
                const auto a = point(line.a);
                const auto b = point(line.b);
                row(p.x - (a.x + b.x) / constant(2));
                row(p.y - (a.y + b.y) / constant(2));
                break;
            }
            case ConstraintKind::Concentric: {
                const auto d = point(entity(ref(0)).centre) - point(entity(ref(1)).centre);
                row(d.x);
                row(d.y);
                break;
            }
            case ConstraintKind::Curvature:
                splineJoin(c, true);
                break;
            case ConstraintKind::Collinear: {
                const auto first = entity(ref(0));
                const auto d = direction(first.id);
                const auto e2 = direction(ref(1));
                row(cross(d, point(entity(ref(1)).a) - point(first.a)) / length(d));
                row(cross(d, e2) / (length(d) * length(e2)));
                break;
            }
            }
        }return out;
    };
    Rows current;
    try {current=rows(x);}catch(const std::exception &){result.status=SketchStatus::Conflicting;result.residual=INFINITY;if(owner>=0)result.conflicting.append(owner);return result;}
    double lambda = 1e-3;
    double scale = 1;
    for (double v : x)
        scale = qMax(scale, std::fabs(v));
    double tolerance = 1e-12 * scale;
    if (std::isfinite(options.absoluteResidualTolerance) && options.absoluteResidualTolerance > 0)
        tolerance = qMin(tolerance, options.absoluteResidualTolerance);
    for (int iteration = 0; iteration < 100 && std::sqrt(norm2(current.r)) >= tolerance; ++iteration) {
        result.iterations = iteration + 1;
        Matrix a(n,Vector(n,0));Vector b(n,0);
        for(int r=0;r<current.r.size();++r)for(int i=0;i<n;++i){b[i]-=current.j[r][i]*current.r[r];for(int j=0;j<n;++j)a[i][j]+=current.j[r][i]*current.j[r][j];}
        double dampingScale=1e-12;
        for(int i=0;i<n;++i)dampingScale=qMax(dampingScale,a[i][i]);
        for(int i=0;i<n;++i)a[i][i]+=lambda*(uniformDamping?dampingScale:qMax(a[i][i],1e-12));
        Vector delta;if(!linear(a,b,&delta)){lambda*=10;continue;}Vector trial=x;for(int i=0;i<n;++i)trial[i]+=delta[i];
        bool positive=true;for(int i:radii)positive&=trial[i]>0;
        for(const auto &en:s.entities)if(en.kind==EntityKind::Ellipse){
            if(!points.contains(en.a)||!points.contains(en.centre)){positive=false;continue;}
            const int ai=points[en.a],ci=points[en.centre];const double major=std::hypot(trial[ai]-trial[ci],trial[ai+1]-trial[ci+1]);
            positive&=std::isfinite(major)&&major>=trial[radii[en.id]];
        }
        try {auto next=rows(trial);if(positive&&norm2(next.r)<norm2(current.r)){x=trial;current=next;lambda=qMax(1e-15,lambda/10);}else lambda*=10;}catch(const std::exception &){lambda*=10;}
    }
    result.residual=std::sqrt(norm2(current.r));const auto factor=qr(current.j,n);result.freedoms=n-factor.rank;
    if(result.residual>=tolerance){result.status=SketchStatus::Conflicting;double largest=0;QMap<int,double> errors;for(int i=0;i<current.r.size();++i)if(current.owners[i]>=0){errors[current.owners[i]]+=current.r[i]*current.r[i];largest=qMax(largest,errors[current.owners[i]]);}for(auto i=errors.cbegin();i!=errors.cend();++i)if(i.value()>largest*1e-4)result.conflicting.append(i.key());}
    else if(factor.rank<current.r.size()){
        result.status=SketchStatus::Redundant;Matrix independent;int rank=0;
        for(int i=0;i<current.j.size();++i){auto trial=independent;trial.append(current.j[i]);const int next=qr(trial,n).rank;if(next==rank){if(current.owners[i]>=0&&!result.conflicting.contains(current.owners[i]))result.conflicting.append(current.owners[i]);}else {independent=trial;rank=next;}}
    }else result.status=result.freedoms?SketchStatus::UnderConstrained:SketchStatus::FullyConstrained;
    // Back-substitute R to obtain each null vector, then unpermute its entries.
    Vector free(n,0);for(int c=factor.rank;c<n;++c){Vector v(n,0);v[c]=1;for(int i=factor.rank-1;i>=0;--i){double sum=0;for(int j=i+1;j<n;++j)sum+=factor.r[i][j]*v[j];v[i]=-sum/factor.r[i][i];}for(int i=0;i<n;++i)free[factor.order[i]]=qMax(free[factor.order[i]],std::fabs(v[i]));}
    for(auto &p:s.points){int i=points[p.id];p.x=x[i];p.y=x[i+1];if(free[i]>1e-9||free[i+1]>1e-9)result.freePoints.append(p.id);}
    for(auto &en:s.entities)if(radii.contains(en.id))en.radius=x[radii[en.id]];
    return result;
}
SolveResult solve(Sketch &s, const Evaluator &e, const SolveOptions &options) {
    return solveWithDamping(s,e,options,false);
}
// RD-8: hold the dragged point at the cursor with a temporary Fixed row and
// solve; when that is impossible, start from the cursor and let the
// constraints pull it back. A failed solve leaves the sketch unchanged.
SolveResult solveDrag(Sketch &s, const Evaluator &e, int pointId, QPointF target)
{
    Sketch trial = s;
    bool found = false;
    for (auto &p : trial.points)
        if (p.id == pointId) {
            p.x = target.x();
            p.y = target.y();
            found = true;
        }
    SolveResult result;
    if (!found) {
        result.status = SketchStatus::Conflicting;
        return result;
    }
    int next = 0;
    for (const auto &c : trial.constraints)
        next = std::max(next, c.id + 1);
    Sketch held = trial;
    held.constraints.append({next, ConstraintKind::Fixed, {pointId},
                             QString::number(target.x(), 'g', 17) + "," + QString::number(target.y(), 'g', 17)});
    const SolveResult heldResult = solveWithDamping(held,e,{},true);
    if (heldResult.status != SketchStatus::Conflicting) {
        held.constraints.removeLast();
        result = solve(held, e);
        s = held;
        return result;
    }
    result = solve(trial, e);
    if (result.status == SketchStatus::Conflicting)
        return result;
    s = trial;
    return result;
}
}
