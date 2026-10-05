#include "generator.h"
#include "geometry.h"
#include "mesher.h"
#include "evaluator.h"
#include "vecmath.h"
#include "../actions.h"
#include <QRegularExpression>
namespace Fluid {
namespace {
QString num(double v){return QString::number(v,'g',17);}
QString name(QString s){s.replace(QRegularExpression("[^A-Za-z_0-9]"),"_");if(s.isEmpty()||s[0].isDigit())s.prepend("f_");return s;}
bool inside(Vec3 p,const Face &wall,double tolerance) {
    const auto fr=frame(wall.surface.point,wall.outward);const double x=dot(p-fr.origin,fr.eu),y=dot(p-fr.origin,fr.ev);
    bool contained=false;
    for(const auto &loop:wall.loops){bool in=false;
        for(int i=0,j=int(loop.points.size())-1;i<loop.points.size();j=i++){
            const auto a=loop.points[i]-fr.origin,b=loop.points[j]-fr.origin;
            const double ax=dot(a,fr.eu),ay=dot(a,fr.ev),bx=dot(b,fr.eu),by=dot(b,fr.ev);
            const Vec3 delta=loop.points[j]-loop.points[i],r=p-loop.points[i];const double t=dot(r,delta)/dot(delta,delta);
            if(t>=0&&t<=1&&norm(r-delta*t)<=tolerance)return true;
            if((ay>y)!=(by>y)&&x<(bx-ax)*(y-ay)/(by-ay)+ax)in=!in;
        }
        contained^=in;
    }
    return contained;
}
struct Contact {int face;const Feature *wall;Face wallFace;Id constraint,guard;QVector<Id> instances;QString theta;PlaneFrame frame;};
QVector<QString> gravityField(const PlaneFrame &f) {
    // D-144: direction parameters belong in the integrand, not in numeric
    // coefficients fixed by the initial design evaluation.
    const Poly u=Poly::var(5,0),v=Poly::var(5,1),gx=Poly::var(5,2),gy=Poly::var(5,3),gz=Poly::var(5,4);
    auto coord=[&](double o,double eu,double ev){return Poly::constant(5,o)+u*eu+v*ev;};
    const auto gdotx=gx*coord(f.origin.x,f.eu.x,f.ev.x)+gy*coord(f.origin.y,f.eu.y,f.ev.y)+gz*coord(f.origin.z,f.eu.z,f.ev.z);
    const auto P=(gdotx*gdotx*(gx*f.n.x+gy*f.n.y+gz*f.n.z)*(-0.5)).integrate(0);
    const auto x=Poly::var(6,0),y=Poly::var(6,1),z=Poly::var(6,2);
    auto local=[&](Vec3 e){return x*e.x+y*e.y+z*e.z-Poly::constant(6,dot(e,f.origin));};
    const auto global=P.compose({local(f.eu),local(f.ev),Poly::var(6,3),Poly::var(6,4),Poly::var(6,5)});
    const QStringList names{"x","y","z","gx","gy","gz"};
    return {(global*f.ev.x).text(names),(global*f.ev.y).text(names),(global*f.ev.z).text(names)};
}
}
GeneratedStudy generate(const FluidDesign &d,const GenerateOptions &options) {
    GeneratedStudy out;out.model=Authoring::ModelDocument::linearSoapFilm();out.program=Authoring::ProgramDocument::empty();
    out.provenance="// evolver-fluid-design "+d.id+" sha256 "+d.sha256Hex();
    Evaluator evaluator(d);out.errors=evaluator.diagnostics();
    auto value=[&](const QString &s){QString why;auto v=evaluator.value(s,&why);if(!v)out.errors.append(why);return v.value_or(NAN);};
    auto length=[&](const QString &s){QString why;auto v=evaluator.length(s,&why);if(!v)out.errors.append(why);return v.value_or(NAN);};
    QStringList geometryErrors;const auto solids=evaluate(d,&geometryErrors);out.errors+=geometryErrors;
    const Solid *liquid=nullptr;const Feature *feature=nullptr;
    for(const auto &s:solids) {
        if(s.role==Role::Liquid||s.role==Role::Gas){if(liquid)out.errors.append("multiple fluids arrive in FM4");else {liquid=&s;feature=d.feature(s.feature);}}
        if(s.role==Role::PinnedEdge)out.errors.append("pinned edges arrive in FM3");
        if(s.role==Role::Wall){const auto f=d.feature(s.feature);
            // Curved wall primitives require the revolution fields in FM3.
            if(f->kind==FeatureKind::Sphere)out.errors.append("sphere walls arrive in FM3");
            if(f->kind==FeatureKind::Cylinder||f->kind==FeatureKind::Rod)out.errors.append("cylinder walls arrive in FM3");
            if(f->kind==FeatureKind::CylinderTank)out.errors.append("cylinder walls arrive in FM3");
            if(f->kind==FeatureKind::BoxTank)out.errors.append("containers arrive in FM4");
            if(f->kind==FeatureKind::Ring)out.errors.append("ring walls arrive in FM3");
        }
    }
    if(!liquid)out.errors.append("no liquid to generate");
    const auto ambient=d.ambient();const auto fluid=feature?d.fluid(feature->fluid):nullptr;
    if(!ambient||!fluid)out.errors.append("liquid and ambient fluids must be defined");
    if(feature&&feature->role==Role::Gas&&feature->gasModel!="fixed_volume")out.errors.append("ideal gas arrives in FM4");
    if(d.mesh.order!="linear")out.errors.append("higher-order meshes arrive in FM3");
    if(!out.errors.isEmpty())return out;
    const double sigma=toSI(Quantity::Tension,d.units.tension,value(fluid->tension));
    const double rho=toSI(Quantity::Density,d.units.density,value(fluid->density)),rhoA=toSI(Quantity::Density,d.units.density,value(ambient->density));
    const double gravity=value(d.gravity.magnitude);
    Vec3 g{value(d.gravity.direction.x),value(d.gravity.direction.y),value(d.gravity.direction.z)};
    if(!(sigma>0)||!(liquid->volume>0)||rho<0||rhoA<0||gravity<0||norm(g)==0||!std::isfinite(norm(g)))out.errors.append("invalid tension, density, volume or gravity");
    if(!out.errors.isEmpty())return out;
    g=unit(g);out.scales=Fluid::scales(sigma,rho,rhoA,gravity,d.gravity.enabled,liquid->volume);
    if(!(out.scales.L0>0)||!std::isfinite(out.scales.L0)){out.errors.append("invalid model scales");return out;}
    const QString fluidName=name(fluid->name),tension="tension_"+fluidName,bondName="bond_"+fluidName;
    auto parameter=[&](QString n,QString v){Authoring::Parameter p;p.authorId=Authoring::newAuthorId();p.name=n;p.value=v;out.model.parameters.append(p);};
    for(const auto &p:d.parameters)if(p.runtime)parameter(p.name,num(value(p.expression)));
    parameter(tension,"1");parameter(bondName,num(d.gravity.enabled?bond(rho-rhoA,gravity,out.scales.L0,sigma):0));
    parameter("gx",num(g.x));parameter("gy",num(g.y));parameter("gz",num(g.z));
    double size=std::cbrt(liquid->volume);const double tolerance=1e-9*size;QVector<Contact> contacts;
    for(int fi=0;fi<liquid->faces.size();++fi) {
        const auto &face=liquid->faces[fi];
        for(const auto &wall:solids)if(wall.role==Role::Wall)for(const auto &wf:wall.faces) {
            if(face.surface.type!=SurfaceType::Plane||wf.surface.type!=SurfaceType::Plane)continue;
            if(dot(face.outward,wf.outward)>-1+1e-9||std::fabs(dot(face.surface.point-wf.surface.point,wf.outward))>tolerance)continue;
            bool contained=true;for(const auto &loop:face.loops)for(auto p:loop.points)contained&=inside(p,wf,tolerance);
            if(!contained)continue;
            if(std::any_of(contacts.cbegin(),contacts.cend(),[&](const Contact &c){return c.face==fi;})){out.errors.append("ambiguous coincident walls on face "+QString::number(fi));continue;}
            const auto wallFeature=d.feature(wall.feature);QString thetaExpr="90";for(const auto &a:d.angles)if(a.fluid==fluid->id&&a.wall==wall.feature)thetaExpr=a.degrees;
            const double theta=value(thetaExpr);if(!(theta>0&&theta<180)){out.errors.append("contact angle must be strictly between 0 and 180 degrees");continue;}
            if(theta<10||theta>170)out.warnings.append("contact angle near 0 or 180 degrees on "+wallFeature->name);
            Contact c;c.face=fi;c.wall=wallFeature;c.wallFace=wf;c.theta="theta_"+fluidName+"_"+name(wallFeature->name);
            if(std::any_of(contacts.cbegin(),contacts.cend(),[&](const Contact &other){return other.theta==c.theta;}))c.theta+="_"+QString::number(wf.index);
            parameter(c.theta,num(theta));c.frame=frame(face.surface.point*(1/out.scales.L0),face.outward);
            Authoring::Constraint contact;contact.authorId=Authoring::newAuthorId();contact.sourceLabel=QString::number(2*contacts.size()+1);
            contact.formula=num(wf.outward.x)+"*x+"+num(wf.outward.y)+"*y+"+num(wf.outward.z)+"*z="+num(dot(wf.outward,c.frame.origin));
            if(!options.closeWettedFaces){const auto field=planeField(Density::Content,c.frame,g);for(int j=0;j<3;++j)contact.integrands.content.append("-("+field.c[j]+")");}
            c.constraint=contact.authorId;out.model.constraints.append(contact);
            Authoring::Constraint guard=contact;guard.authorId=Authoring::newAuthorId();guard.sourceLabel=QString::number(2*contacts.size()+2);guard.nonnegative=true;guard.integrands={};c.guard=guard.authorId;out.model.constraints.append(guard);
            out.wallConstraintName[wall.feature+"/"+QString::number(wf.index)]=contact.sourceLabel;contacts.append(c);
        }
    }
    // A contact constraint supplies support through adhesion, including the
    // pendant G<0 mound gate; an isolated liquid has no such support.
    if(d.gravity.enabled&&gravity>0&&contacts.isEmpty())out.errors.append("liquid "+feature->name+" has no support under gravity");
    if(contacts.size()>1) {
        for(int i=0;i<contacts.size();++i)for(int j=0;j<i;++j)if(std::fabs(dot(contacts[i].frame.n,contacts[j].frame.n))<1-1e-9)out.errors.append("contact lines crossing wall-wall corners arrive in FM3");
    }
    if(!out.errors.isEmpty())return out;
    QVector<int> faces;for(int i=0;i<liquid->faces.size();++i)if(options.closeWettedFaces||std::none_of(contacts.cbegin(),contacts.cend(),[&](const Contact &c){return c.face==i;}))faces.append(i);
    QString meshText=feature->meshLength.isEmpty()?d.mesh.targetLength:feature->meshLength;MeshDiagnostics md;const auto mesh=meshFaces(*liquid,faces,length(meshText),&md);out.errors+=md.errors;out.warnings+=md.warnings;
    if(!out.errors.isEmpty())return out;
    out.model.settings.symmetricContent=true;out.model.settings.gravityConstant="0";
    // Exact for cubic edge fields and quadratic facet gravity in FM1.
    out.model.settings.integralOrder1D="3";out.model.settings.integralOrder2D="2";
    auto instance=[&](QString n,QString method,QString modulus,QVector<QString> integrand,QString role="energy")->Id {
        Authoring::MethodInstance i;i.authorId=Authoring::newAuthorId();i.name=n+"_instance";i.method=method;i.modulus="1";
        for(const auto &component:integrand)i.vectorIntegrand.append(modulus=="1"?component:"("+modulus+")*("+component+")");
        out.model.methodInstances.append(i);
        Authoring::Quantity q;q.authorId=Authoring::newAuthorId();q.name=n;q.role=role;Authoring::QuantityMethod qm;qm.inlineInstance=false;qm.reference=i.authorId;q.methods={qm};out.model.quantities.append(q);return i.authorId;
    };
    const QString gx="(gx*x+gy*y+gz*z)^2/2";
    const Id grav=instance("gravity_"+fluidName,"facet_vector_integral",bondName,{"-"+gx+"*gx","-"+gx+"*gy","-"+gx+"*gz"});
    // D-144: implicit facet density is also a load-time scalar. Preserve
    // its nominal value 1 and add the runtime change through a named energy.
    const Id tensionUpdate=instance("tension_update_"+fluidName,"facet_scalar_integral","1",{});
    out.model.methodInstances.last().scalarIntegrand=tension+"-1";
    for(auto &c:contacts)if(!options.closeWettedFaces) {
        const QString suffix=fluidName+"_"+name(c.wall->name)+"_"+QString::number(c.wallFace.index);
        const auto wet=planeField(Density::Wetting,c.frame,g);const auto correction=gravityField(c.frame);
        c.instances={instance("wetting_"+suffix,"edge_vector_integral","-"+tension+"*cos("+c.theta+"*pi/180)",{wet.c[0],wet.c[1],wet.c[2]}),
          instance("gravity_wall_"+suffix,"edge_vector_integral",bondName,correction),
          instance("wetted_area_"+suffix,"edge_vector_integral","1",{wet.c[0],wet.c[1],wet.c[2]},"info_only"),
          instance("contact_length_"+suffix,"edge_length","1",{},"info_only")};
    }
    auto on=[&](int v,const Contact &c){return std::fabs(dot(mesh.vertices[v].p-liquid->faces[c.face].surface.point,c.frame.n))<=tolerance;};
    for(int i=0;i<mesh.vertices.size();++i){auto p=mesh.vertices[i].p*(1/out.scales.L0);Authoring::Vertex v;v.authorId=Authoring::newAuthorId();v.sourceLabel=QString::number(i+1);v.coordinates={num(p.x),num(p.y),num(p.z)};
        for(const auto &c:contacts)v.properties.constraints.append(on(i,c)?c.constraint:c.guard);
        out.model.vertices.append(v);
    }
    using Key=QPair<int,int>;QMap<Key,int> edges;QMap<Key,QVector<int>> adjacent;
    for(const auto &t:mesh.triangles)for(int j=0;j<3;++j){const int a=t.v[j],b=t.v[(j+1)%3];const auto key=qMakePair(qMin(a,b),qMax(a,b));adjacent[key].append(t.face);}
    for(const auto &t:mesh.triangles) {
        Authoring::Facet f;f.authorId=Authoring::newAuthorId();f.sourceLabel=QString::number(out.model.facets.size()+1);f.properties.quantities={grav,tensionUpdate};f.properties.density=tension;
        for(const auto &c:contacts){if(options.closeWettedFaces&&t.face==c.face){f.properties.density="-"+tension+"*cos("+c.theta+"*pi/180)";f.properties.quantities.removeAll(tensionUpdate);}else f.properties.constraints.append(c.guard);}
        for(int j=0;j<3;++j){int a=t.v[j],b=t.v[(j+1)%3];const Key key=qMakePair(qMin(a,b),qMax(a,b));
            if(!edges.contains(key)){Authoring::Edge edge;edge.authorId=Authoring::newAuthorId();edge.sourceLabel=QString::number(out.model.edges.size()+1);
                for(const auto &c:contacts) {
                    const bool contact=on(a,c)&&on(b,c);edge.properties.constraints.append(contact?c.constraint:c.guard);
                    if(contact&&!options.closeWettedFaces&&adjacent[key].size()==1){std::swap(a,b);edge.properties.quantities+=c.instances;}
                }
                edge.tail=out.model.vertices[a].authorId;edge.head=out.model.vertices[b].authorId;edges[key]=int(out.model.edges.size());out.model.edges.append(edge);
            }
            const auto &edge=out.model.edges[edges[key]];f.boundary.append({edge.authorId,edge.tail!=out.model.vertices[t.v[j]].authorId});
        }
        out.model.facets.append(f);
    }
    Authoring::Body body;body.authorId=Authoring::newAuthorId();body.sourceLabel="1";body.targetVolume=num(liquid->volume/std::pow(out.scales.L0,3));for(const auto &f:out.model.facets)body.boundary.append({f.authorId,false});out.model.bodies={body};
    auto action=[&](const QString &id,const QMap<QString,QString> &args=QMap<QString,QString>{}){Authoring::Statement s;s.authorId=Authoring::newAuthorId();s.kind=Authoring::Statement::Kind::Action;s.actionId=id;s.arguments=args;return s;};
    Authoring::ProgramVariable solve;solve.authorId=Authoring::newAuthorId();solve.name="fluid_solve";solve.role="command";out.program.variables.append(solve);
    Authoring::Statement command;command.authorId=Authoring::newAuthorId();command.kind=Authoring::Statement::Kind::Command;command.variable=solve.authorId;
    for(const auto &c:contacts)command.body.append(action("mesh.refine_selected",{{"selector","edge where on_constraint "+out.model.constraint(c.constraint)->sourceLabel}}));
    if(d.study.refinements<0||d.study.refinements>8||d.study.iterations<=0){out.errors.append("invalid study refinements or iterations");return out;}
    for(int level=0;level<d.study.refinements;++level){command.body+=QVector<Authoring::Statement>{action("evolve.go",{{"count",QString::number(d.study.iterations)}}),action("mesh.equiangulate"),action("mesh.average"),action("evolve.go",{{"count",QString::number(d.study.iterations)}}),action("mesh.refine")};}
    command.body.append(action("evolve.go",{{"count","40"}}));command.body.append(action("evolve.converge",{{"tolerance",d.study.tolerance},{"limit","2000"}}));out.program.statements.append(command);
    for(const auto &diagnostic:out.model.validate())if(diagnostic.severity==Authoring::Diagnostic::Error)out.errors.append(diagnostic.message);
    return out;
}
QByteArray emitDatafile(const GeneratedStudy &s) {
    if(!s.errors.isEmpty())return {};
    Authoring::ProgramEmission emission;return s.provenance.toUtf8()+"\n"+s.program.emitDatafile(s.model,&emission);
}
}
