#include "geometry.h"
#include "evaluator.h"
#include "vecmath.h"
#include "units.h"
#include "profiles.h"
#include "revolvedprofile.h"
#include "prismwall.h"
#include "fluidshape.h"
#include "containment.h"
#include "tankvolume.h"
#include "constraintrole.h"
#include "booleans.h"
#include "featuremods.h"
#include <algorithm>
#include <functional>
#include <QJsonArray>
#include <limits>
namespace Fluid {
namespace {
// For each elliptic end, the nearest admissible sphere centre lies beyond
// s + sqrt(r^2 - rho(s)^2) on every narrow cross-section (mirrored at high).
double domeCentreOffset(double R, double h, double r)
{
    if (h == 0)
        return r;
    const double a = R * R / (h * h);
    const double start = h * std::sqrt(std::max(0.0, 1 - r * r / (R * R)));
    auto bound = [&](double t) {
        return -t + std::sqrt(std::max(0.0, r * r - R * R + a * t * t));
    };
    double offset = std::max(bound(start), bound(h));
    if (a < 1) {
        const double critical = std::sqrt(std::max(0.0, (R * R - r * r) / (a * (1 - a))));
        if (critical >= start && critical <= h)
            offset = std::max(offset, bound(critical));
    }
    return offset;
}
bool sphereFits(const Containment &tank, double centre, double r)
{
    const double tolerance = 64 * std::numeric_limits<double>::epsilon() * tank.R * tank.R;
    if (r > tank.R || centre - r < tank.pieces.first().sFrom - tolerance / tank.R
        || centre + r > tank.pieces.last().sTo + tolerance / tank.R)
        return false;
    for (const auto &piece : tank.pieces) {
        const double lo = std::max(piece.sFrom, centre - r);
        const double hi = std::min(piece.sTo, centre + r);
        if (lo > hi)
            continue;
        const double a = piece.r2.value(2) + 1;
        const double localCentre = centre - piece.polynomialOrigin;
        const double b = piece.r2.value(1) - 2 * localCentre;
        const double c = piece.r2.value(0) - r * r + localCentre * localCentre;
        const double localLow = lo - piece.polynomialOrigin;
        const double localHigh = hi - piece.polynomialOrigin;
        auto gap = [&](double s) { return (a * s + b) * s + c; };
        double minimum = std::min(gap(localLow), gap(localHigh));
        if (a > 0) {
            const double critical = -b / (2 * a);
            if (critical > localLow && critical < localHigh)
                minimum = std::min(minimum, gap(critical));
        }
        if (minimum < -tolerance)
            return false;
    }
    return true;
}
QString domeOffsetText(const QString &aspect, const QString &q)
{
    const QString a = "(" + aspect + ")";
    const QString ratio = "(" + q + ")";
    // The end or the clamped stationary point maximizes the centre bound.
    // Positive floors only avoid the removable flat/hemisphere singularities.
    const QString narrow = "sqrt(maximum(0,1-" + ratio + "^2))";
    const QString critical = "sqrt(maximum(0,1-" + ratio + "^2)*" + a
        + "^2/maximum(1e-30," + a + "^2-1))";
    const QString u = "minimum(1,maximum(" + narrow + "," + critical + "))";
    return "maximum(" + ratio + "-" + a + ",-" + a + "*" + u
        + "+sqrt(maximum(0," + ratio + "^2-1+" + u + "^2)))";
}
std::optional<Feature> domedFill(const FluidDesign &d, const Feature &tank, const FluidSpec &material,
                               const QString &fractionText, bool fraction, QString *error)
{
    auto refuse = [&](const QString &why) -> std::optional<Feature> {
        if (error)
            *error = why;
        return {};
    };
    if (!fraction)
        return refuse("A closed domed tank fill requires a volume fraction");
    Evaluator e(d);
    QString why;
    const auto R = e.length(tank.dims.value("radius"), &why);
    if (!R)
        return refuse(why);
    const auto L = e.length(tank.dims.value("length"), &why);
    if (!L)
        return refuse(why);
    const auto la = e.value(tank.dims.value("low_aspect"), &why);
    if (!la)
        return refuse(why);
    const auto ha = e.value(tank.dims.value("high_aspect"), &why);
    if (!ha)
        return refuse(why);
    const auto fillFraction = e.value(fractionText, &why);
    if (!fillFraction)
        return refuse(why);
    const auto moments = domedTankMoments(*R, *L, *la, *ha, {}, {0, 0, 1});
    if (!moments || !(moments->volume > 0))
        return refuse("Domed tank must have a finite positive inner volume");
    if (!(*fillFraction > 0 && *fillFraction < 1))
        return refuse("Fill volume fraction must be strictly between 0 and 1");
    const double r = std::cbrt(moments->volume * *fillFraction * 3 / (4 * M_PI));
    if (!std::isfinite(r) || r > *R)
        return refuse("fill shape does not fit the domed tank");
    const double low = -*L / 2 + domeCentreOffset(*R, *la * *R, r);
    const double high = *L / 2 - domeCentreOffset(*R, *ha * *R, r);
    const double centre = (low + high) / 2;
    const auto containment = domedTank({}, {0, 0, 1}, *R, *L, *la, *ha);
    if (!std::isfinite(r) || low > high + 64 * std::numeric_limits<double>::epsilon() * *R
        || !sphereFits(containment, centre, r))
        return refuse("fill shape does not fit the domed tank");
    const auto density = e.value(material.density, &why);
    if (!density)
        return refuse(why);
    const auto ambient = d.ambient();
    const auto ambientDensity = ambient ? e.value(ambient->density, &why) : std::optional<double>{};
    if (!density || !ambientDensity)
        return refuse(why.isEmpty() ? "Choose an ambient fluid" : why);
    const auto ax = e.value(tank.rotationAxis.x, &why);
    if (!ax)
        return refuse(why);
    const auto ay = e.value(tank.rotationAxis.y, &why);
    if (!ay)
        return refuse(why);
    const auto az = e.value(tank.rotationAxis.z, &why);
    if (!az)
        return refuse(why);
    const Vec3 axis{*ax, *ay, *az};
    const auto degrees = e.value(tank.rotationDegrees, &why);
    const double axisLength = std::hypot(axis.x, axis.y, axis.z);
    if (!degrees || !std::isfinite(axisLength) || !(axisLength > 0))
        return refuse("Domed tank rotation must have a nonzero axis");
    const QString radius = tank.dims.value("radius");
    const QString volume = "pi*(" + radius + ")^2*((" + tank.dims.value("length")
        + ")+(2/3)*(" + radius + ")*((" + tank.dims.value("low_aspect")
        + ")+(" + tank.dims.value("high_aspect") + ")))*(" + fractionText + ")";
    const QString q = "((3/4)*((" + tank.dims.value("length") + ")/(" + radius
        + ")+(2/3)*((" + tank.dims.value("low_aspect") + ")+("
        + tank.dims.value("high_aspect") + ")))*(" + fractionText + "))^(1/3)";
    const QString sphereRadius = "(" + radius + ")*(" + q + ")";
    const QString centreText = "(" + radius + ")*("
        + domeOffsetText(tank.dims.value("low_aspect"), q) + "-"
        + domeOffsetText(tank.dims.value("high_aspect"), q) + ")/2";
    const QString axText = "(" + tank.rotationAxis.x + ")";
    const QString ayText = "(" + tank.rotationAxis.y + ")";
    const QString azText = "(" + tank.rotationAxis.z + ")";
    const QString axisNorm = "sqrt(" + axText + "^2+" + ayText + "^2+" + azText + "^2)";
    const QString nx = "(" + axText + "/" + axisNorm + ")";
    const QString ny = "(" + ayText + "/" + axisNorm + ")";
    const QString nz = "(" + azText + "/" + axisNorm + ")";
    const QString angleText = "(" + tank.rotationDegrees + ")*pi/180";
    const QString sine = "sin(" + angleText + ")";
    const QString cosine = "cos(" + angleText + ")";
    const QString dx = ny + "*" + sine + "+" + nx + "*" + nz + "*(1-" + cosine + ")";
    const QString dy = "-" + nx + "*" + sine + "+" + ny + "*" + nz + "*(1-" + cosine + ")";
    const QString dz = cosine + "+" + nz + "^2*(1-" + cosine + ")";
    Feature fill = tank;
    fill.id = Authoring::newAuthorId();
    fill.name = tank.name + " fill";
    fill.kind = FeatureKind::Sphere;
    fill.role = *density < *ambientDensity ? Role::Gas : Role::Liquid;
    fill.fluid = material.id;
    fill.dims = {{"radius", sphereRadius}, {"target_volume", volume}};
    fill.origin = {"(" + tank.origin.x + ")+(" + dx + ")*(" + centreText + ")",
                   "(" + tank.origin.y + ")+(" + dy + ")*(" + centreText + ")",
                   "(" + tank.origin.z + ")+(" + dz + ")*(" + centreText + ")"};
    fill.convex = false;
    fill.variableOffset.clear();
    for (const QString &expression : {fill.dims.value("radius"), fill.origin.x, fill.origin.y, fill.origin.z}) {
        if (!e.length(expression, &why))
            return refuse(why);
    }
    if (!e.value(fill.dims.value("target_volume"), &why))
        return refuse(why);
    return fill;
}
}
Vec3Expr axialPoint(const Feature &f, const QString &offset)
{
    auto plus = [](const QString &origin, const QString &term) {
        return origin.trimmed() == "0" ? term : "(" + origin + ")+(" + term + ")";
    };
    if (f.rotationDegrees.trimmed() == "0")
        return {f.origin.x, f.origin.y, plus(f.origin.z, offset)};
    // Rodrigues' rotation of the local z axis, as in domedFill.
    const QString ax = "(" + f.rotationAxis.x + ")", ay = "(" + f.rotationAxis.y + ")", az = "(" + f.rotationAxis.z + ")";
    const QString axisNorm = "sqrt(" + ax + "^2+" + ay + "^2+" + az + "^2)";
    const QString nx = "(" + ax + "/" + axisNorm + ")", ny = "(" + ay + "/" + axisNorm + ")", nz = "(" + az + "/" + axisNorm + ")";
    const QString angle = "(" + f.rotationDegrees + ")*pi/180", sine = "sin(" + angle + ")", cosine = "cos(" + angle + ")";
    const QString term = ")*(" + offset + ")";
    return {plus(f.origin.x, "(" + ny + "*" + sine + "+" + nx + "*" + nz + "*(1-" + cosine + ")" + term),
            plus(f.origin.y, "(-" + nx + "*" + sine + "+" + ny + "*" + nz + "*(1-" + cosine + ")" + term),
            plus(f.origin.z, "(" + cosine + "+" + nz + "^2*(1-" + cosine + ")" + term)};
}
bool fillableWall(const Feature &f)
{
    if (f.suppressed || f.role != Role::Wall)
        return false;
    if (f.kind == FeatureKind::Revolve)
        return f.profileOpen && f.revolveDegrees.trimmed() == "360";
    return f.kind == FeatureKind::CylinderTank || f.kind == FeatureKind::BoxTank || f.kind == FeatureKind::DomedTank;
}
std::optional<Feature> tankFill(const FluidDesign &d,const Id &id,const Id &fluid,const QString &height,bool fraction,QString *error) {
    const auto tank=d.feature(id);const auto material=d.fluid(fluid);
    auto refuse=[&](QString why)->std::optional<Feature>{if(error)*error=why;return {};};
    if(!tank||!fillableWall(*tank))return refuse("Choose an unsuppressed tank wall or a full Revolve wall");
    if(!material||material->ambient)return refuse("Choose a liquid fluid");
    if (tank->kind == FeatureKind::Revolve) {
        // FIX-012: the liquid follows the wall's own profile up to the fill
        // height (profiles.cpp), so every wetted face lies on a wall face.
        Feature fill = *tank;
        fill.id = Authoring::newAuthorId();
        fill.name = tank->name + " fill";
        fill.role = Role::Liquid;
        fill.fluid = fluid;
        fill.profileOpen = false;
        fill.link = {};
        fill.wallSurface = "auto";
        fill.convex = false;
        fill.variableOffset.clear();
        fill.dims["fill_of"] = tank->id;
        fill.dims["fill_height"] = height;
        if (fraction)
            fill.dims["fill_fraction"] = "true";
        else
            fill.dims.remove("fill_fraction");
        auto probe = d;
        probe.features.append(fill);
        QStringList errors;
        const auto solid = sketchSolid(probe, fill, Evaluator(probe), &errors);
        if (!solid || !errors.isEmpty())
            return refuse(errors.isEmpty() ? QString("The fill does not evaluate") : errors.join("; ").remove(fill.name + ": "));
        return fill;
    }
    if (tank->kind == FeatureKind::DomedTank)
        return domedFill(d, *tank, *material, height, fraction, error);
    Evaluator evaluator(d);QString why;const auto maximum=evaluator.length(tank->dims.value("height"),&why);
    const auto input=fraction?evaluator.value(height,&why):evaluator.length(height,&why);
    if(!maximum||!input)return refuse(why);
    const double h=*input*(fraction?*maximum:1);
    if(!(h>0&&h<*maximum))return refuse("Fill must be strictly between the floor and tank rim");
    Feature fill=*tank;fill.id=Authoring::newAuthorId();fill.name=tank->name+" fill";fill.role=Role::Liquid;fill.fluid=fluid;
    fill.kind=tank->kind==FeatureKind::CylinderTank?FeatureKind::Cylinder:FeatureKind::Box;fill.dims.remove("wall");
    fill.dims["height"]=fraction?"("+height+")*("+tank->dims.value("height")+")":height;fill.convex=false;fill.variableOffset.clear();return fill;
}
static Loop circle(double r,double z,bool reverse=false) {
    Loop l;for(int i=0;i<64;++i){const double t=(reverse?-1:1)*2*M_PI*i/64;l.points.append({r*std::cos(t),r*std::sin(t),z});l.curveKind.append(1);}return l;
}
static Face plane(Id id,int index,Vec3 n,const QVector<Vec3> &points) {
    Face f;f.feature=id;f.index=index;f.outward=n;f.surface.type=SurfaceType::Plane;f.surface.axis=n;f.surface.point=points[0];f.loops={{points,QVector<int>(points.size(),0)}};return f;
}
static Face disk(Id id,int index,double r,double z,Vec3 n) {
    auto f=plane(id,index,n,{{0,0,z}});f.loops={circle(r,z,n.z<0)};return f;
}
static QVector<Face> boxFaces(Id id,double w,double d,double bottom,double top) {
    const double x=w/2,y=d/2;
    return {plane(id,0,{0,0,-1},{{-x,-y,bottom},{-x,y,bottom},{x,y,bottom},{x,-y,bottom}}),
      plane(id,1,{0,0,1},{{-x,-y,top},{x,-y,top},{x,y,top},{-x,y,top}}),
      plane(id,2,{0,-1,0},{{-x,-y,bottom},{x,-y,bottom},{x,-y,top},{-x,-y,top}}),
      plane(id,3,{1,0,0},{{x,-y,bottom},{x,y,bottom},{x,y,top},{x,-y,top}}),
      plane(id,4,{0,1,0},{{x,y,bottom},{-x,y,bottom},{-x,y,top},{x,y,top}}),
      plane(id,5,{-1,0,0},{{-x,y,bottom},{-x,-y,bottom},{-x,-y,top},{-x,y,top}})};
}
static Face side(Id id,int index,double radius,double bottom,double top,bool away=true) {
    Face f;f.feature=id;f.index=index;f.surface={SurfaceType::Cylinder,{0,0,0},{0,0,1},radius,0,0,0};f.loops={circle(radius,bottom),circle(radius,top)};f.outward={away?1.0:-1.0,0,0};f.outwardAway=away;return f;
}
static Face domeFace(Id id, int index, double R, double join, double aspect, bool low, QStringList *errors)
{
    const double sign = low ? -1 : 1;
    if (aspect == 0)
        return disk(id, index, R, join, {0, 0, -sign});
    Face face;
    face.feature = id;
    face.index = index;
    face.outward = {0, 0, -sign};
    face.outwardAway = false;
    face.loops = {circle(R, join, low)};
    if (aspect == 1) {
        face.surface = {SurfaceType::Sphere, {0, 0, join}, {0, 0, sign}, R, 0, 0, 0};
        return face;
    }
    const double h = aspect * R;
    auto section = [=](double u) {
        const double angle = (low ? 1 - u : u) * M_PI / 2;
        const double rho = (low ? u == 0 : u == 1) ? 0 : R * std::cos(angle);
        return QPointF(join + sign * h * std::sin(angle), rho);
    };
    QVector<ProfileSegment> chain;
    for (int i = 0; i < 64; ++i) {
        ProfileSegment segment;
        segment.kind = EntityKind::Line;
        segment.a = section(double(i) / 64);
        segment.b = section(double(i + 1) / 64);
        chain.append(segment);
    }
    const auto profile = RevolvedProfile::make(chain, errors);
    face.surface.type = SurfaceType::Revolved;
    face.surface.axis = {0, 0, 1};
    if (profile)
        face.surface.profile = std::make_shared<const RevolvedProfile>(*profile);
    face.patch = [=](double u, double v) {
        const auto p = section(u);
        const double angle = 2 * M_PI * v;
        return Vec3{p.y() * std::cos(angle), p.y() * std::sin(angle), p.x()};
    };
    // s increases with u at both ends: du cross dv points into the tank.
    face.patchForward = true;
    face.patchCols = 64;
    face.patchRows = 64;
    face.patchWidth = M_PI / 2 * std::max(R, h);
    face.patchHeight = 2 * M_PI * R;
    return face;
}
// D-259 (plan 4.5): one trimmed face on an exact surface. Parameters and
// loops are design-unit expressions; the outward side follows the loops
// (counter-clockwise about it), so walls, constraints and Checks treat the
// face like any primitive face.
static std::optional<Face> patchFace(const Feature &f, const std::function<double(const QString &, bool)> &val, QStringList *errors)
{
    const QString kind = f.dims.value("surface");
    const auto refuse = [&](const QString &why) -> std::optional<Face> { errors->append(f.name + ": " + why); return std::nullopt; };
    Face face;
    face.feature = f.id;
    auto &s = face.surface;
    s.type = kind == "plane" ? SurfaceType::Plane : kind == "cylinder" ? SurfaceType::Cylinder : kind == "cone" ? SurfaceType::Cone
           : kind == "sphere" ? SurfaceType::Sphere : kind == "torus" ? SurfaceType::Torus : SurfaceType::Freeform;
    if (s.type == SurfaceType::Freeform)
        return refuse("patch surface must be plane, cylinder, cone, sphere or torus");
    const auto dim = [&](const char *key, const char *fallback, bool length) { return val(f.dims.value(key, fallback), length); };
    s.point = {dim("px", "0", true), dim("py", "0", true), dim("pz", "0", true)};
    const Vec3 axis{dim("ax", "0", false), dim("ay", "0", false), dim("az", "1", false)};
    if (!(norm(axis) > 0) || !std::isfinite(norm(axis)))
        return refuse("patch axis must be finite and nonzero");
    s.axis = unit(axis);
    if (s.type == SurfaceType::Cylinder || s.type == SurfaceType::Sphere || s.type == SurfaceType::Torus) {
        s.radius = dim("radius", "0", true);
        if (!(s.radius > 0))
            return refuse("patch radius must be positive");
    }
    if (s.type == SurfaceType::Torus) {
        s.minor = dim("minor", "0", true);
        if (!(s.minor > 0))
            return refuse("patch minor radius must be positive");
    }
    if (s.type == SurfaceType::Cone) {
        s.k = dim("k", "0", false);
        s.s0 = dim("s0", "0", true);
        if (!(s.k > 0) || !std::isfinite(s.k))
            return refuse("patch cone slope k must be positive");
    }
    double size = std::max({s.radius, s.minor, 0.0});
    for (const auto &stored : f.loops) {
        Loop loop;
        for (int i = 0; i < stored.points.size(); ++i) {
            const auto &q = stored.points[i];
            loop.points << Vec3{val(q.x, true), val(q.y, true), val(q.z, true)};
            loop.curveKind << stored.kinds.value(i, 0);
            size = std::max(size, norm(loop.points.last() - s.point));
        }
        if (loop.points.size() < 2 || (loop.points.size() < 3 && s.type == SurfaceType::Plane))
            return refuse("patch loop " + QString::number(face.loops.size() + 1) + " needs at least three points");
        face.loops << loop;
    }
    if (face.loops.isEmpty())
        return refuse("patch needs an outer loop");
    // Converted loops are projected onto the surface; allow round-off of the stored digits.
    const double tolerance = 1e-6 * std::max(size, 1e-9);
    for (int l = 0; l < face.loops.size(); ++l)
        for (const auto &q : face.loops[l].points)
            if (!onFaceSurface(q, face, tolerance))
                return refuse(QString("patch loop %1 leaves the %2 surface").arg(l + 1).arg(kind));
    const int turn = loopOrientation(s, face.loops);
    if (turn == 0)
        return refuse("patch loops bound no area");
    if (s.type == SurfaceType::Plane) {
        s.axis = s.axis * turn;
        face.outward = s.axis;
    } else {
        face.outwardAway = turn > 0;
        const auto &q = face.loops.first().points.first();
        Vec3 n = s.axis;
        const Vec3 y = q - s.point, radial = unit(y - s.axis * dot(y, s.axis));
        if (s.type == SurfaceType::Sphere) n = unit(y);
        else if (s.type == SurfaceType::Cylinder) n = radial;
        else if (s.type == SurfaceType::Cone) n = unit(radial - s.axis * s.k);
        else if (s.type == SurfaceType::Torus) n = unit(y - radial * s.radius);
        face.outward = n * turn;
        face.displayTriangles = chartTriangles(face, 96, 48);
    }
    return face;
}

// D-259 Task 17: the bounding box of a solid's loops (sphere faces by radius).
static std::pair<Vec3, Vec3> solidBox(const Solid &s)
{
    Vec3 lo{1e300, 1e300, 1e300}, hi{-1e300, -1e300, -1e300};
    const auto add = [&](const Vec3 &p) {
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    };
    for (const auto &f : s.faces) {
        for (const auto &l : f.loops)
            for (const auto &p : l.points)
                add(p);
        if (f.loops.isEmpty() && f.surface.type == SurfaceType::Sphere) {
            const double r = f.surface.radius;
            add(f.surface.point - Vec3{r, r, r});
            add(f.surface.point + Vec3{r, r, r});
        }
        if (f.patch)
            for (int i = 0; i <= 4; ++i)
                for (int j = 0; j <= 4; ++j)
                    add(f.patch(i / 4.0, j / 4.0));
    }
    return {lo, hi};
}

static bool touches(const Solid &a, const Solid &b)
{
    const auto [alo, ahi] = solidBox(a);
    const auto [blo, bhi] = solidBox(b);
    const double eps = 1e-12;
    return alo.x <= bhi.x + eps && blo.x <= ahi.x + eps && alo.y <= bhi.y + eps && blo.y <= ahi.y + eps && alo.z <= bhi.z + eps
        && blo.z <= ahi.z + eps;
}

// D-259 Task 17: the Operation of Extrude and Revolve. Join merges the tool
// into its target (the listed bodies, else the first earlier body of the same
// role it touches) as Solid::joined. Cut and Intersect go to applyBooleans.
static void applyOperations(const FluidDesign &d, QVector<Solid> &result, QStringList &errors)
{
    for (int i = 0; i < result.size();) {
        const Feature *f = d.feature(result[i].feature);
        const QString op = f ? f->operation : QString("new");
        if (op.isEmpty() || op == "new") {
            ++i;
            continue;
        }
        if (op == "join") {
            int target = -1;
            for (int j = 0; j < result.size() && target < 0; ++j)
                if (j != i && (f->targets.isEmpty() ? result[j].role == result[i].role && touches(result[j], result[i])
                                                    : f->targets.contains(result[j].feature)))
                    target = j;
            if (target < 0) {
                errors.append(f->name + ": Join touches no body of the same role");
                result.removeAt(i);
                continue;
            }
            auto &into = result[target];
            into.faces += result[i].faces;
            into.volume += result[i].volume;
            into.joined << result[i].feature << result[i].joined;
            result.removeAt(i);
            continue;
        }
        ++i;   // Cut and Intersect: applyBooleans below
    }
    const auto cut = applyBooleans(d, result);
    result = cut.solids;
    errors += cut.refused;
}

QVector<Solid> evaluate(const FluidDesign &d,QStringList *diagnostics) {
    QStringList errors;Evaluator e(d);errors=e.diagnostics();QVector<Solid> result;
    for(const auto &f:d.features) {
        if(f.suppressed)continue;
        // Boundary curves are one-dimensional declarations, not solid faces.
        // filmgen evaluates their sketches directly, including open line chains.
        if (f.role == Role::BoundaryCurve && !f.sketch.isEmpty())
            continue;
        const int before=int(errors.size());
        auto val=[&](const QString &s,bool length=false){QString why;const auto v=length?e.length(s,&why):e.value(s,&why);if(!v)errors.append(f.name+": "+why);return v.value_or(0);};
        auto dim=[&](const QString &key){const double v=val(f.dims.value(key),true);if(!(v>0))errors.append(f.name+": dimension "+key+" must be positive");return v;};
        const Vec3 o{val(f.origin.x,true),val(f.origin.y,true),val(f.origin.z,true)};
        Vec3 axis{val(f.rotationAxis.x),val(f.rotationAxis.y),val(f.rotationAxis.z)};
        const double angle=f.kind==FeatureKind::DomedTank?val(f.rotationDegrees)*(M_PI/180):val(f.rotationDegrees)*M_PI/180;
        if (f.kind == FeatureKind::DomedTank) {
            const double axisLength = std::hypot(axis.x, axis.y, axis.z);
            if (!std::isfinite(axisLength) || !(axisLength > 0))
                errors.append(f.name + ": rotation axis must be finite and nonzero");
            else
                axis = {axis.x / axisLength, axis.y / axisLength, axis.z / axisLength};
        } else if(norm(axis)==0)errors.append(f.name+": rotation axis must be nonzero");else axis=unit(axis);
        auto rotate=[=](Vec3 p){return rotateAxisAngle(p,axis,angle);};
        Solid s;s.feature=f.id;s.role=f.role;
        if(f.role==Role::PinnedEdge&&!f.sketch.isEmpty()) {
            auto swept=sketchSolid(d,f,e,&errors);if(swept)s=*swept;
        } else switch(f.kind) {
        case FeatureKind::Box:case FeatureKind::Plate:case FeatureKind::BoxTank: {
            const double w=dim("width"),depth=dim("depth");
            const double h=dim(f.kind==FeatureKind::Plate?"thickness":"height");
            s.faces=boxFaces(f.id,w,depth,f.kind==FeatureKind::Plate?-h:0,f.kind==FeatureKind::Plate?0:h);s.volume=w*depth*h;
            if(f.kind==FeatureKind::BoxTank) {
                const double t=dim("wall");auto inner=s.faces;inner.removeAt(1);
                for(auto &a:inner){a.outward=a.outward*(-1);a.surface.axis=a.outward;for(auto &l:a.loops)std::reverse(l.points.begin(),l.points.end());}
                auto outer=boxFaces(f.id,w+2*t,depth+2*t,-t,h);outer.removeAt(1);s.faces=inner+outer;
                for(int i=0;i<4;++i) {const auto &in=inner[i+1].loops[0].points;const auto &out=outer[i+1].loops[0].points;
                    s.faces.append(plane(f.id,0,{0,0,1},{in[2],in[3],out[3],out[2]}));}
                s.volume=(w+2*t)*(depth+2*t)*(h+t)-w*depth*h;
            }
            break;
        }
        case FeatureKind::Cylinder:case FeatureKind::Rod: {
            const double r=dim("radius"),h=dim("height");s.faces={disk(f.id,0,r,0,{0,0,-1}),disk(f.id,1,r,h,{0,0,1}),side(f.id,2,r,0,h)};s.volume=M_PI*r*r*h;
            if(f.dims.contains("inner_radius")) {const double inner=dim("inner_radius");if(inner>=r)errors.append(f.name+": inner radius must be less than radius");
                for(int i=0;i<2;++i)s.faces[i].loops.append(circle(inner,i?h:0,i==1));
                s.faces.append(side(f.id,3,inner,0,h,false));s.volume-=M_PI*inner*inner*h;}
            if(f.dims.contains("top_shift_x")||f.dims.contains("top_shift_y")) {
                Vec3 shift{val(f.dims.value("top_shift_x","0"),true),val(f.dims.value("top_shift_y","0"),true),0};
                s.faces[1].surface.point=s.faces[1].surface.point+shift;
                for(auto &loop:s.faces[1].loops)for(auto &p:loop.points)p=p+shift;
                for(int i=2;i<s.faces.size();++i)for(auto &p:s.faces[i].loops[1].points)p=p+shift;
            }
            break;
        }
        case FeatureKind::CylinderTank: {
            const double r=dim("radius"),h=dim("height"),t=dim("wall");
            s.faces={disk(f.id,0,r,0,{0,0,1}),side(f.id,1,r,0,h,false),disk(f.id,2,r+t,-t,{0,0,-1}),side(f.id,3,r+t,-t,h)};
            auto top=disk(f.id,4,r+t,h,{0,0,1});top.loops.append(circle(r,h,true));s.faces.append(top);
            s.volume=M_PI*((r+t)*(r+t)*(h+t)-r*r*h);break;
        }
        case FeatureKind::DomedTank: {
            const double r = dim("radius");
            const double length = val(f.dims.value("length"), true);
            const double lowAspect = val(f.dims.value("low_aspect"));
            const double highAspect = val(f.dims.value("high_aspect"));
            const double wall = val(f.dims.value("wall"), true);
            const auto moments = domedTankMoments(r, length, lowAspect, highAspect, {}, {0, 0, 1});
            if (!moments || !(moments->volume > 0) || !(wall >= 0) || !std::isfinite(wall)) {
                errors.append(f.name + ": radius must be positive; length, dome aspects and wall must be finite and nonnegative");
                break;
            }
            s.faces = {domeFace(f.id, 0, r, -length / 2, lowAspect, true, &errors),
                       side(f.id, 1, r, -length / 2, length / 2, false),
                       domeFace(f.id, 2, r, length / 2, highAspect, false, &errors)};
            if (length == 0) {
                auto &cylinder = s.faces[1];
                cylinder.patch = [=](double, double v) {
                    const double angle = 2 * M_PI * v;
                    return Vec3{r * std::cos(angle), r * std::sin(angle), 0};
                };
                cylinder.patchCols = 1;
                cylinder.patchRows = 64;
                cylinder.patchHeight = 2 * M_PI * r;
            }
            s.volume = moments->volume;
            break;
        }
        case FeatureKind::Sphere: {
            const double r=dim("radius");Face a;a.feature=f.id;a.surface={SurfaceType::Sphere,{0,0,0},{0,0,1},r,0,0,0};a.outward={0,0,1};s.faces={a};s.volume=4*M_PI*r*r*r/3;break;
        }
        case FeatureKind::SphericalCap: {
            double r,h,a;
            if(f.dims.contains("radius")) {r=dim("radius");const double theta=val(f.dims.value("contact_angle"));if(!(theta>0&&theta<180))errors.append(f.name+": contact angle must be strictly between 0 and 180 degrees");h=r*(1-std::cos(theta*M_PI/180));a=r*std::sin(theta*M_PI/180);}
            else {a=dim("base_radius");h=dim("height");r=(a*a+h*h)/(2*h);}
            Face cap;cap.feature=f.id;cap.index=1;cap.surface={SurfaceType::Sphere,{0,0,h-r},{0,0,1},r,0,0,0};cap.outward={0,0,1};cap.loops={circle(a,0)};
            s.faces={disk(f.id,0,a,0,{0,0,-1}),cap};s.volume=M_PI*h*(3*a*a+h*h)/6;
            // An explicit spherical support forms an exact primitive cavity;
            // this does not infer an intersection or perform a boolean.
            if(f.dims.contains("support_radius")) {
                const double R=dim("support_radius");
                if(R<=a)errors.append(f.name+": wetted cap on sphere is wider than a hemisphere");
                else {const double z=-std::sqrt(R*R-a*a),sag=R+z;
                    if(sag>=h)errors.append(f.name+": spherical support exceeds drop height");
                    auto base=cap;base.index=0;base.surface={SurfaceType::Sphere,{0,0,z},{0,0,1},R,0,0,0};base.outward={0,0,-1};base.outwardAway=false;base.loops={circle(a,0)};s.faces[0]=base;s.volume-=M_PI*sag*sag*(R-sag/3);
                }
            }
            break;
        }
        case FeatureKind::Ring: {const double r=dim("radius");auto a=disk(f.id,0,r,0,{0,0,1});s.faces={a};break;}
        case FeatureKind::Extrude:case FeatureKind::Revolve:{auto swept=sketchSolid(d,f,e,&errors);if(swept)s=*swept;break;}
        // A hosted shape is already in its host's evaluated world frame.
        case FeatureKind::FluidShape:{auto shape=fluidShapeSolid(d,f,e,&errors);if(shape&&errors.size()==before)result<<*shape;continue;}
        case FeatureKind::Patch:{auto face=patchFace(f,val,&errors);if(face)s.faces={*face};break;}
        }
        if(f.dims.contains("target_volume")&&!(f.kind==FeatureKind::Extrude&&f.role==Role::Wall&&f.dims.value("tube")=="inside")) {const double volume=val(f.dims["target_volume"])*toSI(Quantity::Volume,effectiveUnits(d.units).length,1);if(!(volume>0))errors.append(f.name+": target volume must be positive");else s.volume=volume;}
        if(errors.size()!=before)continue;
        for(int i=0;i<s.faces.size();++i){auto &a=s.faces[i];a.index=i;if(a.surface.prism){auto p=std::make_shared<PrismProfile>(*a.surface.prism);p->c=rotate(p->c)+o;p->eu=rotate(p->eu);p->ev=rotate(p->ev);p->a=rotate(p->a);a.surface.prism=p;}if(a.patch){auto patch=a.patch;a.patch=[patch,rotate,o](double u,double v){return rotate(patch(u,v))+o;};}a.outward=rotate(a.outward);a.surface.point=rotate(a.surface.point)+o;a.surface.axis=rotate(a.surface.axis);for(auto &l:a.loops)for(auto &p:l.points)p=rotate(p)+o;}
        QVector<Solid> copies;   // D-259 Tasks 25-26: split sides and pattern copies
        applyFeatureModifiers(f,e,s,copies,errors);
        if(errors.size()!=before)continue;
        result.append(s);
        result+=copies;
    }
    applyOperations(d, result, errors);   // D-259 Task 17
    if(diagnostics)*diagnostics=errors;
    return result;
}
}
