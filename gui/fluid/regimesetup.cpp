#include "regimesetup.h"
#include "../mcp/regimerun.h"
#include <QRegularExpression>
#include <cmath>
namespace Fluid {
namespace {
bool fail(QString *why,const QString &reason) { if(why)*why=reason; return false; }
bool numeric(const QString &text) { bool ok=false; const double x=text.trimmed().toDouble(&ok); return ok&&std::isfinite(x); }
}
QStringList regimeEventNames() { return {"unstable","wall_touch","self_proximity","loop_proximity","mirror_touch","contact_fold","class_change","solve_failed"}; }
QVector<const Feature *> regimeFamilyShapes(const FluidDesign &d) { QVector<const Feature *> out; for(const auto &f:d.features) if(f.kind==FeatureKind::FluidShape) out.append(&f); return out; }
QStringList regimeGeometryCandidates(const FluidDesign &d) { QStringList out; for(const auto &p:d.parameters) if(!p.runtime) out.append(p.name); return out; }
QString regimeDerivedName(const QString &family) { return "split_"+family; }
FluidDesign regimeRunDesign(const FluidDesign &d) { auto out=d; out.regime={}; return out; }
bool setRegimeField(RegimeSettings &s,const FluidDesign &d,const QString &field,const QString &input,QString *why)
{
    const auto value=input.trimmed(); auto next=s; QString reason;
    const auto shape=[&](const QString &id)->const Feature * { const auto *f=d.feature(id); return f&&f->kind==FeatureKind::FluidShape?f:nullptr; };
    if(field=="angles") {
        const auto list=parseNumberList(value,&reason); if(!list) return fail(why,"Contact angles: "+reason);
        for(double t:*list) if(!(t>0&&t<90)) return fail(why,"Contact angles are wetting only, strictly between 0 and 90 degrees");
        next.angles=value;
    } else if(field=="stage") { if(value!="existence"&&value!="energy") return fail(why,"Stage is existence or energy"); next.stage=value; }
    else if(field=="v_from"||field=="v_to"||field=="v_step"||field=="v_min_step"||field=="tie") {
        if(!numeric(value)) return fail(why,"Not a number: "+value);
        (field=="v_from"?next.vFrom:field=="v_to"?next.vTo:field=="v_step"?next.vStep:field=="v_min_step"?next.vMinStep:next.tie)=value;
        const double from=next.vFrom.toDouble(),to=next.vTo.toDouble(),step=next.vStep.toDouble(),minimum=next.vMinStep.toDouble();
        if(field!="tie"&&!(to>from&&step>0&&minimum>0&&minimum<=step)) return fail(why,"Volume range needs from < to and 0 < min step <= step");
        if(field=="tie"&&!(next.tie.toDouble()>=0)) return fail(why,"Tie tolerance must not be negative");
    } else if(field=="geometry_parameter") {
        if(!value.isEmpty()&&!regimeGeometryCandidates(d).contains(value)) return fail(why,"Geometry parameter must be a non-runtime design parameter: "+value);
        next.geometryParameter=value; if(value.isEmpty()) next.geometryValues.clear();
    } else if(field=="geometry_values") {
        if(!value.isEmpty()&&!parseNumberList(value,&reason)) return fail(why,"Geometry values: "+reason);
        next.geometryValues=value;
    } else if(field.startsWith("family:")) {
        const auto id=field.mid(7); const auto *f=shape(id); if(!f) return fail(why,"Not a FluidShape: "+id);
        next.families.removeAll(id);
        if(value=="1") {
            QStringList ordered; for(const auto *g:regimeFamilyShapes(d)) if(g->id==id||next.families.contains(g->id)) ordered.append(g->id);
            for(const auto &other:next.families) if(!ordered.contains(other)) ordered.append(other);
            next.families=ordered;
            if(!next.seedVolumes.contains(id)) next.seedVolumes[id]=numeric(f->dims.value("volume"))?f->dims.value("volume").trimmed():QString("1");
        } else {
            next.seedVolumes.remove(id); next.derived.remove(regimeDerivedName(id));
        }
    } else if(field.startsWith("seeds:")) {
        const auto id=field.mid(6); if(!shape(id)) return fail(why,"Not a FluidShape: "+id);
        const auto list=parseNumberList(value,&reason); if(!list) return fail(why,"Seed volumes: "+reason);
        for(double v:*list) if(!(v>0)) return fail(why,"Seed volumes must be positive");
        next.seedVolumes[id]=value;
    } else if(field.startsWith("derived:")) {
        const auto id=field.mid(8); const auto *f=shape(id); if(!f) return fail(why,"Not a FluidShape: "+id);
        if(value=="1") { if(f->dims.value("shape","drop")!="drop") return fail(why,"A split sleeve derives from a Drop family"); next.derived[regimeDerivedName(id)]="split:"+id; }
        else next.derived.remove(regimeDerivedName(id));
    } else if(field.startsWith("event:")) {
        const auto name=field.mid(6); if(!regimeEventNames().contains(name)) return fail(why,"Unknown event: "+name);
        if(value=="1") next.events.remove(name); else next.events[name]=false;   // absent = on
    } else return fail(why,"Unknown regime field: "+field);
    s=next; return true;
}
RegimeRunEstimate regimeRunEstimate(const RegimeSettings &s,int budgetPoints)
{
    RegimeRunEstimate e; const auto jobs=Mcp::regimeJobs(s,&e.why); if(!e.why.isEmpty()) return e;
    e.jobs=jobs.size(); if(!e.jobs) { e.why="Choose at least one family"; return e; }
    e.points=Mcp::regimeEstimate(s,e.jobs,&e.why); if(!e.why.isEmpty()) return e;
    e.overBudget=e.points>budgetPoints; return e;
}
bool regimeProgressUpdate(QVector<RegimeProgressRow> &rows,const QString &message)
{
    static const QRegularExpression running("^(\\S*) (\\S+) theta (\\S+) V\\* (\\S+) points (\\d+)$"),done("^(\\S*) (\\S+) theta (\\S+) done points (\\d+) boundaries (\\d+)$");
    auto m=running.match(message); const bool finished=!m.hasMatch(); if(finished) m=done.match(message);
    if(!m.hasMatch()) return false;
    const double theta=m.captured(3).toDouble(); RegimeProgressRow *row=nullptr;
    for(auto &r:rows) if(r.geometry==m.captured(1)&&r.family==m.captured(2)&&r.theta==theta) row=&r;
    if(!row) { rows.append({m.captured(1),m.captured(2),theta}); row=&rows.last(); }
    if(finished) { row->done=true; row->points=m.captured(4).toInt(); row->boundaries=m.captured(5).toInt(); }
    else if(!row->done) { row->v=m.captured(4).toDouble(); row->haveV=true; row->points=m.captured(5).toInt(); }
    return true;
}
QVector<RegimeProgressRow> regimeProgressFromTables(const QVector<RegimePoint> &points,const QVector<RegimeBoundary> &boundaries)
{
    QVector<RegimeProgressRow> rows;
    const auto row=[&](const QString &g,const QString &f,double t)->RegimeProgressRow & { for(auto &r:rows) if(r.geometry==g&&r.family==f&&r.theta==t) return r; rows.append({g,f,t}); rows.last().done=true; return rows.last(); };
    for(const auto &p:points) { auto &r=row(p.geometry,p.family,p.theta); ++r.points; if(!r.haveV||p.v>r.v) { r.v=p.v; r.haveV=true; } }
    for(const auto &b:boundaries) ++row(b.geometry,b.family,b.theta).boundaries;
    return rows;
}
}
