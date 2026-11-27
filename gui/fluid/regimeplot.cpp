#include "regimeplot.h"
#include "../theme.h"
#include "../criticalplot.h"
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <cmath>
namespace Fluid {
namespace {
QString number(double x) { return QString::number(x,'g',6); }
// Ticks at 1, 2 or 5 times a power of ten, about `count` of them.
QVector<double> ticks(double lo,double hi,int count)
{
    const double raw=(hi-lo)/std::max(1,count),power=std::pow(10.0,std::floor(std::log10(raw))); double step=power;
    for(double f:{1.0,2.0,5.0,10.0}) if(f*power>=raw) { step=f*power; break; }
    QVector<double> out; for(double t=std::ceil(lo/step)*step;t<=hi+1e-9*step;t+=step) out.append(std::abs(t)<1e-12*step?0:t); return out;
}
}
RegimePlot::RegimePlot(QWidget *parent):QWidget(parent)
{
    setObjectName("regimeMapPlot"); setMouseTracking(true); setMinimumSize(360,260); setAccessibleName("Regime map: x V*, y contact angle");
}
void RegimePlot::setData(const QVector<RegimePoint> &p,const QVector<RegimeBoundary> &b,const QVector<RegimeWinner> &w,const QString &geometry)
{
    points.clear(); for(const auto &x:p) if(x.geometry==geometry) points.append(x);
    plot=regimePlotModel(p,b,w,geometry); chosen={}; layoutArea(); update();
}
void RegimePlot::setFamilyNames(const QMap<QString,QString> &n) { names=n; update(); }
void RegimePlot::setOverlay(const QVector<QVector<QPointF>> &lines,const QString &label) { overlay=lines; overlayLabel=label; update(); }
void RegimePlot::setColouring(Colouring c) { colourBy=c; update(); }
const RegimePoint *RegimePlot::cellPoint(const RegimeCell &c) const
{
    for(const auto &p:points) if(p.family==c.family&&p.theta==c.theta&&std::abs(p.v-c.v)<=1e-9*std::max(1.0,std::abs(c.v))) return &p;
    return nullptr;
}
namespace {
Critical::PointType pointType(const RegimePoint &p) { return Critical::rowType(p.negative,p.neutral,p.lambdaMin); }
QString pointTypeText(const RegimePoint &p)
{
    const auto type=pointType(p);
    QString text=type==Critical::PointType::Saddle?QString("Saddle, index %1").arg(p.negative):type==Critical::PointType::Unknown?QString("not classified"):Critical::typeName(type);
    if(std::isfinite(p.lambdaMin)) text+=", λ_min "+QString::number(p.lambdaMin,'g',4);
    return text;
}
}
QString RegimePlot::familyName(const QString &id) const { return names.value(id,id); }
void RegimePlot::layoutArea() { plot.area=QRectF(rect()).adjusted(56,28,-16,-70); }
void RegimePlot::resizeEvent(QResizeEvent *) { layoutArea(); }
QString RegimePlot::tip(const RegimeHit &h) const
{
    if(h.boundary>=0) { const auto &l=plot.boundaries[h.boundary]; return familyName(l.family)+" boundary: "+l.cause; }
    if(h.band>=0) {
        const auto &b=plot.bands[h.band]; QString text=QString("%1 exists at θ %2°: V* %3 to %4").arg(familyName(b.family),number(b.theta),number(b.vLow),number(b.vHigh));
        if(colourBy==Colouring::PointType) {
            QMap<QString,int> counts; for(const auto &p:points) if(p.family==b.family&&p.theta==b.theta) ++counts[pointType(p)==Critical::PointType::Unknown?QString("not classified"):Critical::typeName(pointType(p))];
            QStringList parts; for(auto i=counts.cbegin();i!=counts.cend();++i) parts<<QString("%1 %2").arg(i.value()).arg(i.key());
            if(!parts.isEmpty()) text+="\nPoint types: "+parts.join(", ");
        }
        return text;
    }
    if(h.cell<0) return {};
    const auto &c=plot.cells[h.cell]; QStringList lines{QString("θ %1°, V* %2").arg(number(c.theta),number(c.v)),"Winner: "+c.cls+(c.tie?" (tie with "+c.runnerUp+")":QString())};
    // Classes and energies of the branches with a point at this cell (engine values).
    for(const auto &p:points) if(p.theta==c.theta&&std::abs(p.v-c.v)<=1e-9*std::max(1.0,std::abs(c.v))) lines<<QString("%1 (%2): E %3; %4").arg(p.cls,familyName(p.family),QString::number(p.energy,'g',10),pointTypeText(p));
    if(!c.runnerUp.isEmpty()&&!c.tie) lines<<"Runner-up "+c.runnerUp+", margin "+QString::number(c.margin,'g',4);
    lines<<"Class labels are advisory; energies come from engine records.";
    return lines.join('\n');
}
void RegimePlot::mouseMoveEvent(QMouseEvent *e)
{
    const auto h=plot.hit(e->position()); const auto text=tip(h);
    if(text.isEmpty()) QToolTip::hideText(); else QToolTip::showText(e->globalPosition().toPoint(),text,this);
}
void RegimePlot::mousePressEvent(QMouseEvent *e)
{
    if(e->button()!=Qt::LeftButton) return;
    chosen=plot.hit(e->position()); clicked=plot.toData(e->position()); update(); if(onSelect) onSelect(chosen);
}
void RegimePlot::paintEvent(QPaintEvent *)
{
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    const bool dark=Theme::current()==Theme::Scheme::Dark; const auto &t=Theme::tokens(Theme::current());
    p.fillRect(rect(),palette().base()); const QRectF a=plot.area;
    const bool byType=colourBy==Colouring::PointType;
    p.setPen(t.text); p.drawText(QRectF(8,4,width()-16,20),Qt::AlignLeft|Qt::AlignVCenter,byType?(plot.cells.isEmpty()?"Point type of each accepted point (Hessian at the point)":"Point type of the least-energy branch"):plot.cells.isEmpty()?"Existence by family (no winners yet)":"Least-energy class");
    if(plot.cells.isEmpty()&&plot.bands.isEmpty()) { p.setPen(t.mutedText); p.drawText(a,Qt::AlignCenter,"Run a regime map to see cells"); return; }
    // Recessive grid and axes.
    p.setPen(QPen(t.gridMinor,1)); const auto xt=ticks(plot.range.left(),plot.range.right(),6),yt=ticks(plot.range.top(),plot.range.bottom(),5);
    for(double x:xt) p.drawLine(plot.toScreen({x,plot.range.top()}),plot.toScreen({x,plot.range.bottom()}));
    for(double y:yt) p.drawLine(plot.toScreen({plot.range.left(),y}),plot.toScreen({plot.range.right(),y}));
    const auto box=[&](QRectF data){ return QRectF(plot.toScreen(data.topLeft()),plot.toScreen(data.bottomRight())).normalized(); };
    // Cells with a 2 px surface gap; ties hatched; the class mark is the secondary encoding.
    for(int i=0;i<plot.cells.size();++i) {
        const auto &c=plot.cells[i]; const auto r=box(c.rect).adjusted(1,1,-1,-1);
        const auto *winner=byType?cellPoint(c):nullptr;
        const auto type=winner?pointType(*winner):Critical::PointType::Unknown;
        const auto fill=byType?Critical::typeColor(type,dark):regimeClassColor(c.cls,dark);
        p.fillRect(r,fill);
        if(byType) {
            if(r.width()>=18&&r.height()>=12) { p.setPen(Theme::readableOn(fill)); auto f=font(); f.setPointSizeF(std::max(6.0,f.pointSizeF()-1)); p.setFont(f); p.drawText(r,Qt::AlignCenter,Critical::typeMark(type,winner?winner->negative:0)); p.setFont(font()); }
            if(chosen.cell==i) { p.setPen(QPen(t.text,2)); p.drawRect(r); }
            continue;
        }
        if(c.tie) { p.save(); p.setClipRect(r); p.setPen(QPen(regimeClassColor(c.runnerUp,dark),2)); for(double x=r.left()-r.height();x<r.right();x+=6) p.drawLine(QPointF(x,r.bottom()),QPointF(x+r.height(),r.top())); p.restore(); }
        if(r.width()>=18&&r.height()>=12) { p.setPen(Theme::readableOn(fill)); auto f=font(); f.setPointSizeF(std::max(6.0,f.pointSizeF()-1)); p.setFont(f); p.drawText(r,Qt::AlignCenter,regimeClassMark(c.cls)); p.setFont(font()); }
        if(chosen.cell==i) { p.setPen(QPen(t.text,2)); p.drawRect(r); }
    }
    for(int i=0;i<plot.bands.size();++i) {
        const auto &b=plot.bands[i]; auto r=box(b.rect).adjusted(0,1,0,-1); if(r.width()<4) r.adjust(-2,0,2,0);
        auto fill=regimeClassColor(regimeClassOrder().value(plot.legend.indexOf(b.family),"?"),dark); if(byType) fill.setAlphaF(0.25);
        p.setPen(Qt::NoPen); p.setBrush(fill); p.drawRoundedRect(r,4,4);
        if(chosen.band==i) { p.setBrush(Qt::NoBrush); p.setPen(QPen(t.text,2)); p.drawRoundedRect(r,4,4); }
    }
    // D-241: in the existence stage, each accepted point as a dot of its type.
    if(byType&&plot.cells.isEmpty()) for(const auto &q:points) {
        // The dot sits in its family's lane of the theta row, not on the row's centre line.
        double lane=q.theta; for(const auto &b:plot.bands) if(b.family==q.family&&b.theta==q.theta) { lane=b.rect.center().y(); break; }
        const auto type=pointType(q); const auto at=plot.toScreen({q.v,lane});
        if(!a.adjusted(-6,-6,6,6).contains(at)) continue;
        p.setPen(QPen(t.text,1)); p.setBrush(Critical::typeColor(type,dark)); p.drawEllipse(at,4.5,4.5);
        if(type==Critical::PointType::Saddle) { p.setPen(QPen(Theme::readableOn(Critical::typeColor(type,dark)),1.4)); p.drawLine(at+QPointF(-2.5,0),at+QPointF(2.5,0)); }
    }
    // Existence boundaries: dashed per family, cause label at the line's end.
    for(int i=0;i<plot.boundaries.size();++i) {
        const auto &l=plot.boundaries[i]; QPainterPath path; for(int k=0;k<l.points.size();++k) { const auto s=plot.toScreen(l.points[k]); if(k) path.lineTo(s); else path.moveTo(s); }
        QPen pen(chosen.boundary==i?t.accent:t.text,chosen.boundary==i?3:2,Qt::DashLine); p.setPen(pen); p.setBrush(Qt::NoBrush); p.drawPath(path);
        for(const auto &q:l.points) p.drawEllipse(plot.toScreen(q),2.5,2.5);
        if(!l.points.isEmpty()) { p.setPen(t.text); const auto end=plot.toScreen(l.points.last()); const bool left=end.x()+144>a.right()||(l.points.size()>0&&l.points.last().x()<plot.range.center().x()); p.drawText(left?QRectF(end.x()-144,end.y()-16,140,14):QRectF(end.x()+4,end.y()-16,140,14),(left?Qt::AlignRight:Qt::AlignLeft)|Qt::AlignVCenter,l.cause); }
    }
    if(!overlay.isEmpty()) {
        p.setPen(QPen(t.warning,2,Qt::DotLine)); p.setBrush(Qt::NoBrush);
        for(const auto &line:overlay) { QPainterPath path; for(int k=0;k<line.size();++k) { const auto s=plot.toScreen(line[k]); if(k) path.lineTo(s); else path.moveTo(s); } p.drawPath(path); }
    }
    p.setPen(t.mutedText); p.setBrush(Qt::NoBrush); p.drawRect(a);
    p.setPen(t.text);
    for(double x:xt) { const auto s=plot.toScreen({x,plot.range.top()}); p.drawText(QRectF(s.x()-30,a.bottom()+2,60,16),Qt::AlignHCenter|Qt::AlignTop,number(x)); }
    for(double y:yt) { const auto s=plot.toScreen({plot.range.left(),y}); p.drawText(QRectF(2,s.y()-8,a.left()-6,16),Qt::AlignRight|Qt::AlignVCenter,number(y)); }
    p.drawText(QRectF(a.left(),a.bottom()+18,a.width(),16),Qt::AlignHCenter,"V*");
    p.save(); p.translate(12,a.center().y()); p.rotate(-90); p.drawText(QRectF(-60,-8,120,16),Qt::AlignCenter,"θ [deg]"); p.restore();
    // Legend below the axis label; text in text ink, swatch carries identity.
    double x=a.left(); const double y=a.bottom()+38;
    auto entries=byType?QStringList{"Minimum","Saddle","Marginal","Not classified"}:plot.legend; if(!overlay.isEmpty()) entries.append("trace: "+overlayLabel);
    const QMap<QString,Critical::PointType> legendType{{"Minimum",Critical::PointType::Minimum},{"Saddle",Critical::PointType::Saddle},{"Marginal",Critical::PointType::Marginal},{"Not classified",Critical::PointType::Unknown}};
    for(int i=0;i<entries.size();++i) {
        const auto &e=entries[i]; const bool trace=e.startsWith("trace: "); const auto label=plot.cells.isEmpty()&&!trace&&!byType?familyName(e):e;
        const int w=fontMetrics().horizontalAdvance(label)+30; if(x+w>a.right()&&x>a.left()) break;
        const QRectF sw(x,y+2,14,10);
        if(trace) { p.setPen(QPen(t.warning,2,Qt::DotLine)); p.drawLine(sw.left(),sw.center().y(),sw.right(),sw.center().y()); }
        else if(byType) p.fillRect(sw,Critical::typeColor(legendType.value(e),dark));
        else if(e=="Tie") { p.setPen(QPen(t.text,1)); for(int k=0;k<3;++k) p.drawLine(QPointF(sw.left()+k*5,sw.bottom()),QPointF(sw.left()+k*5+6,sw.top())); }
        else p.fillRect(sw,regimeClassColor(plot.cells.isEmpty()?regimeClassOrder().value(i,"?"):e,dark));
        p.setPen(t.text); p.drawText(QRectF(x+18,y,w-18,14),Qt::AlignLeft|Qt::AlignVCenter,label); x+=w;
    }
}
}
