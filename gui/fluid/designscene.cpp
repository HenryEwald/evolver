#include "designscene.h"
#include "vecmath.h"
#include "freebody.h"
#include "evaluator.h"
#include "units.h"
#include "vaneset.h"
#include "zerovanegen.h"
#include "vendor/earcut.hpp"
#include <algorithm>
#include <optional>
namespace Fluid {
namespace {
Vec3 centre(const Loop &l) {Vec3 c;for(auto p:l.points)c=c+p;return c*(1.0/l.points.size());}
// The zero-vane preview (D-207) from one zeroVaneLayout: each copy's vane pieces
// and window, clipped by the tank section in the copy's own half-plane, and the
// seam seed mesh. Model units times the length scale give scene coordinates.
void addZeroVanes(DesignScene &scene, const ZeroVaneLayout &l, double scale, const Theme::Tokens &tokens,
                  const QSet<Id> &hidden, const Id &selected, bool fresh)
{
    auto bound = [&](Vec3 p) {
        const double v[] = {p.x, p.y, p.z};
        for (int k = 0; k < 3; ++k) {
            if (fresh) scene.low[k] = scene.high[k] = v[k];
            else { scene.low[k] = qMin(scene.low[k], v[k]); scene.high[k] = qMax(scene.high[k], v[k]); }
        }
        fresh = false;
    };
    auto segment = [&](Vec3 a, Vec3 b) {
        bound(a); bound(b);
        return std::array<float,6>{float(a.x), float(a.y), float(a.z), float(b.x), float(b.y), float(b.z)};
    };
    auto triangle = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 n, const QColor &color, float alpha, const Id &feature, int face) {
        if (dot(cross(b - a, c - a), n) < 0) std::swap(b, c);
        DesignTriangle t{};
        t.feature = feature;
        t.face = face;
        int i = 0;
        for (auto p : {a, b, c}) { bound(p); t.p[i][0] = float(p.x); t.p[i][1] = float(p.y); t.p[i++][2] = float(p.z); }
        t.n[0] = float(n.x); t.n[1] = float(n.y); t.n[2] = float(n.z);
        t.rgba[0] = float(color.redF()); t.rgba[1] = float(color.greenF()); t.rgba[2] = float(color.blueF()); t.rgba[3] = alpha;
        scene.triangles << t;
    };
    const auto &set = l.set;
    if (!hidden.contains(l.obstacleFeature) || !set.profiles.isEmpty()) {
        QString why;
        const auto section = sectionPolygon(set, l.container, 64, &why);
        const auto window = section ? windowRegion(set, *section) : QVector<QPointF>();
        for (int k = 0; k < set.count; ++k) {
            const auto feature=set.profiles.isEmpty()?l.obstacleFeature:set.profileFeatures[k];
            if(hidden.contains(feature))continue;
            const auto pieces=section?vaneRegion(set,*section,k):QVector<QVector<QPointF>>();
            const QColor color=feature==selected?tokens.selection:QColor("#ffb454");
            const Vec3 radial = vaneDirection(set, k);
            const Vec3 normal = vaneNormal(set, k);
            auto world = [&](QPointF p) { return (set.point + radial * p.x() + set.axis * p.y()) * scale; };
            // Convex pieces fan from their first corner; no piece outlines, so no internal radial lines.
            for (const auto &piece : pieces)
                for (int i = 1; i + 1 < piece.size(); ++i)
                    triangle(world(piece[0]), world(piece[i]), world(piece[i + 1]), normal, color, 0.4f, feature, k);
            for (int i = 0; i < window.size(); ++i)
                scene.windowLines << segment(world(window[i]), world(window[(i + 1) % window.size()]));
            if(!set.profiles.isEmpty()) {
                PlateObstacle plate;plate.pieces=set.profiles[k];
                for(const auto &edge:plateBoundary(plate))scene.windowLines << segment(world(edge.a),world(edge.b));
            }
        }
    }
    if (hidden.contains(l.bodyFeature))
        return;
    const auto &seed = l.seed;
    const QColor fluid = l.bodyFeature == selected ? tokens.selection : QColor("#4b9cdb");
    const QColor cap = l.bodyFeature == selected ? tokens.selection : QColor("#f5a524");
    QVector<Vec3> points;
    for (const auto &v : seed.mesh.vertices) points << v.p * scale;
    for (int i = 0; i < seed.mesh.triangles.size(); ++i) {
        const auto &t = seed.mesh.triangles[i];
        const Vec3 a = points[t.v[0]], b = points[t.v[1]], c = points[t.v[2]];
        // Seed triangles are counter-clockwise about the outward normal.
        const bool closed = seed.triangleCap.value(i);
        triangle(a, b, c, unit(cross(b - a, c - a)), closed ? cap : fluid, 0.55f, l.bodyFeature, closed ? -2 : -1);
    }
    // Seam edges carry an open crossing's seam constraints (D-207).
    QSet<QStringList> seams;
    for (const auto &s : l.constraints.seam) seams.insert(s);
    for (auto it = seed.edgeConstraints.cbegin(); it != seed.edgeConstraints.cend(); ++it)
        if (seams.contains(it.value()))
            scene.contactLines << segment(points[it.key().first], points[it.key().second]);
}
}
DesignScene tessellate(const QVector<Solid> &solids,const Theme::Tokens &tokens,const QSet<Id> &hidden,const Id &selected)
{
    DesignScene result;bool bounds=false;
    for(const auto &s:solids) {
        if(hidden.contains(s.feature)) continue;
        QColor color=s.role==Role::Obstacle?QColor("#ffb454"):s.role==Role::Wall?tokens.raised:s.role==Role::Ghost?tokens.mutedText:QColor("#4b9cdb");
        if(s.feature==selected) color=tokens.selection;
        const float alpha=s.role==Role::Obstacle?0.4f:s.role==Role::Liquid||s.role==Role::Gas?0.55f:s.role==Role::Ghost?0.2f:1.f;
        auto bound=[&](Vec3 p) {const double v[]={p.x,p.y,p.z};for(int k=0;k<3;++k){if(!bounds)result.low[k]=result.high[k]=v[k];else {result.low[k]=qMin(result.low[k],v[k]);result.high[k]=qMax(result.high[k],v[k]);}}bounds=true;};
        auto line=[&](Vec3 a,Vec3 b,int face) {bound(a);bound(b);std::array<float,6> l={float(a.x),float(a.y),float(a.z),float(b.x),float(b.y),float(b.z)};
            result.pickEdges.append({l,s.feature,face});
            if(s.role==Role::PinnedEdge)result.pinnedLines<<l;else result.lines<<l;};
        auto triangle=[&](const Face &f,Vec3 a,Vec3 b,Vec3 c) {
            Vec3 n=f.outward;
            if(f.surface.type==SurfaceType::Sphere)n=unit((a+b+c)*(1.0/3)-f.surface.point)*(f.outwardAway?1:-1);
            if(f.surface.type==SurfaceType::Cylinder){auto y=(a+b+c)*(1.0/3)-f.surface.point;n=unit(y-f.surface.axis*dot(y,f.surface.axis))*(f.outwardAway?1:-1);}
            if(f.surface.type==SurfaceType::Cone){auto y=(a+b+c)*(1.0/3)-f.surface.point;auto radial=y-f.surface.axis*dot(y,f.surface.axis);n=unit(radial-f.surface.axis*(norm(radial)*f.surface.k))*(f.outwardAway?1:-1);}
            if(f.surface.type==SurfaceType::Torus){auto y=(a+b+c)*(1.0/3)-f.surface.point;auto radial=unit(y-f.surface.axis*dot(y,f.surface.axis));n=unit(y-radial*f.surface.radius)*(f.outwardAway?1:-1);}
            if(f.surface.type==SurfaceType::Freeform||f.surface.type==SurfaceType::Prism)n=unit(cross(b-a,c-a))*(f.outwardAway?1:-1);
            if(f.surface.type==SurfaceType::Revolved)n=unit(cross(b-a,c-a))*(f.patchForward?1:-1);
            if(dot(cross(b-a,c-a),n)<0)std::swap(b,c);
            DesignTriangle t{};t.feature=s.feature;t.face=f.index;
            int i=0;for(auto p:{a,b,c}){bound(p);t.p[i][0]=float(p.x);t.p[i][1]=float(p.y);t.p[i++][2]=float(p.z);}
            t.n[0]=float(n.x);t.n[1]=float(n.y);t.n[2]=float(n.z);
            t.rgba[0]=float(color.redF());t.rgba[1]=float(color.greenF());t.rgba[2]=float(color.blueF());t.rgba[3]=alpha;
            result.triangles<<t;
        };
        for(const auto &f:s.faces) {
            for(const auto &l:f.loops) for(int i=0;i<l.points.size();++i)line(l.points[i],l.points[(i+1)%l.points.size()],f.index);
            if(s.role==Role::PinnedEdge) continue;
            const auto &surface=f.surface;
            if(!f.displayTriangles.isEmpty()) {
                for(const auto &t:f.displayTriangles)if(norm(cross(t[1]-t[0],t[2]-t[0]))>1e-24)triangle(f,t[0],t[1],t[2]);
            } else if(f.patch) {
                const int cols=qMin(128,qMax(8,f.patchCols)),rows=qMin(128,qMax(8,f.patchRows));
                // CC-2: a prism patch is linear along its extrusion. Reuse
                // each exact profile sample instead of inverting ellipse
                // arclength four times per axial cell on the GUI thread.
                QVector<Vec3> low,high;
                if(surface.type==SurfaceType::Prism)for(int i=0;i<=cols;++i){low<<f.patch(double(i)/cols,0);high<<f.patch(double(i)/cols,1);}
                auto point=[&](int i,int j){return low.isEmpty()?f.patch(double(i)/cols,double(j)/rows):low[i]+(high[i]-low[i])*(double(j)/rows);};
                for(int i=0;i<cols;++i)for(int j=0;j<rows;++j){auto a=point(i,j),b=point(i+1,j),c=point(i+1,j+1),d=point(i,j+1);if(norm(cross(b-a,c-a))>1e-24)triangle(f,a,b,c);if(norm(cross(c-a,d-a))>1e-24)triangle(f,a,c,d);}
            } else if(surface.type==SurfaceType::Plane) {
                if(f.loops.size()==1&&f.loops[0].points.size()==64&&f.loops[0].curveKind.value(0)==1) {
                    const auto &p=f.loops[0].points;const auto c=centre(f.loops[0]);
                    for(int i=0;i<64;++i)triangle(f,c,p[i],p[(i+1)%64]);
                } else {
                    auto fr=frame(surface.point,f.outward);std::vector<std::vector<std::array<double,2>>> polygon;QVector<Vec3> points;
                    for(const auto &l:f.loops){std::vector<std::array<double,2>> ring;for(auto p:l.points){ring.push_back({dot(p-fr.origin,fr.eu),dot(p-fr.origin,fr.ev)});points<<p;}polygon.push_back(ring);}
                    const auto indices=mapbox::earcut<uint32_t>(polygon);for(size_t i=0;i<indices.size();i+=3)triangle(f,points[indices[i]],points[indices[i+1]],points[indices[i+2]]);
                }
            } else if(surface.type==SurfaceType::Cylinder && f.loops.size()==2) {
                const auto &a=f.loops[0].points,&b=f.loops[1].points;
                for(int i=0;i<a.size();++i){const int j=(i+1)%a.size();triangle(f,a[i],a[j],b[j]);triangle(f,a[i],b[j],b[i]);}
            } else if(surface.type==SurfaceType::Sphere) {
                const auto fr=frame(surface.point,surface.axis);
                const double theta=f.loops.isEmpty()?M_PI:std::acos(qBound(-1.0,dot(centre(f.loops[0])-surface.point,surface.axis)/surface.radius,1.0));
                auto point=[&](int row,int col){const double t=theta*row/32,p=2*M_PI*col/64;return surface.point+(fr.n*std::cos(t)+(fr.eu*std::cos(p)+fr.ev*std::sin(p))*std::sin(t))*surface.radius;};
                for(int row=0;row<32;++row)for(int col=0;col<64;++col){auto a=point(row,col),b=point(row+1,col),c=point(row+1,col+1),d=point(row,col+1);
                    if(row!=31||theta<M_PI)triangle(f,a,b,c);
                    if(row>0)triangle(f,a,c,d);}
            }
        }
    }
    return result;
}
DesignScene tessellateDesign(const FluidDesign &d, const Theme::Tokens &tokens, const QSet<Id> &hidden,
                            const Id &selected, QStringList *diagnostics)
{
    auto ordinary = d;
    auto obstacles = d;
    ordinary.features.clear();
    obstacles.features.clear();
    for (const auto &f : d.features)
        (f.role == Role::Obstacle ? obstacles.features : ordinary.features).append(f);
    QStringList errors;
    auto solids = evaluate(ordinary, &errors);
    // D-207: a valid zero-vane layout draws its clipped vanes, windows and seam
    // seed in place of the Gas extrusion; an invalid one only reports why.
    std::optional<ZeroVaneLayout> zero;
    if (zeroVaneDesign(d)) {
        zero = zeroVaneLayout(d);
        if (!zero->errors.isEmpty()) {
            errors += zero->errors;
            zero.reset();
        } else {
            solids.erase(std::remove_if(solids.begin(), solids.end(), [&](const Solid &s) { return s.feature == zero->bodyFeature; }), solids.end());
        }
    }
    if (!obstacles.features.isEmpty()) {
        Evaluator evaluator(d);
        // lengthUnit=1 keeps the shared obstacle placement in SI, like evaluate().
        const auto fields = freeBodyConstraints(obstacles, {}, 1, [&](const QString &text) {
            QString why;
            const auto value = evaluator.value(text, &why);
            if (!value) errors.append(why);
            return value.value_or(NAN);
        });
        errors += fields.errors;
        for (int i = 0; i < fields.obstacles.size(); ++i) {
            const auto &plate = fields.obstacles[i];
            Solid solid;
            solid.feature = fields.obstacleFeatures[i];
            solid.role = Role::Obstacle;
            if (plate.ringOuter > 0) {
                Face face;
                face.feature = solid.feature;
                face.outward = plate.n;
                face.surface.type = SurfaceType::Plane;
                face.surface.point = plate.origin;
                face.surface.axis = plate.n;
                for (const double r : {plate.ringOuter, plate.ringOpening}) {
                    Loop loop;
                    for (int k = 0; k < 64; ++k) {
                        const double t = (r == plate.ringOuter ? 2 : -2) * std::acos(-1.0) * k / 64;
                        loop.points.append(plate.origin + plate.eu * (r * std::cos(t)) + plate.ev * (r * std::sin(t)));
                        loop.curveKind.append(1);
                    }
                    face.loops.append(loop);
                }
                solid.faces.append(face);
            }
            for (const auto &piece : plate.ringOuter > 0 ? QVector<QVector<QPointF>>() : plate.pieces) {
                Face face;
                face.feature = solid.feature;
                face.index = int(solid.faces.size());
                face.outward = plate.n;
                face.surface.type = SurfaceType::Plane;
                face.surface.point = plate.origin;
                face.surface.axis = plate.n;
                Loop loop;
                for (const auto &p : piece)
                    loop.points.append(plate.origin + plate.eu * p.x() + plate.ev * p.y());
                face.loops.append(loop);
                solid.faces.append(face);
            }
            solids.append(solid);
        }
    }
    auto scene = tessellate(solids, tokens, hidden, selected);
    // SE-FIT D1: a tank with its own baffle or gas start is see-through, or it would hide them.
    QSet<Id> clear;
    for (const auto &f : d.features)
        for (const QString key : {"baffle_of", "start_of"})
            if (!f.suppressed && !hidden.contains(f.id) && f.dims.contains(key))
                clear.insert(f.dims.value(key));
    for (const auto &f : d.features)   // SE-FIT D2: so is a closed planar cavity
        if (planarCavityWall(f))
            clear.insert(f.id);
    // FIX-183: and so is a closed tank while a fluid inside it is shown.
    const bool fluidShown = std::any_of(d.features.cbegin(), d.features.cend(), [&](const Feature &f) {
        return (f.role == Role::Gas || f.role == Role::Liquid) && !f.suppressed && !hidden.contains(f.id);
    });
    for (const auto &f : d.features)
        if (fluidShown && f.kind == FeatureKind::DomedTank && f.role == Role::Wall)
            clear.insert(f.id);
    // The Design viewport is dark in both themes, and the light theme's grey is lost
    // on it. The dark theme's grey also reads on the light Limit search preview.
    const QColor glass("#a3abb8");
    for (auto &t : scene.triangles)
        if (clear.contains(t.feature)) {
            if (t.feature != selected) {
                t.rgba[0] = float(glass.redF());
                t.rgba[1] = float(glass.greenF());
                t.rgba[2] = float(glass.blueF());
            }
            t.rgba[3] = 0.25f;
        }
    // D-259 Task 20: Cut and Intersect tools are no bodies; they show as
    // translucent ghosts in the operation's colour (Okabe-Ito vermillion for
    // Cut, bluish green for Intersect), pickable to edit them.
    for (const auto &f : ordinary.features) {
        if (f.suppressed || hidden.contains(f.id) || (f.operation != "cut" && f.operation != "intersect"))
            continue;
        auto alone = ordinary;
        for (auto &g : alone.features)
            if (g.id == f.id)
                g.operation = "new";
        QStringList ignored;
        for (const auto &s : evaluate(alone, &ignored)) {
            if (s.feature != f.id)
                continue;
            const auto ghost = tessellate({s}, tokens, hidden, selected);
            const QColor colour(f.operation == "cut" ? "#D55E00" : "#009E73");
            for (auto t : ghost.triangles) {
                t.rgba[0] = float(colour.redF());
                t.rgba[1] = float(colour.greenF());
                t.rgba[2] = float(colour.blueF());
                t.rgba[3] = 0.45f;
                scene.triangles << t;
            }
            scene.lines += ghost.lines;
        }
    }
    if (zero)
        addZeroVanes(scene, *zero, Evaluator(d).value(effectiveUnits(d.units).lengthScale, nullptr).value_or(1), tokens, hidden, selected,
                     scene.triangles.isEmpty() && scene.lines.isEmpty() && scene.pinnedLines.isEmpty());
    if (diagnostics) *diagnostics = errors;
    return scene;
}
}
