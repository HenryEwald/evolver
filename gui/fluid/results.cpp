#include "results.h"
#include "vecmath.h"
#include "bodymoments.h"
#include <QJsonArray>
#include <QRegularExpression>
#include "../actions.h"
#include "../criticalpoint.h"
namespace Fluid {
namespace {
double number(const QJsonValue &v){bool ok=false;double n=v.toString().toDouble(&ok);return ok&&std::isfinite(n)?n:NAN;}
QString crossingError(int count)
{
    return "Error: obstacle crossings " + QString::number(count) + "; refine or reduce step.";
}
bool inside(Vec3 p,const Face &face) {
    const auto f=frame(face.surface.point,face.surface.axis);const auto y=p-f.origin;
    const double x=dot(y,f.eu),v=dot(y,f.ev);bool contained=false;
    for(const auto &loop:face.loops){bool in=false;
        for(int i=0,j=loop.points.size()-1;i<loop.points.size();j=i++){
            const auto a=loop.points[i]-f.origin,b=loop.points[j]-f.origin,ab=b-a;const double t=dot(y-a,ab)/dot(ab,ab);
            if(t>=0&&t<=1&&norm(y-a-ab*t)<1e-10)return true;
            const double ax=dot(a,f.eu),ay=dot(a,f.ev),bx=dot(b,f.eu),by=dot(b,f.ev);
            if((ay>v)!=(by>v)&&x<(bx-ax)*(v-ay)/(by-ay)+ax)in=!in;
        }contained^=in;
    }return contained;
}
}
PhysicalResults toPhysical(const GeneratedStudy &s,const QJsonObject &state,const ReportResult &report) {
    PhysicalResults out;const double L=s.scales.L0,S=s.scales.sigma0;out.sigma0=S;out.L0=L;out.reportLength=s.reportLength;out.reportLabel=s.reportLabel;
    // Plan 2026-12-05 step 1: current files carry resolved corner wetting in
    // the engine energy. A report from an older file of the same design has
    // no "fluid_report corners" line; its engine energy lacks the term, so the
    // reference constant keeps it, as before.
    const bool legacyCorners=report.corners<0&&!report.bodies.isEmpty()&&s.cornerWettingConstant!=0;
    out.energy=number(state["total_energy"])*S*L*L;out.energyConstant=(s.energyConstant+(legacyCorners?s.cornerWettingConstant:0))*S*L*L;out.warnings=report.errors;
    out.obstacleCrossings = report.obstacleCrossings;
    out.obstacleDeepest = report.obstacleDeepest * L;
    if (out.obstacleCrossings > 0)
        out.warnings.append(crossingError(out.obstacleCrossings));
    QMap<QString,double> parameters,quantities,pressures;
    for(auto p:state["parameters"].toArray()){auto o=p.toObject();parameters[o["name"].toString()]=number(o["value"]);}
    for(auto p:state["quantities"].toArray()){auto o=p.toObject();quantities[o["name"].toString()]=number(o["value"]);}
    for(auto i=report.quantities.cbegin();i!=report.quantities.cend();++i)quantities[i.key()]=i.value();
    for(auto i=parameters.cbegin();i!=parameters.cend();++i)if(i.key().startsWith("bond_"))out.bond[i.key().mid(5)]=i.value();
    if(s.scales.capillary)out.capillaryLength=L;
    for(auto i=s.bodyNames.cbegin();i!=s.bodyNames.cend();++i){PhysicalResults::Body b;b.name=i.value();
        for(auto p:state["bodies"].toArray()){auto o=p.toObject();if(o["ordinal"].toString()!=i.key())continue;b.volume=number(o["volume"])*L*L*L;b.target=number(o["target_volume"])*L*L*L;b.pressure=number(o["pressure"])*S/L;pressures[i.key()]=number(o["pressure"]);}
        if(report.bodyVolumes.contains(i.key()))b.volume=report.bodyVolumes.value(i.key())*L*L*L;
        for(const auto &r:report.bodies)if(r.body==i.key())b.height=r.heightUp*L;
        if(report.freeAreas.contains(i.key()))b.freeArea=report.freeAreas.value(i.key())*L*L;
        out.bodies.append(b);
    }
    for(const auto &w:s.reportWalls){PhysicalResults::Wall p;p.name=w.name+" / "+s.bodyNames.value(w.body,w.body);p.planar=w.planar;
        p.wettedArea=quantities.value(w.area,NAN)*L*L;p.contactLength=quantities.value(w.length,NAN)*L;p.inputAngle=parameters.value(w.theta,NAN);
        for(const auto &r:report.walls)if(r.wall==w.label&&r.body==w.body){p.angleMean=r.angleMean;p.angleMin=r.angleMin;p.angleMax=r.angleMax;
            const double bond=parameters.value(w.bond,0),heightWork=bond==0?0:bond*quantities.value(w.heightMoment,NAN);
            if(w.planar)p.normalForce=(pressures.value(w.body,NAN)*quantities.value(w.area,NAN)+heightWork-parameters.value(w.tension,NAN)*r.sinWeightedLength)*S*L;
        }
        for(const auto &v:report.vertices)if(v.wall==w.label&&v.body==w.body){
            auto point=v.point*L;const double delta=parameters.value(w.offset,0)*L;point=point-w.offsetDirection*delta;
            bool contained=true;
            if(w.planar)contained=inside(point,w.face);
            else if(!w.face.loops.isEmpty()){
                double lo=INFINITY,hi=-INFINITY;for(const auto &loop:w.face.loops)for(auto q:loop.points){const double axial=dot(q-w.face.surface.point,w.face.surface.axis);lo=qMin(lo,axial);hi=qMax(hi,axial);}
                const double axial=dot(point-w.face.surface.point,w.face.surface.axis);contained=axial>=lo-1e-10&&(w.face.surface.type==SurfaceType::Sphere||axial<=hi+1e-10);
            }
            const auto warning="the contact line has run off "+w.name;if(!contained&&!out.warnings.contains(warning))out.warnings.append(warning);
        }
        if(report.guards.value(w.label)>0){const auto warning="the free surface is held by "+w.name+" without wetting it";if(!out.warnings.contains(warning))out.warnings.append(warning);}
        if(w.cornerUnresolved) {
            const auto warning=w.name+": a partially wetted or moving corner seam is unresolved; its wetted area and wetting energy are excluded";
            if(!out.warnings.contains(warning))out.warnings.append(warning);
        }
        if(legacyCorners&&!w.wetting.isEmpty()&&w.cornerArea!=0)
            out.warnings.append(w.name+": this datafile predates the corner correction; its wetted area excludes the fixed rim ("+QString::number(w.cornerArea*L*L,'g',7)+" in SI area); Apply the design to regenerate");
        out.walls.append(p);
    }
    // Plan 2026-12-05 step 2: published solve diagnostics and residuals.
    QMap<QString,QString> published;
    for(auto p:state["parameters"].toArray()){auto o=p.toObject();published[o["name"].toString()]=o["value"].toString();}
    if(published.contains("gui_converge_reason")) {
        auto &v=out.solve;v.recorded=true;
        auto read=[&](const QString &n){bool ok=false;const double x=published.value(n).toDouble(&ok);return ok&&std::isfinite(x)?x:NAN;};
        const double reason=read("gui_converge_reason");v.reason=std::isfinite(reason)?int(reason):0;
        v.iterations=read("gui_converge_iterations");v.limit=read("gui_converge_limit");v.tolerance=read("gui_converge_tolerance");
        v.change=read("gui_converge_change");v.start=read("gui_converge_start");v.scale0=read("gui_converge_scale0");v.scale=read("gui_converge_scale");
        v.energy=read("gui_converge_energy");v.window=read("gui_converge_window")==1;v.current=number(state["total_energy"]);
        if(published.contains("gui_polish_state")) {
            const double polish=read("gui_polish_state");v.polishState=std::isfinite(polish)?int(polish):0;
            v.polishNewton=int(std::isfinite(read("gui_polish_newton"))?read("gui_polish_newton"):0);
            v.polishRejected=int(std::isfinite(read("gui_polish_rejected"))?read("gui_polish_rejected"):0);
            v.polishStart=read("gui_polish_start");v.polishSeek=read("gui_polish_seek");v.polishEnergy=read("gui_polish_energy");
            v.guardPending=read("gui_polish_active")==1;
        }
    }
    for(const auto &o:state["bodies"].toArray()) {
        const auto body=o.toObject();const double volume=number(body["volume"]),target=number(body["target_volume"]);
        if(body["fixed_volume"].toBool(true)&&std::isfinite(volume)&&std::isfinite(target)&&target!=0) {
            const double residual=std::fabs(volume-target)/std::fabs(target);
            if(!(residual<=out.volumeResidual))out.volumeResidual=std::isnan(out.volumeResidual)?residual:std::max(out.volumeResidual,residual);
        }
    }
    if(report.junctionCount>0){out.junctionCount=report.junctionCount;out.junctionMean=report.junctionMean*L;out.junctionMin=report.junctionMin*L;out.junctionMax=report.junctionMax*L;}
    {
        const auto outcome=solveOutcome(out.solve);
        for(const auto &w:outcome.warnings)if(!out.warnings.contains(w))out.warnings.append(w);
    }
    addPhysicalCentroids(out,s,state,report);
    if(state["values_stale"].toBool())out.warnings.append("Published solver values are marked stale; use an explicit Recalculate action if needed.");
    return out;
}
const char *const polishGuardWarning="The polish did not finish, so it could not restore your check_increase setting; the next fluid_solve or fluid_hessian_polish restores it (or use Restore check_increase, which runs fluid_hessian_restore).";
bool polishGuardPending(const QJsonObject &state) {
    for(const auto &p:state["parameters"].toArray()){const auto o=p.toObject();
        if(o["name"].toString()=="gui_polish_active"){bool ok=false;const double v=o["value"].toString().toDouble(&ok);return ok&&v==1;}}
    return false;
}
void addContactAngles(PhysicalResults &r,const GeneratedStudy &s,const QVector<ContactAngleResult> &angles,const QString &modelType,const QString &listingError)
{
    static const QMap<SurfaceType,QString> names{{SurfaceType::Cylinder,"cylinder"},{SurfaceType::Cone,"cone"},{SurfaceType::Torus,"torus"},{SurfaceType::Freeform,"freeform"},{SurfaceType::Revolved,"revolved"},{SurfaceType::Prism,"prism"}};
    for(int i=0;i<r.walls.size()&&i<s.reportWalls.size();++i) {
        const auto &w=s.reportWalls[i];auto &a=r.walls[i].secondOrder;a={};
        const auto type=w.face.surface.type;
        if(type!=SurfaceType::Plane&&type!=SurfaceType::Sphere){a.unavailable="not validated for "+names.value(type,"this")+" walls (plane and sphere only)";continue;}
        if(modelType=="lagrange"){a.unavailable="no estimator for the Lagrange model";continue;}
        if(modelType!="linear"&&modelType!="quadratic"){a.unavailable="model type not published";continue;}
        if(!listingError.isEmpty()){a.unavailable=listingError;continue;}
        const auto it=std::find_if(angles.cbegin(),angles.cend(),[&](const ContactAngleResult &x){return x.wall==w.label&&x.body==w.body;});
        if(it==angles.cend()){a.unavailable="no contact-angle listing";continue;}
        if(it->missingNormals>0){a.unavailable="the listing lacks a wall normal";continue;}
        const auto &summary=modelType=="quadratic"?it->estimates.patch:it->estimates.fit;
        if(!summary||summary->count==0||!std::isfinite(summary->mean)){a.unavailable="no contact edges with a free facet";continue;}
        a.method=modelType=="quadratic"?"patch":"fit";a.count=summary->count;a.mean=summary->mean;a.min=summary->min;a.max=summary->max;
    }
}
static SolveOutcome loopOutcome(const PhysicalResults::Solve &v);
// Plan 2026-12-05 step 3: the polish after the loop. A rejected Newton step
// (reason 5) keeps the loop's own classification beside it.
SolveOutcome solveOutcome(const PhysicalResults::Solve &v)
{
    auto g=[](double x){return QString::number(x,'g',6);};
    const bool polished=v.recorded&&v.polishState>=0;
    auto loopOf=[&](PhysicalResults::Solve loop) {
        loop.reason=std::isfinite(loop.change)&&std::isfinite(loop.tolerance)&&loop.change<=loop.tolerance?1:2;
        return loopOutcome(loop);
    };
    const QString seeks=std::isfinite(v.polishStart)&&std::isfinite(v.polishSeek)?" (energy "+g(v.polishStart)+" to "+g(v.polishSeek)+")":QString();
    const QString guard=polishGuardWarning;
    if(v.recorded&&v.reason==5) {
        auto o=loopOf(v);
        o.kind="rejected";
        o.text="Newton step rejected: after two line-searched Hessian steps"+seeks+" and "+QString::number(v.polishNewton)+
               " accepted Newton step"+(v.polishNewton==1?"":"s")+", a Newton step would have raised the energy; the state before it was restored (energy "+
               g(v.polishEnergy)+"). Final loop: "+o.text;
        o.warnings.prepend("A guarded Newton step was rejected: the polish kept the last validated state, which is not certified as an equilibrium.");
        return o;
    }
    if(polished&&(v.reason==1||v.reason==2)) {
        auto o=loopOutcome(v);
        if(v.polishState==0) {
            o.kind="incomplete";o.text="incomplete: the Hessian polish started after the final loop but its end was not recorded (stopped or failed); final loop: "+o.text;
            o.warnings.prepend("The Hessian polish did not finish; Results describe an intermediate state.");
            if(v.guardPending)o.warnings.append(guard);
        } else if(v.polishState==1) {
            o.text+="; then two line-searched Hessian steps"+seeks+" and "+QString::number(v.polishNewton)+" accepted Newton step"+(v.polishNewton==1?"":"s")+" (energy "+g(v.polishEnergy)+")";
        }
        return o;
    }
    auto o=loopOutcome(v);
    if(polished&&v.reason==4&&v.polishState==4)o.text+=" (during the Hessian polish; the coordinates could not be restored)";
    if(v.guardPending&&!o.warnings.contains(guard))o.warnings.append(guard);
    return o;
}
static SolveOutcome loopOutcome(const PhysicalResults::Solve &v)
{
    SolveOutcome o;
    auto g=[](double x){return QString::number(x,'g',6);};
    if(!v.recorded){o.kind="unknown";o.text="unknown: this datafile does not record how its solve ended (generated before solve diagnostics); Apply the design to regenerate";return o;}
    const QString steps=std::isfinite(v.iterations)&&std::isfinite(v.limit)?QString::number(v.iterations,'f',0)+" of "+QString::number(v.limit,'f',0)+" steps":QString("an unknown number of steps");
    const QString criterion=v.window?"energy span over the last 10 steps":"energy change of the last step";
    // A step scale far below its value at loop entry means the iteration
    // stopped moving (audit 2026-12-04 §11: zero-vane and drop-on-sphere).
    const bool collapsed=std::isfinite(v.scale)&&std::isfinite(v.scale0)&&v.scale0>0&&v.scale<=1e-4*v.scale0;
    const double descent=std::isfinite(v.start)&&std::isfinite(v.energy)?v.start-v.energy:NAN;
    switch(v.reason) {
    case -1: o.kind="not_run";o.text="not run: no generated solve has finished in this session";return o;
    case 0: o.kind="incomplete";o.text="incomplete: the solve started but its end was not recorded (stopped or failed inside the loop)";o.warnings<<"The solve did not finish; Results describe an intermediate state.";return o;
    case 3: o.kind="stopped";o.text="stopped by the user after "+steps;o.warnings<<"The solve was stopped before its convergence test passed.";return o;
    case 4: o.kind="nonfinite";o.text="energy left the finite range after "+steps;o.warnings<<"The energy became nonfinite; the result is invalid.";return o;
    case 2:
        o.kind=collapsed?"limit_collapsed":"limit";
        o.text="iteration limit: "+steps+"; "+criterion+" "+g(v.change)+" still above tolerance "+g(v.tolerance)+(collapsed?"; step scale collapsed to "+g(v.scale)+" from "+g(v.scale0):QString());
        o.warnings<<"The solve hit its "+QString::number(v.limit,'f',0)+"-step limit without meeting its tolerance; the result is not converged.";
        if(collapsed)o.warnings<<"The step scale collapsed ("+g(v.scale)+" from "+g(v.scale0)+"): the mesh stopped moving; this is a mesh or step failure, not evidence about the physics.";
        break;
    case 1: {
        o.text=criterion+" "+g(v.change)+" within tolerance "+g(v.tolerance)+" after "+steps;
        const bool slow=(std::isfinite(v.limit)&&std::isfinite(v.iterations)&&v.iterations>=0.5*v.limit)||
                        (std::isfinite(descent)&&std::isfinite(v.iterations)&&v.iterations>0&&std::isfinite(v.tolerance)&&descent/v.iterations>10*v.tolerance);
        if(collapsed) {
            o.kind="collapsed";o.text+="; step scale collapsed to "+g(v.scale)+" from "+g(v.scale0);
            o.warnings<<"The tolerance was met because the step scale collapsed ("+g(v.scale)+" from "+g(v.scale0)+"), not because the energy is stationary.";
        } else if(slow) {
            o.kind="slow";o.text+="; the loop lowered the energy by "+g(descent)+" first";
            o.warnings<<"The solve stopped on a small per-step change after a long descent ("+steps+", energy fell "+g(descent)+"); a stall test, not an equilibrium certificate.";
        } else {
            o.kind="tolerance";o.text+=" (a stated per-step tolerance, not an equilibrium certificate)";
        }
        break;
    }
    default: o.kind="unknown";o.text="unknown solve record "+QString::number(v.reason);return o;
    }
    if(std::isfinite(v.energy)&&std::isfinite(v.current)&&std::fabs(v.current-v.energy)>1e-12*std::max(1.0,std::fabs(v.energy))) {
        o.text+="; the model changed after this solve";
        o.warnings<<"The model changed after the generated solve; its stop record describes the earlier state.";
    }
    return o;
}
QVector<ResultRow> resultRows(const PhysicalResults &r,const Units &stored) {
    const auto u = effectiveUnits(stored);
    QVector<ResultRow> rows;
    auto add=[&](QString name,double v,QString unit){rows.append({name,std::isfinite(v)?QString::number(v,'g',17):"unavailable",unit});};
    auto converted=[&](QString name,double v,Quantity q,QString unit){add(name,fromSI(q,unit,v),unit);};
    auto centroid=[&](QString label,Vec3 point) {
        QString value="unavailable";
        if(std::isfinite(point.x)&&std::isfinite(point.y)&&std::isfinite(point.z))
            value=QString::number(fromSI(Quantity::Length,u.length,point.x),'g',17)+", "+QString::number(fromSI(Quantity::Length,u.length,point.y),'g',17)+", "+QString::number(fromSI(Quantity::Length,u.length,point.z),'g',17);
        rows.append({label,value,u.length});
    };
    for(const auto &b:r.bodies){converted(b.name+" volume",b.volume,Quantity::Volume,u.length);rows.last().unit+="^3";converted(b.name+" target",b.target,Quantity::Volume,u.length);rows.last().unit+="^3";converted(b.name+" pressure",b.pressure,Quantity::Pressure,u.pressure);converted(b.name+" height up",b.height,Quantity::Length,u.length);}
    for(const auto &b:r.bodies)if(std::isfinite(b.freeArea)){converted(b.name+" Free surface area",b.freeArea,Quantity::Area,u.length);rows.last().unit+="^2";}
    for(const auto &b:r.bodies)centroid("Centroid "+b.name,b.centroid);
    if(!r.interfaceShape.isEmpty())rows.append({"Interface shape (advisory)",r.interfaceShape,""});
    if (r.obstacleCrossings >= 0) {
        add("Obstacle crossings", r.obstacleCrossings, "1");
        converted("Deepest obstacle crossing", r.obstacleDeepest, Quantity::Length, u.length);
        if (r.obstacleCrossings > 0)
            rows.append({"Obstacle check", crossingError(r.obstacleCrossings), ""});
    }
    for(const auto &c:r.complements) {
        converted(c.phase+" in "+c.container+" volume",c.volume,Quantity::Volume,u.length);rows.last().unit+="^3";
        centroid(c.phase+" in "+c.container+" centroid",c.centroid);
    }
    for(const auto &o:r.obstacleEstimates) {
        const auto h=QString::number(fromSI(Quantity::Length,u.length,o.halfThickness),'g',17);
        const auto volume=QString::number(fromSI(Quantity::Volume,u.length,o.volume),'g',17);
        rows.append({"Obstacle volume ignored (half-thickness "+h+" "+u.length+")","about "+volume+" (summed flat plate estimate; overlap corrections and rounding excluded)",u.length+"^3"});
    }
    for(const auto &w:r.walls){converted(w.name+" wetted area",w.wettedArea,Quantity::Area,u.length);rows.last().unit+="^2";converted(w.name+" contact length",w.contactLength,Quantity::Length,u.length);
        add(w.name+" angle input",w.inputAngle,"deg");add(w.name+" angle mean",w.angleMean,"deg");add(w.name+" angle min",w.angleMin,"deg");add(w.name+" angle max",w.angleMax,"deg");
        if(std::isfinite(w.angleMean))add(w.name+" angle spread",w.angleMax-w.angleMin,"deg");
        if(!w.secondOrder.method.isEmpty()){const auto label=w.name+" angle second-order ("+w.secondOrder.method+")";
            add(label+" mean",w.secondOrder.mean,"deg");add(label+" min",w.secondOrder.min,"deg");add(label+" max",w.secondOrder.max,"deg");add(label+" spread",w.secondOrder.max-w.secondOrder.min,"deg");}
        else if(!w.secondOrder.unavailable.isEmpty())rows.append({w.name+" angle second-order","unavailable: "+w.secondOrder.unavailable,""});
        if(w.planar)converted(w.name+" normal force",w.normalForce,Quantity::Force,u.force);
    }
    for(auto i=r.virtualForces.cbegin();i!=r.virtualForces.cend();++i)converted(i.key()+" virtual work force",i.value(),Quantity::Force,u.force);
    for(auto i=r.bond.cbegin();i!=r.bond.cend();++i)add(i.key()+" Bond",i.value(),"1");
    converted("Capillary length",r.capillaryLength,Quantity::Length,u.length);converted("L0",r.L0,Quantity::Length,u.length);converted("sigma0",r.sigma0,Quantity::Tension,u.tension);
    const QString energyUnit = u.system == "dimensionless" ? "1" : "uJ";
    converted("Energy",r.energy,Quantity::Energy,energyUnit);converted("Fixed-face energy constant",r.energyConstant,Quantity::Energy,energyUnit);
    rows.append({"Capillary number","not applicable (static equilibrium)","1"});
    {
        const auto &v=r.solve;const auto outcome=solveOutcome(v);
        rows.append({"Solve outcome",outcome.text,""});
        if(v.recorded&&v.reason>0) {
            add("Solve iterations",v.iterations,"1");add("Solve iteration limit",v.limit,"1");
            add(v.window?"Solve energy span (last 10 steps)":"Solve last energy change",v.change,"1 (model)");add("Solve energy tolerance",v.tolerance,"1 (model)");
            add("Solve energy at loop start",v.start,"1 (model)");add("Solve energy at end",v.energy,"1 (model)");
            add("Solve step scale at loop start",v.scale0,"1");add("Solve step scale at end",v.scale,"1");
        }
        if(v.recorded&&v.polishState>=0) {
            static const QMap<int,QString> states{{-1,"not run"},{0,"started, end not recorded"},{1,"all Newton steps accepted"},{2,"Newton step rejected; earlier state restored"},{4,"energy nonfinite"}};
            rows.append({"Hessian polish",states.value(v.polishState,"unknown state "+QString::number(v.polishState)),""});
            if(v.polishState>0) {
                add("Hessian polish energy at start",v.polishStart,"1 (model)");add("Hessian polish energy after line-searched steps",v.polishSeek,"1 (model)");
                add("Hessian polish Newton steps accepted",v.polishNewton,"1");add("Hessian polish Newton steps rejected",v.polishRejected,"1");
                add("Hessian polish energy at end",v.polishEnergy,"1 (model)");
            }
        }
    }
    add("Volume residual (max relative)",r.volumeResidual,"1");
    if(r.junctionCount>0) {
        add("Triple junction vertex visits",r.junctionCount,"1");
        converted("Triple junction height mean",r.junctionMean,Quantity::Length,u.length);converted("Triple junction height min",r.junctionMin,Quantity::Length,u.length);converted("Triple junction height max",r.junctionMax,Quantity::Length,u.length);
    }
    if(!r.stability.isEmpty())rows.append({"Stability",r.stability,"1"});
    if(std::isfinite(r.reportLength)&&r.reportLength>0) {
        const double Lref=r.reportLength;
        converted(r.reportLabel.isEmpty()?"Report length":"Report length "+r.reportLabel,Lref,Quantity::Length,u.length);
        for(const auto &b:r.bodies){add(b.name+" V*",b.volume/(Lref*Lref*Lref),"1");add(b.name+" Free area A*",b.freeArea/(Lref*Lref),"1");}
        add("E*",r.energy/(r.sigma0*Lref*Lref),"1");
        for(const auto &w:r.walls)add(w.name+" Wetted area A*",w.wettedArea/(Lref*Lref),"1");
    }
    return rows;
}
QString virtualWorkCommand(const QString &parameter) {
    return Actions::preview(*Actions::find("fluid.virtual_work"),{{"offset",parameter}},nullptr);
}
QString stabilityCommand() {
    return "{ local fluid_ritz_index; "+Actions::preview(*Actions::find("analysis.eigenprobe"),{{"probe","-1e-6"}},nullptr)+"; "+
        Actions::preview(*Actions::find("analysis.ritz"),{{"shift","-1e-3"},{"count","5"}},nullptr)+"; for (fluid_ritz_index := 1; fluid_ritz_index <= 5; fluid_ritz_index += 1) { printf \"fluid_ritz %d %.17g\\n\",fluid_ritz_index,eigenvalues[fluid_ritz_index]; }; }";
}
QString stabilityCommand(const QStringList &pins) {
    QString before,after;for(const auto &pin:pins){before+=pin+".target := "+pin+".value; fix "+pin+"; ";after+=" unfix "+pin+";";}
    return "{ local fluid_ritz_index; "+before+Actions::preview(*Actions::find("analysis.eigenprobe"),{{"probe","0"}},nullptr)+"; "+
        Actions::preview(*Actions::find("analysis.ritz"),{{"shift","-1e-3"},{"count","6"}},nullptr)+"; for (fluid_ritz_index := 1; fluid_ritz_index <= 6; fluid_ritz_index += 1) { printf \"fluid_ritz %d %.17g\\n\",fluid_ritz_index,eigenvalues[fluid_ritz_index]; };"+after+" }";
}
QString stabilityCommand(const QStringList &pins,double gapConstant) {
    if(gapConstant==0)return stabilityCommand(pins);
    // R-5: the converted gap quantity keeps its energy flag until set info_only.
    // It exists only after conversion, so conversion is its own command line.
    // D-243: the probe relaxes with the gap off, so the shape is saved first
    // and put back after; only if the vertex count changed meanwhile is it
    // relaxed back with the gap on instead, as before. A generated study is a
    // 3D soap film, which is what EngineState defaults to.
    const auto value=QString::number(gapConstant,'g',17);
    const Critical::EngineState film;
    return Critical::definitions()+"convert_to_quantities\n{ local fluid_vertices; local fluid_scale; fluid_vertices := vertex_count; fluid_scale := scale; "+
        Critical::saveSurface(film,"gui_cp_c")+"; gap_constant := 0; set gap_quant info_only; g 5; "+stabilityCommand(pins)+"; set gap_quant energy; gap_constant := "+value+"; "
        "if vertex_count == fluid_vertices then { "+Critical::loadSurface(film,"gui_cp_c")+"; scale := fluid_scale; printf \"fluid_restored 1\\n\" } else { g 5; printf \"fluid_restored 0\\n\" }; }";
}
StabilityResult parseStability(const QString &text) {
    StabilityResult r;const auto counts=QRegularExpression("Eigencounts:\\s*(\\d+)\\s*<,\\s*(\\d+)\\s*==,\\s*(\\d+)\\s*>").match(text);
    if(counts.hasMatch()){r.valid=true;r.negative=counts.captured(1).toInt();}
    auto values=QRegularExpression("(?:^|\\n)fluid_ritz \\d+ ([-+0-9.eE]+)").globalMatch(text);
    while(values.hasNext()){bool ok=false;const auto v=values.next().captured(1).toDouble(&ok);if(ok&&std::isfinite(v)){r.values.append(v);if(std::fabs(v)<=1e-6)++r.neutral;if(!(v>=r.lambdaMin))r.lambdaMin=v;}else r.valid=false;}
    return r;
}
QByteArray toCsv(const PhysicalResults &r,const Units &u) {
    QByteArray csv="quantity,value,unit\n";
    auto quote=[](QString s){s.replace('"',"\"\"");return '"'+s+'"';};
    for(const auto &row:resultRows(r,u))csv+=(quote(row.quantity)+","+quote(row.value)+","+quote(row.unit)+"\n").toUtf8();
    return csv;
}
QString provenanceLine(const ReportSource &s)
{
    const auto u = effectiveUnits(s.units);
    const QString units = u.system == "dimensionless" ? QString("dimensionless") : u.length + ", " + u.tension + ", " + u.pressure;
    return (s.designName.isEmpty() ? QString("Untitled") : s.designName) + " \u00b7 " + s.designHash.left(8) +
           " \u00b7 " + s.made.toString("yyyy-MM-dd HH:mm") + " \u00b7 " + units;
}

QByteArray toCsv(const PhysicalResults &r, const ReportSource &s)
{
    auto clean = [](QString text) { return text.replace('\n', ' ').replace('\r', ' '); };
    QByteArray head;
    head += ("# design," + clean(s.designName) + "\n").toUtf8();
    head += ("# design_id," + clean(s.designId) + "\n").toUtf8();
    head += ("# design_sha256," + s.designHash + "\n").toUtf8();
    head += ("# made," + s.made.toString(Qt::ISODate) + "\n").toUtf8();
    head += ("# engine_generation," + QString::number(s.generation) + ",revision," + QString::number(s.revision) + "\n").toUtf8();
    return head + toCsv(r, s.units);
}

QString displayValue(const QString &exact, int significant)
{
    const QStringList parts = exact.split(", ");
    QStringList shown;
    for (const QString &part : parts) {
        bool ok = false;
        const double v = part.trimmed().toDouble(&ok);
        if (!ok || !std::isfinite(v))
            return exact;
        shown << QString::number(v, 'g', significant);
    }
    return shown.join(", ");
}
}
