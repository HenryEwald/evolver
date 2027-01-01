#include "designchecks.h"
#include "fluidshape.h"
#include "constraintrole.h"
#include "freebody.h"
#include "units.h"
#include "vecmath.h"
#include "../authoring/generatedauthorids.h"
#include <QSet>
#include <algorithm>
namespace Fluid {
QString thetaExtremeMessage(const QString &wall){return "contact angle near 0 or 180 degrees on "+wall;}
QString noSupportMessage(const QString &liquid){return "liquid "+liquid+" has no support under gravity";}
QString referenceOnlyMessage(const FluidDesign &d){
    QStringList names;for(const auto &r:d.references)names<<r.name;
    return "This design has only imported references ("+names.join(", ")+"). A reference is drawn but never generated, so there is nothing to apply. "
           "Convert it first (DESIGN > INSERT > Convert body, or select faces and Convert face), then add a liquid that touches the new walls.";
}
namespace {
bool tube(const Feature &f){return isTube(f);}
bool body(const Feature &f){return f.role==Role::Liquid||f.role==Role::Gas;}
std::optional<PrismProfile> wallProfile(const FluidDesign &d,const Id &id,QString *why){Feature seed;seed.dims["host"]=id;return fluidShapeHost(d,seed,why);}
double maximumCurvature(const PrismProfile &p){
    if(p.shape==PrismProfile::Shape::Ellipse)return p.A/(p.B*p.B);
    if(p.shape!=PrismProfile::Shape::Sectors)return 1/p.r;
    double maximum=0;for(int k=0;k<256;++k){double c=prismCurvature(p,double(k)/256);if(std::isfinite(c))maximum=std::max(maximum,c);}return maximum;
}
double nearestEnd(const PrismProfile &p,double anchor){
    anchor-=std::floor(anchor);if(p.shape==PrismProfile::Shape::Ellipse)return anchor>0.25&&anchor<0.75?0.5:0;
    const double maximum=maximumCurvature(p);double best=0,distance=INFINITY;
    for(int k=0;k<256;++k){const double s=double(k)/256;if(prismCurvature(p,s)<0.99*maximum)continue;double delta=std::abs(s-anchor);delta=std::min(delta,1-delta);if(delta<distance){best=s;distance=delta;}}return best;
}
QVector<Vec3> points(const Solid &s){QVector<Vec3> p;for(const auto &f:s.faces){for(const auto &l:f.loops)p+=l.points;
        if(f.surface.type==SurfaceType::Sphere){const auto c=f.surface.point;double r=f.surface.radius;for(auto a:QVector<Vec3>{{1,0,0},{0,1,0},{0,0,1}}){p<<c+a*r<<c-a*r;}}}return p;}
// The samples of a liquid, and the outline of its spheres across a tube.
QVector<Vec3> across(const Solid &s,QVector<Vec3> p,const PrismProfile &wall){
    for(const auto &f:s.faces)if(f.surface.type==SurfaceType::Sphere)for(int k=0;k<72;++k){const double t=2*M_PI*k/72;p<<f.surface.point+(wall.eu*std::cos(t)+wall.ev*std::sin(t))*f.surface.radius;}
    return p;}
bool contact(const Solid &liquid,const Solid &wall,double tolerance){
    for(const auto &f:liquid.faces)if(!f.loops.isEmpty())for(const auto &w:wall.faces){bool on=true,any=false;for(const auto &l:f.loops)for(auto p:l.points){any=true;on&=onConstraintFace(p,w,tolerance);}if(any&&on)return true;}
    return false;
}
}
QVector<DesignCheck> designChecks(const FluidDesign &d){
    Authoring::ScopedScratchAuthorIds scratchIds;
    QVector<DesignCheck> checks;Evaluator e(d);const auto units=effectiveUnits(d.units);
    auto add=[&](DesignCheck::Severity severity,QString code,QString message,Id feature,QString fix={},QString label={}){checks.append({severity,code,message,feature,fix,label});};
    QMap<Id,PrismProfile> hosts;QSet<Id> invalid;int shapes=0;bool exact=false,symmetry=false,gravity=d.gravity.enabled;
    QMap<Id,ShapeMesh> meshes;
    auto meshFor=[&](const Feature &f)->const ShapeMesh &{if(!meshes.contains(f.id)){auto unlimited=d;for(auto &wall:unlimited.features)if(wall.id==f.dims.value("host")&&f.dims.value("shape")!="solid")wall.dims["extent"]="infinite";
            const double h=e.length(f.meshLength.isEmpty()?d.mesh.targetLength:f.meshLength,nullptr).value_or(0);meshes.insert(f.id,fluidShapeMesh(unlimited,f,e,h));}return meshes[f.id];};
    if(!d.acceleration.model.isEmpty()&&d.acceleration.model!="uniform"&&d.acceleration.model!="both")gravity=false;
    const double g=units.system=="dimensionless"&&!d.gravity.bond.isEmpty()?std::abs(e.value(d.gravity.bond,nullptr).value_or(0)):e.value(d.gravity.magnitude,nullptr).value_or(0);gravity&=g>0;
    for(const auto &f:d.features)if(!f.suppressed){
        exact|=f.role==Role::Wall&&f.kind==FeatureKind::Extrude&&!tube(f)&&(f.wallSurface=="auto"||f.wallSurface=="exact");
        symmetry|=f.role==Role::Constraint&&f.dims.value("symmetry_plane")=="true";
        // D-270: a curved tank wall without gap energy lets a contact line bunch.
        if(f.role==Role::Wall&&!f.convex&&(f.kind==FeatureKind::CylinderTank||f.kind==FeatureKind::DomedTank))
            add(DesignCheck::Warning,"convex_off","Contact edges can cut across the curved tank wall; turn on CONVEX gap energy in Properties.",f.id);
        if(!tube(f))continue;
        QString why;const auto host=wallProfile(d,f.id,&why);
        if(!host){invalid.insert(f.id);if(why.contains("star-shaped")||why.contains("too concave"))add(DesignCheck::Error,"profile_not_star","Profile too concave for a level-set wall.",f.id);continue;}hosts.insert(f.id,*host);
        if(host->infinite)add(DesignCheck::Info,"axial_drift","Liquid can slide along the wall; the axial mode is pinned for stability.",f.id);
        if(!host->sharpCorners.isEmpty())
            add(DesignCheck::Warning,"sharp_corner","If a Drop, Blob or Bridge will reach a sharp corner, start it there with Place fluid > Placement. A contact line growing across a corner can give an incorrect shape.",f.id,"fillet_corners","Fillet corners");
        bool coarse=e.length(d.mesh.targetLength,nullptr).value_or(0)>0.25*host->inradius;
        for(const auto &seed:d.features)if(!seed.suppressed&&seed.kind==FeatureKind::FluidShape&&seed.dims.value("host")==f.id&&!seed.meshLength.isEmpty())coarse|=e.length(seed.meshLength,nullptr).value_or(0)>0.25*host->inradius;
        if(coarse)add(DesignCheck::Warning,"mesh_coarse","Mesh too coarse for this channel.",f.id,"mesh_length","Use a finer mesh");
        if(e.value(f.dims.value("gap_constant","1"),nullptr)==std::optional<double>(0))add(DesignCheck::Warning,"gap_off","Contact edges can cut across the curved wall; turn on the gap energy.",f.id,"gap_on","Turn on gap energy");
    }
    for(const auto &a:d.angles){const auto wall=d.feature(a.wall);if(!wall||wall->suppressed)continue;const auto theta=e.value(a.degrees,nullptr);if(!theta)continue;
        if(*theta<10||*theta>170)add(DesignCheck::Warning,"theta_extreme",thetaExtremeMessage(wall->name),wall->id);
        if(tube(*wall)&&*theta>=90)add(DesignCheck::Info,"theta_unvalidated","Nonwetting liquids in channels are outside the validated range.",wall->id);
    }
    for(const auto &f:d.features)if(!f.suppressed&&f.kind==FeatureKind::FluidShape&&body(f)){
        ++shapes;
        if(f.dims.value("shape")=="solid"){
            const auto &mesh=meshFor(f);
            if(!mesh.errors.isEmpty()){
                invalid.insert(f.id);
                add(DesignCheck::Error,"solid_seed",mesh.errors.join("; "),f.id);
            }
            continue;
        }
        const auto wall=d.feature(f.dims.value("host"));if(!wall||wall->suppressed||!tube(*wall)){invalid.insert(f.id);add(DesignCheck::Error,"host_missing","Choose the wall this fluid sits in",f.id,"pick_host","Pick a host wall");continue;}
        if(!hosts.contains(wall->id)){invalid.insert(f.id);continue;}const auto &p=hosts[wall->id];const double tolerance=p.inradius*1e-10;
        const auto shape=f.dims.value("shape","plug");
        const auto volume=e.value(f.dims.value("volume"),nullptr);const double v=volume?toSI(Quantity::Volume,units.length,*volume):0;
        const double radius=shape=="blob"?e.length(f.dims.value("radius"),nullptr).value_or(0):shape=="drop"&&v>0?std::cbrt(3*v/(2*M_PI)):0;
        const double anchor=e.length(f.dims.value("anchor_w","0"),nullptr).value_or(0),fraction=e.value(f.dims.value("anchor_s","0"),nullptr).value_or(0);auto centre=prismPoint(p,fraction,anchor);
        if(shape=="blob"){const auto text=f.dims.value("centre","0,0,0");QStringList coordinates;int begin=0,depth=0;for(int k=0;k<text.size();++k){if(text[k]=='(')++depth;else if(text[k]==')')--depth;else if(text[k]==','&&!depth){coordinates<<text.mid(begin,k-begin);begin=k+1;}}coordinates<<text.mid(begin);
            if(!depth&&coordinates.size()==3){const auto x=e.length(coordinates[0],nullptr),y=e.length(coordinates[1],nullptr),z=e.length(coordinates[2],nullptr);if(x&&y&&z)centre={*x,*y,*z};}}
        if(prismValue(p,centre)<-tolerance){invalid.insert(f.id);add(DesignCheck::Error,"seed_outside","Starting shape is outside the wall",f.id,"move_anchor","Move anchor onto the wall");}
        if(shape=="drop"&&radius>p.inradius){invalid.insert(f.id);add(DesignCheck::Error,"seed_too_big","Too big for a drop here.",f.id,"shape_plug","Change shape to Plug");}
        if(!p.infinite&&!invalid.contains(f.id)){const double w=dot(centre-p.c,p.a),half=(shape=="plug"&&v>0)?v/(2*prismArea(p)):radius;const double reference=std::sqrt(prismArea(p)/M_PI);double low=w-half,high=w+half;
            if(shape=="sleeve"||shape=="bridge"||(shape=="drop"&&(w-p.w0<2*reference+p.inradius||p.w1-w<2*reference+p.inradius))){const auto &mesh=meshFor(f);if(mesh.errors.isEmpty()&&!mesh.mesh.vertices.isEmpty()){low=INFINITY;high=-INFINITY;for(const auto &vertex:mesh.mesh.vertices){const double at=dot(vertex.p-p.c,p.a);low=std::min(low,at);high=std::max(high,at);}}}
            if(low-p.w0<2*reference||p.w1-high<2*reference)add(DesignCheck::Warning,"open_end","Liquid can run out of the open end.",wall->id,"tube_infinite","Make the wall infinite");}
        if(shape=="drop"&&!invalid.contains(f.id)&&prismCurvature(p,fraction)<0.99*maximumCurvature(p))add(DesignCheck::Info,"seed_drifts","A wetting liquid drifts toward the tightest curve; this start may move.",f.id,"move_anchor_end","Move anchor to the nearest end");
        if(std::none_of(d.angles.cbegin(),d.angles.cend(),[&](const ContactAngle &a){return a.wall==wall->id&&a.fluid==f.fluid;}))add(DesignCheck::Info,"theta_unvalidated","Nonwetting liquids in channels are outside the validated range.",wall->id);
    }
    if(shapes>1&&invalid.isEmpty()){QStringList errors;for(const auto &pair:fluidShapeOverlaps(d,&errors))add(DesignCheck::Error,"shapes_overlap","Only one starting shape can solve at a time",pair.first,"suppress_older","Suppress the older shape");}
    // D-259: a Patch is one face; it can be a wall, constraint, pinned edge or boundary curve, and its stored surface and loops must agree.
    for(const auto &f:d.features)if(!f.suppressed&&f.kind==FeatureKind::Patch){
        if(f.role!=Role::Wall&&f.role!=Role::Constraint&&f.role!=Role::PinnedEdge&&f.role!=Role::BoundaryCurve){add(DesignCheck::Error,"patch_role","A face can be a wall, constraint, pinned edge or boundary curve.",f.id,"patch_wall","Make it a wall");continue;}
        auto single=d;single.features.removeIf([&](const Feature &x){return x.id!=f.id;});single.features[0].role=Role::Wall;QStringList why;evaluate(single,&why);
        why.removeIf([&](const QString &m){return !m.startsWith(f.name+": ");});   // design-wide parameter diagnostics are not this face's
        if(!why.isEmpty())add(DesignCheck::Error,"patch_invalid",why.join("; "),f.id);}
    // D-259: an imported part is drawn only; nothing of it is generated until it is converted.
    for(const auto &r:d.references){
        if(r.hidden)continue;   // a hidden reference was set aside on purpose
        const bool used=std::any_of(d.features.cbegin(),d.features.cend(),[&](const Feature &f){return f.link.reference==r.id;})||
                        std::any_of(d.sketches.cbegin(),d.sketches.cend(),[&](const Sketch &s){return s.source.reference==r.id;});
        if(!used)add(DesignCheck::Warning,"reference_only","Imported part "+r.name+" is a reference only: it is drawn but never generated, so Apply and Evolve do not see it. "
                     "Convert it with INSERT > Convert body or Convert face, then place a liquid against the new walls.",r.id);
    }
    // FIX-481: a Tube wall can also miss a liquid that does not start on it.
    const bool missed=!hosts.isEmpty()&&std::any_of(d.features.cbegin(),d.features.cend(),[&](const Feature &f){return !f.suppressed&&body(f)&&(f.kind!=FeatureKind::FluidShape||!hosts.contains(f.dims.value("host")));});
    if(!exact&&!gravity&&!symmetry&&!missed)return checks;
    auto geometry=d;geometry.features.removeIf([](const Feature &f){return f.role==Role::Obstacle;});QStringList errors;const auto solids=evaluate(geometry,&errors);
    if(!errors.isEmpty())return checks;
    QSet<Id> supported;bool contained=false,pinned=false,unsupportedWall=false;for(const auto &f:d.features)if(!f.suppressed){pinned|=f.role==Role::PinnedEdge;contained|=f.role==Role::Wall&&(f.kind==FeatureKind::DomedTank||f.kind==FeatureKind::BoxTank||f.kind==FeatureKind::CylinderTank||planarCavityWall(f)||(f.kind==FeatureKind::Revolve&&!f.profileOpen&&e.value(f.revolveDegrees,nullptr)==std::optional<double>(360)));}
    for(const auto &solid:solids)if(solid.role==Role::Wall)for(const auto &face:solid.faces)unsupportedWall|=face.surface.type==SurfaceType::Freeform;
    for(const auto &liquid:solids)if(liquid.role==Role::Liquid||liquid.role==Role::Gas){const auto feature=d.feature(liquid.feature);const auto h=e.length(feature->meshLength.isEmpty()?d.mesh.targetLength:feature->meshLength,nullptr).value_or(0);auto sample=points(liquid);
        if(feature->kind==FeatureKind::FluidShape){const auto &mesh=meshFor(*feature);for(const auto &v:mesh.mesh.vertices)sample<<v.p;}
        for(const auto &wall:solids)if(wall.role==Role::Wall){const auto wf=d.feature(wall.feature);const double tolerance=std::max(h,1e-12)*1e-8;const bool touches=contact(liquid,wall,tolerance);if(touches)supported.insert(liquid.feature);
            const QString outside="The surface can pass through this wall. The liquid does not start inside it, so a Tube wall cannot hold it: move the liquid inside or onto the wall.";
            if(tube(*wf)){
                // The generator gives this wall to a liquid that starts inside it (prismHolds).
                if(touches||!hosts.contains(wf->id)||(feature->kind==FeatureKind::FluidShape&&feature->dims.value("host")==wf->id))continue;
                const auto &p=hosts[wf->id];const auto outline=across(liquid,sample,p);if(prismHolds(p,outline))continue;
                double low=INFINITY,high=-INFINITY,first=INFINITY,last=-INFINITY;
                for(const auto &x:outline){const double at=prismValue(p,x),w=dot(x-p.c,p.a);low=std::min(low,at);high=std::max(high,at);first=std::min(first,w);last=std::max(last,w);}
                if(low<=2*h&&high>=-2*h&&(p.infinite||(last>=p.w0-2*h&&first<=p.w1+2*h)))add(DesignCheck::Warning,"guard_missing",outside,wf->id);
                continue;
            }
            if(wf->kind!=FeatureKind::Extrude||(wf->wallSurface!="auto"&&wf->wallSurface!="exact"))continue;
            if(std::any_of(wall.faces.cbegin(),wall.faces.cend(),[](const Face &f){return f.surface.type==SurfaceType::Freeform;}))continue;
            bool seam=false;for(const auto &face:liquid.faces){QSet<int> interiors;for(const auto &loop:face.loops)for(auto p:loop.points){int count=0,index=-1;for(int k=0;k<wall.faces.size();++k)if(onConstraintFace(p,wall.faces[k],tolerance)){++count;index=k;}if(count==1)interiors.insert(index);}seam|=interiors.size()>1;}
            if(seam)add(DesignCheck::Error,"contact_seam","Contact line would cross from face to face.",wall.feature,"make_tube","Make it a Tube wall");
            bool near=false;if(!touches&&!seam)for(auto p:sample)for(const auto &face:wall.faces)near|=onConstraintFace(p,face,2*h);
            // Cardinal sphere samples alone miss a close oblique plane.
            // Probe the actual closest normal in the wall's placed frame.
            if(!touches&&!seam)for(const auto &free:liquid.faces)if(free.surface.type==SurfaceType::Sphere)for(const auto &face:wall.faces){const auto centre=free.surface.point;Vec3 normal;double distance=0;
                if(face.surface.type==SurfaceType::Plane){normal=unit(face.outward);distance=dot(centre-face.surface.point,normal);}
                else if(face.surface.type==SurfaceType::Cylinder){const auto axis=unit(face.surface.axis),q=centre-face.surface.point,radial=q-axis*dot(q,axis);normal=unit(radial);distance=norm(radial)-face.surface.radius;}
                else continue;
                if(norm(normal)>0)near|=onConstraintFace(centre-normal*((distance>=0?1:-1)*free.surface.radius),face,2*h);
            }
            if(near){
                auto tubed=d;for(auto &f:tubed.features)if(f.id==wall.feature)f.dims["tube"]="inside";
                const auto p=wallProfile(tubed,wall.feature,nullptr);
                if(p&&!prismHolds(*p,across(liquid,sample,*p)))add(DesignCheck::Warning,"guard_missing",outside,wall.feature);
                else add(DesignCheck::Warning,"guard_missing","The surface can pass through this wall.",wall.feature,"make_tube","Make it a Tube wall");
            }
        }
        for(const auto &plane:solids)if(plane.role==Role::Constraint&&d.feature(plane.feature)->dims.value("symmetry_plane")=="true")for(const auto &face:plane.faces)if(face.surface.type==SurfaceType::Plane){double low=INFINITY,high=-INFINITY;for(auto p:sample){const double distance=dot(p-face.surface.point,unit(face.outward));low=std::min(low,distance);high=std::max(high,distance);}if(low<=h*1e-8&&high>=-h*1e-8)add(DesignCheck::Info,"symmetry_hidden_modes","Half models can hide unstable modes.",plane.feature);}
    }
    // Only diagnose unambiguous unsupported models here. The existing exact
    // contact/support graph in generation still diagnoses isolated bodies.
    if(gravity&&!unsupportedWall&&!contained&&!pinned&&supported.isEmpty())for(const auto &f:d.features)if(!f.suppressed&&body(f)){
        if(!d.fluid(f.fluid)||!d.ambient())continue; // Keep the existing missing-fluid diagnostic first.
        bool shapeContact=false;if(f.kind==FeatureKind::FluidShape&&!invalid.contains(f.id))shapeContact=!meshFor(f).loops.isEmpty();
        if(!shapeContact)add(DesignCheck::Error,"no_support",noSupportMessage(f.name),f.id);
    }
    return checks;
}
std::optional<FluidDesign> applyCheckFix(const FluidDesign &d,const DesignCheck &check){
    // Revalidate the code, feature and fix before touching a possibly stale row.
    const auto live=designChecks(d);if(std::none_of(live.cbegin(),live.cend(),[&](const DesignCheck &c){return c.code==check.code&&c.feature==check.feature&&c.fix==check.fix;}))return {};
    auto after=d;auto feature=std::find_if(after.features.begin(),after.features.end(),[&](const Feature &f){return f.id==check.feature;});if(feature==after.features.end())return {};
    if(check.fix=="tube_infinite")feature->dims["extent"]="infinite";
    else if(check.fix=="shape_plug")feature->dims["shape"]="plug";
    else if(check.fix=="suppress_older")feature->suppressed=true;
    else if(check.fix=="patch_wall"){if(feature->kind!=FeatureKind::Patch)return {};feature->role=Role::Wall;}
    else if(check.fix=="gap_on")feature->dims["gap_constant"]="1";
    else if(check.fix=="make_tube"){if(feature->kind!=FeatureKind::Extrude||feature->role!=Role::Wall)return {};feature->dims["tube"]="inside";if(!wallProfile(after,feature->id,nullptr))return {};}
    else if(check.fix=="mesh_length"){const auto host=wallProfile(d,feature->id,nullptr);if(!host)return {};const auto length=QString::number(fromSI(Quantity::Length,effectiveUnits(d.units).length,0.1*host->inradius),'g',17);after.mesh.targetLength=length;
        for(auto &f:after.features)if(!f.suppressed&&f.kind==FeatureKind::FluidShape&&f.dims.value("host")==feature->id&&!f.meshLength.isEmpty())f.meshLength=length;
    }
    else if(check.fix=="move_anchor_end"){const auto host=wallProfile(d,feature->dims.value("host"),nullptr);if(!host)return {};Evaluator e(d);feature->dims["anchor_s"]=QString::number(nearestEnd(*host,e.value(feature->dims.value("anchor_s","0"),nullptr).value_or(0)),'g',17);}
    // These fixes require an interactive picker or sketch tool. The UI owns
    // move_anchor, pick_host and fillet_corners; there is no speculative edit.
    else return {};
    if(after.sameDocument(d))return {};
    return after;
}
}
