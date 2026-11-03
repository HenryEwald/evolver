#include "regimeplot.h"
#include <QMap>
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
// Cell edges: midpoints between neighbours; the ends extend half the nearest spacing.
QVector<QPair<double,double>> spans(QVector<double> values)
{
    std::sort(values.begin(),values.end()); values.erase(std::unique(values.begin(),values.end()),values.end());
    QVector<QPair<double,double>> out;
    for(int i=0;i<values.size();++i) {
        const double before=i>0?values[i]-values[i-1]:i+1<values.size()?values[i+1]-values[i]:1;
        const double after=i+1<values.size()?values[i+1]-values[i]:before;
        out.append({values[i]-before/2,values[i]+after/2});
    }
    return out;
}
QPair<double,double> span(const QVector<double> &values,const QVector<QPair<double,double>> &edges,double x)
{
    auto sorted=values; std::sort(sorted.begin(),sorted.end()); sorted.erase(std::unique(sorted.begin(),sorted.end()),sorted.end());
    const int i=int(std::lower_bound(sorted.begin(),sorted.end(),x)-sorted.begin()); return edges.value(i);
}
double segmentDistance(QPointF p,QPointF a,QPointF b)
{
    const QPointF d=b-a; const double len=QPointF::dotProduct(d,d);
    const double t=len>0?std::clamp(QPointF::dotProduct(p-a,d)/len,0.0,1.0):0; const QPointF q=a+t*d-p; return std::hypot(q.x(),q.y());
}
}
QStringList regimeClassOrder() { return {"Plug","Drop","Sleeve","Split sleeve","End-cap drop","Side drop","Bridge","Flat drop"}; }
QColor regimeClassColor(const QString &cls,bool dark)
{
    static const char *light[]={"#2a78d6","#eb6834","#1baf7a","#eda100","#e87ba4","#008300","#6250d6","#e34948"};
    static const char *night[]={"#3987e5","#d95926","#199e70","#c98500","#d55181","#008300","#9085e9","#e66767"};
    const int i=regimeClassOrder().indexOf(cls); if(i<0) return QColor(dark?"#6b6b66":"#a3a39e");
    return QColor(dark?night[i]:light[i]);
}
QString regimeClassMark(const QString &cls)
{
    static const QMap<QString,QString> marks{{"Plug","P"},{"Drop","D"},{"Sleeve","S"},{"Split sleeve","SS"},{"End-cap drop","ED"},{"Side drop","SD"},{"Bridge","B"},{"Flat drop","FD"},{"Free drop","F"}};
    return marks.value(cls,"?");
}
RegimePlotModel regimePlotModel(const QVector<RegimePoint> &points,const QVector<RegimeBoundary> &boundaries,const QVector<RegimeWinner> &winners,const QString &geometry)
{
    RegimePlotModel m; double x0=INFINITY,x1=-INFINITY,y0=INFINITY,y1=-INFINITY;
    const auto grow=[&](double x,double y){x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);};
    QVector<double> thetas,vs; QVector<RegimeWinner> mine;
    for(const auto &w:winners) if(w.geometry==geometry&&std::isfinite(w.v)&&std::isfinite(w.theta)) { mine.append(w); thetas.append(w.theta); vs.append(w.v); }
    QSet<QString> classes; bool tie=false;
    if(!mine.isEmpty()) {
        const auto rows=spans(thetas),columns=spans(vs);
        for(const auto &w:mine) {
            const auto r=span(thetas,rows,w.theta),c=span(vs,columns,w.v);
            RegimeCell cell{w.theta,w.v,QRectF(QPointF(c.first,r.first),QPointF(c.second,r.second)),w.cls,w.family,w.runnerUp,w.tie,w.margin,w.candidates};
            m.cells.append(cell); grow(c.first,r.first); grow(c.second,r.second); classes.insert(w.cls); tie|=w.tie;
        }
    } else {
        // Existence stage: per family and theta, the accepted range; rows split by family.
        QMap<QString,QMap<double,QPair<double,double>>> ranges; QStringList families;
        for(const auto &p:points) if(p.geometry==geometry&&std::isfinite(p.v)) {
            if(!families.contains(p.family)) families.append(p.family);
            thetas.append(p.theta); auto &r=ranges[p.family]; if(!r.contains(p.theta)) r[p.theta]={p.v,p.v}; else { r[p.theta].first=std::min(r[p.theta].first,p.v); r[p.theta].second=std::max(r[p.theta].second,p.v); }
        }
        const auto rows=spans(thetas); const int n=std::max<int>(1,families.size());
        for(int k=0;k<families.size();++k) for(auto i=ranges[families[k]].cbegin();i!=ranges[families[k]].cend();++i) {
            const auto r=span(thetas,rows,i.key()); const double h=(r.second-r.first)/n;
            RegimeBand b{families[k],i.key(),i.value().first,i.value().second,QRectF(QPointF(i.value().first,r.first+k*h),QPointF(i.value().second,r.first+(k+1)*h))};
            m.bands.append(b); grow(b.rect.left(),r.first); grow(b.rect.right(),r.second);
        }
        m.legend=families;
    }
    QMap<QPair<QString,QString>,QVector<QPointF>> lines; QVector<QPair<QString,QString>> order;
    for(const auto &b:boundaries) if(b.geometry==geometry&&b.terminal&&std::isfinite(b.vOk)&&std::isfinite(b.vFail)&&!(b.vOk==0&&b.vFail==0)) {
        // Lower (vFail < vOk) and upper limits are separate lines.
        const QPair<QString,QString> key{b.family,b.cause+(b.vFail<b.vOk?"|low":"|high")}; if(!lines.contains(key)) order.append(key);
        const QPointF p((b.vOk+b.vFail)/2,b.theta); lines[key].append(p); grow(p.x(),p.y());
    }
    for(const auto &key:order) { auto pts=lines[key]; std::stable_sort(pts.begin(),pts.end(),[](QPointF a,QPointF b){return a.y()<b.y();}); m.boundaries.append({key.first,key.second.section(QChar(0x7c),0,0),pts}); }
    if(!mine.isEmpty()) { for(const auto &cls:regimeClassOrder()) if(classes.contains(cls)) m.legend.append(cls); QStringList rest; for(const auto &c:classes) if(!regimeClassOrder().contains(c)) rest.append(c); rest.sort(); m.legend+=rest; if(tie) m.legend.append("Tie"); }
    if(!std::isfinite(x0)) { x0=0; x1=1; y0=0; y1=90; }
    if(x1==x0) { x0-=0.5; x1+=0.5; }
    if(y1==y0) { y0-=5; y1+=5; }
    m.range=QRectF(QPointF(x0,y0),QPointF(x1,y1));
    return m;
}
QPointF RegimePlotModel::toScreen(QPointF d) const
{
    return {area.left()+area.width()*(d.x()-range.left())/range.width(),area.bottom()-area.height()*(d.y()-range.top())/range.height()};
}
QPointF RegimePlotModel::toData(QPointF p) const
{
    return {range.left()+range.width()*(p.x()-area.left())/area.width(),range.top()+range.height()*(area.bottom()-p.y())/area.height()};
}
RegimeHit RegimePlotModel::hit(QPointF pixel) const
{
    RegimeHit h; if(area.isEmpty()) return h;
    double best=6.0;
    for(int i=0;i<boundaries.size();++i) {
        const auto &pts=boundaries[i].points;
        for(int k=0;k<pts.size();++k) { const double d=segmentDistance(pixel,toScreen(pts[k]),toScreen(pts[std::min<int>(k+1,pts.size()-1)])); if(d<=best) { best=d; h.boundary=i; } }
    }
    if(h.boundary>=0) return h;
    const auto d=toData(pixel);
    for(int i=0;i<cells.size();++i) if(cells[i].rect.contains(d)) { h.cell=i; return h; }
    for(int i=0;i<bands.size();++i) if(bands[i].rect.contains(d)) { h.band=i; return h; }
    return h;
}
}
