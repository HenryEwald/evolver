#include "reportscales.h"
#include "profiles.h"
#include "sketchsolver.h"
#include "spline.h"
#include <QRegularExpression>
#include <cmath>

namespace Fluid {
namespace {
double cross2(QPointF a,QPointF b){return a.x()*b.y()-a.y()*b.x();}
double loopArea(const QVector<ProfileSegment> &loop){
    double result=0;
    for(const auto &s:loop){
        if(s.kind==EntityKind::Line)result+=cross2(s.a,s.b)/2;
        else if(s.kind==EntityKind::Ellipse)result+=(s.ccw?1:-1)*M_PI*s.radius*s.minor;
        else if(s.kind==EntityKind::Spline){for(int i=0;i+3<s.ctrl.size();i+=4)result+=cubicAreaTerm({s.ctrl[i],s.ctrl[i+1],s.ctrl[i+2],s.ctrl[i+3]});}
        else result+=(cross2(s.centre,s.b-s.a)+s.radius*s.radius*profileSweep(s))/2;
    }
    return result;
}
// Prune open branches on a temporary sketch, leaving its closed profiles.
void excludeOpen(Sketch &s){
    bool changed=true;
    while(changed){
        changed=false;QMap<int,int> degree;
        for(const auto &e:s.entities)if(!e.construction&&e.kind!=EntityKind::Circle&&e.kind!=EntityKind::Ellipse){++degree[e.a];++degree[e.b];}
        for(auto &e:s.entities)if(!e.construction&&e.kind!=EntityKind::Circle&&e.kind!=EntityKind::Ellipse&&(degree[e.a]==1||degree[e.b]==1)){e.construction=true;changed=true;}
    }
}
}
QMap<QString,double> sketchMeasures(const FluidDesign &d,QStringList *errors){
    QMap<QString,double> result;QStringList why;const Evaluator evaluator(d);
    if(!evaluator.diagnostics().isEmpty()){if(errors)*errors=evaluator.diagnostics();return {};}
    for(auto sketch:d.sketches){
        if(solve(sketch,evaluator).status==SketchStatus::Conflicting){why<<sketch.name+": conflicting sketch dimensions";continue;}
        excludeOpen(sketch);QStringList notes;const auto closed=profiles(sketch,&notes);
        if(!notes.isEmpty()){for(const auto &note:notes)why<<sketch.name+": "+note;continue;}
        if(closed.isEmpty())continue;
        QString name=sketch.name.toLower();name.replace(QRegularExpression("[^a-z0-9_]+"),"_");
        if(!name.isEmpty()&&name[0].isDigit())name.prepend("s_");
        const QString areaName="area_"+name,perimeterName="perimeter_"+name;
        if(result.contains(areaName)){why<<"duplicate sketch measure name "+areaName;continue;}
        double area=0,perimeter=0;
        for(const auto &profile:closed){area+=loopArea(profile.outer);for(const auto &hole:profile.holes)area+=loopArea(hole);for(const auto &segment:profile.outer)perimeter+=segmentLength(segment);}
        // Sketch coordinates already use design length units, before SI embedding.
        if(!std::isfinite(area)||!std::isfinite(perimeter)||!(area>0)||!(perimeter>0)){why<<sketch.name+": invalid profile measures";continue;}
        result[areaName]=area;result[perimeterName]=perimeter;
    }
    if(errors)*errors=why;
    return why.isEmpty()?result:QMap<QString,double>{};
}
FluidDesign withMeasureParameters(const FluidDesign &d,const QMap<QString,double> &measures){
    auto result=d;
    for(auto it=measures.cbegin();it!=measures.cend();++it)result.parameters.append({Authoring::newAuthorId(),it.key(),QString::number(it.value(),'g',17),false});
    return result;
}
std::optional<double> reportScaleLength(const FluidDesign &d,QString *why){
    if(d.reportScales.isDefault()){if(why)*why="no report scale length is set";return {};}
    QStringList errors;const auto measures=sketchMeasures(d,&errors);
    if(!errors.isEmpty()){if(why)*why=errors.join("; ");return {};}
    const Evaluator evaluator(withMeasureParameters(d,measures));
    const auto length=evaluator.length(d.reportScales.length,why);if(!length)return {};
    if(!(*length>0)||!std::isfinite(*length)){if(why)*why="report scale length must be positive and finite";return {};}
    return length;
}
}
