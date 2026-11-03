#include "regimeview.h"
#include <QMap>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
QStringList csvFields(const QString &line)
{
    QStringList out; QString field; bool quoted=false;
    for(int i=0;i<line.size();++i) {
        const QChar c=line[i];
        if(quoted) { if(c=='"'&&i+1<line.size()&&line[i+1]=='"') { field+='"'; ++i; } else if(c=='"') quoted=false; else field+=c; }
        else if(c=='"') quoted=true; else if(c==',') { out.append(field.trimmed()); field.clear(); } else field+=c;
    }
    out.append(field.trimmed()); return out;
}
}
QVector<RegimeExistenceRow> regimeExistenceRows(const QVector<RegimePoint> &points,const QVector<RegimeBoundary> &boundaries,const QString &geometry)
{
    QVector<RegimeExistenceRow> rows;
    const auto row=[&](const QString &family,double theta)->RegimeExistenceRow & { for(auto &r:rows) if(r.family==family&&r.theta==theta) return r; RegimeExistenceRow r; r.family=family; r.theta=theta; rows.append(r); return rows.last(); };
    for(const auto &p:points) if(p.geometry==geometry) {
        auto &r=row(p.family,p.theta); if(!r.exists) { r.vLow=r.vHigh=p.v; r.exists=true; } else { r.vLow=std::min(r.vLow,p.v); r.vHigh=std::max(r.vHigh,p.v); } ++r.points;
    }
    for(const auto &b:boundaries) if(b.geometry==geometry&&b.cause=="no_seed") { auto &r=row(b.family,b.theta); if(!r.exists) r.lowCause=r.highCause="no_seed"; }
    for(auto &r:rows) {
        if(!r.exists) continue;
        double low=INFINITY,high=INFINITY;
        for(const auto &b:boundaries) {
            if(b.geometry!=geometry||b.family!=r.family||b.theta!=r.theta||!b.terminal||b.cause=="no_seed") continue;
            if(b.vFail<b.vOk) { const double d=std::abs(b.vOk-r.vLow); if(d<low) { low=d; r.lowCause=b.cause; } }
            else if(b.vFail>b.vOk) { const double d=std::abs(b.vOk-r.vHigh); if(d<high) { high=d; r.highCause=b.cause; } }
        }
        if(r.lowCause.isEmpty()) r.lowCause="range_end";
        if(r.highCause.isEmpty()) r.highCause="range_end";
    }
    std::stable_sort(rows.begin(),rows.end(),[](const auto &a,const auto &b){ return a.family!=b.family?a.family<b.family:a.theta<b.theta; });
    return rows;
}
QStringList regimeGeometryValues(const QVector<RegimePoint> &points,const QVector<RegimeBoundary> &boundaries,const QVector<RegimeWinner> &winners)
{
    QStringList out; const auto add=[&](const QString &g){ if(!out.contains(g)) out.append(g); };
    for(const auto &p:points) add(p.geometry);
    for(const auto &b:boundaries) add(b.geometry);
    for(const auto &w:winners) add(w.geometry);
    std::sort(out.begin(),out.end(),[](const QString &a,const QString &b){ bool x=false,y=false; const double u=a.toDouble(&x),v=b.toDouble(&y); return x&&y?u<v:a<b; });
    return out;
}
RegimeTrace regimeTraceFromCsv(const QByteArray &bytes)
{
    RegimeTrace t; auto lines=QString::fromUtf8(bytes).split(QRegularExpression("\\r?\\n"),Qt::SkipEmptyParts);
    if(lines.size()<2) { t.why="Trace has no rows"; return t; }
    const auto header=csvFields(lines.takeFirst()); int x=-1,y=-1,group=-1;
    for(int i=0;i<header.size();++i) {
        const auto h=header[i].toLower();
        if(y<0&&(h.contains("theta")||h.contains(QChar(0x03b8))||h.contains("angle")||h.contains("deg"))) y=i;
        else if(x<0&&(h.startsWith("v")||h.contains("volume"))) x=i;
        else if(group<0&&(h.contains("curve")||h.contains("series")||h.contains("branch")||h.contains("label"))) group=i;
    }
    if(x<0||y<0) { x=0; y=1; }
    QString current; bool open=false;
    for(const auto &line:lines) {
        const auto f=csvFields(line); bool a=false,b=false; const double vx=f.value(x).toDouble(&a),vy=f.value(y).toDouble(&b);
        const auto g=group>=0?f.value(group):QString();
        if(!a||!b||!std::isfinite(vx)||!std::isfinite(vy)) { open=false; continue; }
        if(!open||g!=current) { t.lines.append(QVector<QPointF>()); current=g; open=true; }
        t.lines.last().append(QPointF(vx,vy));
    }
    if(t.lines.isEmpty()) t.why="Trace has no numeric rows";
    return t;
}
int regimeNearestPoint(const QVector<RegimePoint> &points,const QString &geometry,const QString &family,double theta,double v)
{
    int best=-1; double d=INFINITY;
    for(int i=0;i<points.size();++i) {
        const auto &p=points[i]; if(p.geometry!=geometry||(!family.isEmpty()&&p.family!=family)) continue;
        const double e=std::abs(p.theta-theta)*1e6+std::abs(p.v-v); if(e<d) { d=e; best=i; }
    }
    return best;
}
}
