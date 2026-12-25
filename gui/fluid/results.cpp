#include "results.h"
#include "vecmath.h"
#include "bodymoments.h"
#include <QJsonArray>
#include <QRegularExpression>
#include <algorithm>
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
QMap<QString,BondDetail> bondDetails(const QMap<QString,double> &parameters) {
    QMap<QString,BondDetail> out;
    for(auto i=parameters.cbegin();i!=parameters.cend();++i)if(i.key().startsWith("bond_")){
        BondDetail b;b.coefficient=i.value();const QString tension="tension_"+i.key().mid(5);
        if(parameters.contains(tension))b.tension=parameters.value(tension);
        if(std::isfinite(b.coefficient)&&std::isfinite(b.tension)&&b.tension>0)b.signedBond=b.coefficient/b.tension;
        out[i.key().mid(5)]=b;}
    return out;
}
StateFields stateFields(const QJsonObject &state,const ReportResult &report) {
    StateFields f;
    f.valuesStale=state["values_stale"].toBool();
    f.volumesCurrent=!state.contains("volumes_current")||state["volumes_current"].toBool();
    for(const auto &v:state["parameters"].toArray()){const auto o=v.toObject();f.parameters[o["name"].toString()]=number(o["value"]);}
    for(const auto &v:state["quantities"].toArray()){const auto o=v.toObject();const QString name=o["name"].toString();
        const bool stale=o["stale"].toBool()||f.valuesStale;if(stale)f.staleQuantities.append(name);
        f.quantities[name.toCaseFolded()]=stale?NAN:number(o["value"]);}
    for(auto i=report.quantities.cbegin();i!=report.quantities.cend();++i){
        f.quantities[i.key().toCaseFolded()]=std::isfinite(i.value())?i.value():NAN;
        f.staleQuantities.removeIf([&](const QString &n){return n.compare(i.key(),Qt::CaseInsensitive)==0;});}
    for(const auto &v:state["bodies"].toArray()){const auto o=v.toObject();f.volumes[o["ordinal"].toString()]=f.volumesCurrent?number(o["volume"]):NAN;}
    for(auto i=report.bodyVolumes.cbegin();i!=report.bodyVolumes.cend();++i)f.volumes[i.key()]=std::isfinite(i.value())?i.value():NAN;
    return f;
}
PhysicalResults toPhysical(const GeneratedStudy &s,const QJsonObject &state,const ReportResult &report) {
    PhysicalResults out;const double L=s.scales.L0,S=s.scales.sigma0;out.sigma0=S;out.L0=L;out.reportLength=s.reportLength;out.reportLabel=s.reportLabel;
    out.energy=number(state["total_energy"])*S*L*L;out.energyConstant=s.energyConstant*S*L*L;out.warnings=report.errors;
    out.obstacleCrossings = report.obstacleCrossings;
    out.obstacleDeepest = report.obstacleDeepest * L;
    if (out.obstacleCrossings > 0)
        out.warnings.append(crossingError(out.obstacleCrossings));
    const StateFields fields=stateFields(state,report);
    const QMap<QString,double> &parameters=fields.parameters;QMap<QString,double> pressures;
    auto quantity=[&](const QString &name){return name.isEmpty()?NAN:fields.quantity(name);};
    // D-270: a dimensionless bond parameter carries the liquid's tension; report Bo.
    for(auto i=parameters.cbegin();i!=parameters.cend();++i)if(i.key().startsWith("bond_")){
        // N1 step 3: the generator writes tension_<fluid> with every bond_<fluid>,
        // so a missing one means incomplete state. The legacy value keeps its
        // unit-tension default (N3, FIX-089); the warning names the gap.
        const QString fluid=i.key().mid(5);
        if(!parameters.contains("tension_"+fluid))
            out.warnings.append("Bond number for "+fluid+" assumes unit tension: tension_"+fluid+" is missing from the engine state");
        const double tension=parameters.value("tension_"+fluid,1);out.bond[fluid]=tension>0?i.value()/tension:i.value();}
    out.bondDetail=bondDetails(parameters);
    if(s.scales.capillary)out.capillaryLength=L;
    for(auto i=s.bodyNames.cbegin();i!=s.bodyNames.cend();++i){PhysicalResults::Body b;b.name=i.value();
        for(auto p:state["bodies"].toArray()){auto o=p.toObject();if(o["ordinal"].toString()!=i.key())continue;b.target=number(o["target_volume"])*L*L*L;b.pressure=number(o["pressure"])*S/L;pressures[i.key()]=number(o["pressure"]);}
        b.volume=fields.volume(i.key())*L*L*L;
        for(const auto &r:report.bodies)if(r.body==i.key())b.height=r.heightUp*L;
        if(report.freeAreas.contains(i.key()))b.freeArea=report.freeAreas.value(i.key())*L*L;
        out.bodies.append(b);
    }
    // A wall with several contact faces (a tank's side and bottom) names each face.
    QHash<QString,int> faceCount,faceIndex;for(const auto &w:s.reportWalls)++faceCount[w.name+"\n"+w.body];
    for(const auto &w:s.reportWalls){PhysicalResults::Wall p;const QString key=w.name+"\n"+w.body;
        const QString face=faceCount.value(key)>1?QString(" (face %1, %2)").arg(++faceIndex[key]).arg(w.planar?"flat":"curved"):QString();
        p.name=w.name+face+" / "+s.bodyNames.value(w.body,w.body);p.planar=w.planar;
        // FIX-048: the mesh contact line integral plus the fixed-curve region (corners, pinned rings).
        const double area=quantity(w.area)+w.fixedArea;
        const double fixedHeight=parameters.value("gx",0)*w.fixedMoment.x+parameters.value("gy",0)*w.fixedMoment.y+parameters.value("gz",0)*w.fixedMoment.z;
        p.wettedArea=area*L*L;p.contactLength=quantity(w.length)*L;p.inputAngle=parameters.value(w.theta,NAN);
        for(const auto &r:report.walls)if(r.wall==w.label&&r.body==w.body){p.angleMean=r.angleMean;p.angleMin=r.angleMin;p.angleMax=r.angleMax;
            const double bond=w.bond.isEmpty()?0:parameters.value(w.bond,NAN),heightWork=bond==0?0:bond*(quantity(w.heightMoment)+fixedHeight);
            if(w.planar)p.normalForce=(pressures.value(w.body,NAN)*area+heightWork-parameters.value(w.tension,NAN)*r.sinWeightedLength)*S*L;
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
        out.walls.append(p);
    }
    addPhysicalCentroids(out,s,state,report);
    if(!fields.staleQuantities.isEmpty()){const int n=fields.staleQuantities.size();
        out.warnings.append("Stale published quantities are shown as unavailable: "+fields.staleQuantities.mid(0,8).join(", ")+(n>8?QString(" and %1 more").arg(n-8):QString()));}
    if(!fields.volumesCurrent){bool replaced=true;for(auto i=s.bodyNames.cbegin();i!=s.bodyNames.cend();++i)replaced&=report.bodyVolumes.contains(i.key());
        if(!replaced)out.warnings.append("Published body volumes are not current and are shown as unavailable.");}
    if(state["detail_truncated"].toBool())out.warnings.append("The engine state detail is truncated; values missing from it are shown as unavailable.");
    if(state["values_stale"].toBool())out.warnings.append("Published solver values are marked stale; use an explicit Recalculate action if needed.");
    return out;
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
        if(w.planar)converted(w.name+" normal force",w.normalForce,Quantity::Force,u.force);
    }
    for(auto i=r.virtualForces.cbegin();i!=r.virtualForces.cend();++i)converted(i.key()+" virtual work force",i.value(),Quantity::Force,u.force);
    for(auto i=r.bond.cbegin();i!=r.bond.cend();++i)add(i.key()+" Bond",i.value(),"1");
    converted("Capillary length",r.capillaryLength,Quantity::Length,u.length);converted("L0",r.L0,Quantity::Length,u.length);converted("sigma0",r.sigma0,Quantity::Tension,u.tension);
    const QString energyUnit = u.system == "dimensionless" ? "1" : "uJ";
    converted("Energy",r.energy,Quantity::Energy,energyUnit);converted("Fixed-face energy constant",r.energyConstant,Quantity::Energy,energyUnit);
    rows.append({"Capillary number","not applicable (static equilibrium)","1"});
    if(!r.stability.isEmpty())rows.append({"Stability",r.stability,"1"});
    if(std::isfinite(r.reportLength)&&r.reportLength>0) {
        const double Lref=r.reportLength;
        converted(r.reportLabel.isEmpty()?"Report length":"Report length "+r.reportLabel,Lref,Quantity::Length,u.length);
        for(const auto &b:r.bodies){add(b.name+" V*",b.volume/(Lref*Lref*Lref),"1");add(b.name+" Free area A*",b.freeArea/(Lref*Lref),"1");}
        add("E*",r.energy/(r.sigma0*Lref*Lref),"1");
        for(const auto &w:r.walls)add(w.name+" Wetted area A*",w.wettedArea/(Lref*Lref),"1");
    }
    // A dimensionless length has unit 1, and so do its area and volume.
    for(auto &row:rows)if(row.unit.startsWith("1^"))row.unit="1";
    return rows;
}
QString virtualWorkCommand(const QString &parameter) {
    return Actions::preview(*Actions::find("fluid.virtual_work"),{{"offset",parameter}},nullptr);
}
QString stabilityCommand() {
    return "{ local fluid_ritz_index; "+Actions::preview(*Actions::find("analysis.eigenprobe"),{{"probe","-1e-6"}},nullptr)+"; "+
        Actions::preview(*Actions::find("analysis.ritz"),{{"shift","-1e-3"},{"count","5"}},nullptr)+"; for (fluid_ritz_index := 1; fluid_ritz_index <= minimum(5,sizeof(eigenvalues)); fluid_ritz_index += 1) { printf \"fluid_ritz %d %.17g\\n\",fluid_ritz_index,eigenvalues[fluid_ritz_index]; }; }";
}
QString stabilityCommand(const QStringList &pins) {
    QString before,after;for(const auto &pin:pins){before+=pin+".target := "+pin+".value; fix "+pin+"; ";after+=" unfix "+pin+";";}
    return "{ local fluid_ritz_index; "+before+Actions::preview(*Actions::find("analysis.eigenprobe"),{{"probe","0"}},nullptr)+"; "+
        Actions::preview(*Actions::find("analysis.ritz"),{{"shift","-1e-3"},{"count","6"}},nullptr)+"; for (fluid_ritz_index := 1; fluid_ritz_index <= minimum(6,sizeof(eigenvalues)); fluid_ritz_index += 1) { printf \"fluid_ritz %d %.17g\\n\",fluid_ritz_index,eigenvalues[fluid_ritz_index]; };"+after+" }";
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
        Critical::saveSurface(film,"gui_cp_c")+"; gap_constant := 0; set gap_quant info_only; 'g' 5; "+stabilityCommand(pins)+"; set gap_quant energy; gap_constant := "+value+"; "
        "if vertex_count == fluid_vertices then { "+Critical::loadSurface(film,"gui_cp_c")+"; scale := fluid_scale; printf \"fluid_restored 1\\n\" } else { 'g' 5; printf \"fluid_restored 0\\n\" }; }";
}
StabilityResult parseStability(const QString &text) {
    StabilityResult r;const auto counts=QRegularExpression("Eigencounts:\\s*(\\d+)\\s*<,\\s*(\\d+)\\s*==,\\s*(\\d+)\\s*>").match(text);
    if(counts.hasMatch()){r.valid=true;r.negative=counts.captured(1).toInt();}
    auto values=QRegularExpression("(?:^|\\n)fluid_ritz \\d+ ([-+0-9.eE]+)").globalMatch(text);
    while(values.hasNext()){bool ok=false;const auto v=values.next().captured(1).toDouble(&ok);if(ok&&std::isfinite(v)){r.values.append(v);if(std::fabs(v)<=neutralThreshold)++r.neutral;if(!(v>=r.lambdaMin))r.lambdaMin=v;}else r.valid=false;}
    // FIX-059: the bottom positive cluster, separated from the next value by nearZeroRatio.
    QVector<double> positive;for(double v:r.values)if(v>neutralThreshold)positive.append(v);
    std::sort(positive.begin(),positive.end());
    for(int k=0;k+1<positive.size();++k)if(positive[k]<=nearZeroRatio*positive[k+1]){r.nearZero=k+1;r.nearZeroGap=positive[k]/positive[k+1];}
    return r;
}
QString stabilitySummary(const StabilityResult &s) {
    QString text=(s.negative?QString("Unstable: %1 negative eigenvalue(s)").arg(s.negative):QString("Stable: no negative eigenvalues"))
        +QString("; %1 neutral (|lambda| <= %2, model units); lambda_min %3").arg(s.neutral).arg(neutralThreshold,0,'g',3).arg(s.lambdaMin,0,'g',6);
    if(s.nearZero)text+=QString("; %1 near-zero above the threshold (%2 of the next value; possible rigid modes)").arg(s.nearZero).arg(s.nearZeroGap,0,'g',3);
    return text;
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
