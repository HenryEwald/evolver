#include "sweepplot.h"
#include "../theme.h"
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <cmath>
namespace Fluid {
namespace {
QString seriesLabel(const SweepRow &r) {
    return r.seed+" / "+r.start+" (Bo="+QString::number(r.bond,'g',17)+")"+(r.postPush?QString():" — baseline");
}
bool incomplete(const QString &state) {
    return state.startsWith("pending")||state.contains("missing audit")||state.startsWith("stopped");
}
QPointF marker(QPainter &p,QPointF centre,int index,QColor color,bool hollow,bool baseline=false) {
    const double radius=baseline?3:hollow?9:6;
    p.setPen(QPen(color,hollow?5:1.5));p.setBrush(hollow?QBrush(Qt::NoBrush):QBrush(color));
    if(baseline){p.drawEllipse(centre,radius,radius);return centre;}
    QPolygonF polygon;const int sides=3+index%6;
    const double angle=-std::acos(-1.0)/2+(index/6)*0.23;
    for(int i=0;i<sides;++i)polygon.append(centre+QPointF(std::cos(angle+2*std::acos(-1.0)*i/sides),std::sin(angle+2*std::acos(-1.0)*i/sides))*radius);
    p.drawPolygon(polygon);
    return hollow?(polygon[0]+polygon[1])*0.5:centre;
}
}
static const QString rangeCaption=QStringLiteral("Valid post-push ranges; hollow = failed; amber = incomplete");
SweepPlot::SweepPlot(QWidget *parent):QWidget(parent)
{
    setObjectName("fluidSweepPlot");setAccessibleName("Fluid sweep plot");
    setMinimumHeight(180);
    setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
    setToolTip("Engine output in model units. Drawing sends no command. Band shows the observed range across starts, not an error bound.");
}
void SweepPlot::setRows(const QVector<SweepRow> &rows,int which)
{
    samples=rows;column=which;model=sweepPlotModel(rows,column);labels.clear();
    for(const auto &r:rows)if(r.seam) {
        const auto label=seriesLabel(r);if(!labels.contains(label))labels.append(label);
    }
    legendSize();update();
}
void SweepPlot::setLengthUnitLabel(const QString &label) { seamPresentation=true;lengthUnit=label=="RD"?label:"model length";legendSize();update(); }
QString SweepPlot::ordinateLabel() const {
    const QStringList names{"Liquid centroid x","Liquid centroid y","Liquid centroid z","Gas centroid x","Gas centroid y","Gas centroid z","Energy"};
    return names.value(column)+" ["+(column==6?QString("model energy"):lengthUnit)+"]";
}
int SweepPlot::captionHeight() const {
    return qMax(32,fontMetrics().boundingRect(QRect(0,0,qMax(1,width()-16),10000),Qt::TextWordWrap,rangeCaption).height());
}
void SweepPlot::legendSize() {
    legendHeight=0;
    for(const auto &label:labels)legendHeight+=qMax(18,fontMetrics().boundingRect(QRect(0,0,qMax(80,width()-42),10000),Qt::TextWordWrap,label).height()+4);
    const int needed=labels.isEmpty()?(seamPresentation?300:180):qMax(300,222+captionHeight()+legendHeight);
    if(minimumHeight()!=needed)setMinimumHeight(needed);
}
void SweepPlot::resizeEvent(QResizeEvent *event) { QWidget::resizeEvent(event);legendSize(); }
void SweepPlot::paintSeam(QPainter &p)
{
    const auto &t=Theme::tokens(Theme::current());
    markers.clear();drawnLabels.clear();setProperty("ordinateLabel",ordinateLabel());
    p.setPen(t.text);p.drawText(8,18,ordinateLabel());
    // FIX-456: what follows starts below the wrapped height of this text.
    const QRectF caption(8,24,qMax(1,width()-16),captionHeight());p.drawText(caption,Qt::TextWordWrap,rangeCaption);
    setProperty("captionRect",caption);setProperty("emptyRect",QVariant());
    double xmin=INFINITY,xmax=-INFINITY,ymin=INFINITY,ymax=-INFINITY;
    auto value=[&](const SweepRow &r) {
        const double v[]={r.liquidCentroid.x,r.liquidCentroid.y,r.liquidCentroid.z,r.gasCentroid.x,r.gasCentroid.y,r.gasCentroid.z,r.energy};
        return column>=0&&column<7?v[column]:NAN;
    };
    for(const auto &r:samples)if(r.seam&&std::isfinite(r.value)&&std::isfinite(value(r))) {
        xmin=qMin(xmin,r.value);xmax=qMax(xmax,r.value);ymin=qMin(ymin,value(r));ymax=qMax(ymax,value(r));
    }
    if(!std::isfinite(xmin)){
        const QRectF empty(8,caption.bottom()+6,caption.width(),qMax(1.,height()-caption.bottom()-6));
        QRectF drawn;p.drawText(empty,Qt::TextWordWrap,"Run a seed sweep to collect samples",&drawn);setProperty("emptyRect",drawn);return;
    }
    const double xlow=xmin,xhigh=xmax,ylow=ymin,yhigh=ymax;
    if(xmin==xmax){xmin-=.05;xmax+=.05;}else {const auto pad=.06*(xmax-xmin);xmin-=pad;xmax+=pad;}
    if(ymin==ymax){ymin-=.5;ymax+=.5;}else {const auto pad=.12*(ymax-ymin);ymin-=pad;ymax+=pad;}
    const QRectF area=QRectF(rect()).adjusted(58,34+captionHeight(),-12,-48-legendHeight);
    auto point=[&](double x,double y){return QPointF(area.left()+area.width()*(x-xmin)/(xmax-xmin),area.bottom()-area.height()*(y-ymin)/(ymax-ymin));};
    p.setBrush(Qt::NoBrush);p.setPen(t.border);p.drawRect(area);
    for(int begin=0;begin<model.bands.size();) {
        int end=begin+1;
        while(end<model.bands.size()&&model.bands[end].bond==model.bands[begin].bond&&model.bands[end].segment==model.bands[begin].segment)++end;
        QPainterPath path;path.moveTo(point(model.bands[begin].value,model.bands[begin].low));
        for(int i=begin;i<end;++i)path.lineTo(point(model.bands[i].value,model.bands[i].low));
        for(int i=end-1;i>=begin;--i)path.lineTo(point(model.bands[i].value,model.bands[i].high));
        path.closeSubpath();auto fill=t.accent;fill.setAlphaF(.15);p.fillPath(path,fill);p.setPen(QPen(t.accent,1.5));p.drawPath(path);
        for(int i=begin;i<end;++i) {
            const auto &b=model.bands[i];p.drawLine(point(b.value,b.low),point(b.value,b.high));
            if(b.low==b.high)p.drawEllipse(point(b.value,b.low),8,8);
        }
        begin=end;
    }
    p.setBrush(Qt::NoBrush);p.setPen(QPen(t.finish,1.5));
    for(const auto &s:model.series) {
        QPainterPath path;for(int i=0;i<s.points.size();++i) {
            auto v=point(s.points[i].x(),s.points[i].y());if(i)path.lineTo(v);else path.moveTo(v);
        }
        p.drawPath(path);
    }
    QSet<QString> unresolved;
    for(int i=0;i<samples.size();++i) {
        const auto &r=samples[i];if(!r.seam||!std::isfinite(r.value)||!std::isfinite(value(r)))continue;
        const auto state=sweepDisplayState(r);const bool pending=incomplete(state),bad=state!="valid";
        const bool baseline=!r.postPush&&!bad;const auto color=pending?t.warning:bad?t.error:baseline?t.mutedText:t.finish;
        const auto centre=point(r.value,value(r));const auto label=seriesLabel(r);const int index=qMax(0,int(labels.indexOf(label)));
        const auto probe=marker(p,centre,index,color,bad&&!pending,baseline);
        markers.append({centre,probe,i,state,label,color,bad&&!pending});
        bool ranged=false;for(const auto &band:model.bands)ranged|=band.value==r.value&&band.bond==r.bond;
        const auto key=QString::number(r.bond,'g',17)+","+QString::number(r.value,'g',17);
        if(!ranged&&!unresolved.contains(key)) {
            unresolved.insert(key);p.save();p.setPen(t.warning);p.translate(point(r.value,ymin)+QPointF(0,-4));p.rotate(-90);
            p.drawText(0,-3,"unresolved");p.restore();
        }
    }
    p.setPen(t.mutedText);p.drawText(QRectF(2,area.top(),54,20),Qt::AlignLeft,QString::number(yhigh,'g',5));
    p.drawText(QRectF(2,area.bottom()-20,54,20),Qt::AlignLeft,QString::number(ylow,'g',5));
    p.drawText(QRectF(58,area.bottom()+5,width()-70,34),Qt::AlignLeft,QString::number(xlow,'g',4)+" .. "+QString::number(xhigh,'g',4)+"  Liquid fill fraction");
    int y=height()-legendHeight;
    for(int i=0;i<labels.size();++i) {
        drawnLabels.append(labels[i]);
        bool valid=false,pending=false,baseline=labels[i].endsWith(" — baseline");
        for(const auto &r:samples)if(seriesLabel(r)==labels[i]) {
            valid|=sweepDisplayState(r)=="valid"&&r.audit.has_value();pending|=incomplete(sweepDisplayState(r));
        }
        const auto color=valid?(baseline?t.mutedText:t.finish):pending?t.warning:t.error;
        marker(p,{17.,double(y+8)},i,color,!valid&&!pending,baseline&&valid);
        p.setPen(t.text);const int height=qMax(18,fontMetrics().boundingRect(QRect(0,0,qMax(80,width()-42),10000),Qt::TextWordWrap,labels[i]).height()+4);
        p.drawText(QRect(30,y,width()-36,height),Qt::AlignLeft|Qt::TextWordWrap,labels[i]);y+=height;
    }
}
void SweepPlot::paintEvent(QPaintEvent *)
{
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(),palette().base());drawn=model;
    markers.clear();drawnLabels.clear();
    if(!labels.isEmpty()||seamPresentation){paintSeam(p);return;}
    p.setPen(palette().text().color());
    const QStringList labels{"Liquid centroid x","Liquid centroid y","Liquid centroid z","Gas centroid x","Gas centroid y","Gas centroid z","Energy"};
    p.drawText(8,18,labels.value(column)+" (model units)");
    if(model.series.isEmpty()) { p.drawText(8,42,"Run a sweep to collect samples");return; }
    double xmin=INFINITY,xmax=-INFINITY,ymin=INFINITY,ymax=-INFINITY;
    for(const auto &s:model.series)for(auto v:s.points) { xmin=qMin(xmin,v.x());xmax=qMax(xmax,v.x());ymin=qMin(ymin,v.y());ymax=qMax(ymax,v.y()); }
    const double xlow=xmin,xhigh=xmax,ylow=ymin,yhigh=ymax;
    if(xmin==xmax){xmin-=0.5;xmax+=0.5;}if(ymin==ymax){ymin-=0.5;ymax+=0.5;}
    const QRectF area=QRectF(rect()).adjusted(65,30,-15,-48);
    auto point=[&](double x,double y){return QPointF(area.left()+area.width()*(x-xmin)/(xmax-xmin),area.bottom()-area.height()*(y-ymin)/(ymax-ymin));};
    p.setPen(palette().mid().color());p.drawRect(area);
    if(!model.bands.isEmpty()) {
        auto color=palette().highlight().color();color.setAlpha(45);
        for (int begin=0;begin<model.bands.size();) {
            int end=begin+1;
            while (end<model.bands.size() && model.bands[end].bond==model.bands[begin].bond &&
                   model.bands[end].segment==model.bands[begin].segment) ++end;
            QPainterPath band;band.moveTo(point(model.bands[begin].value,model.bands[begin].low));
            for(int i=begin;i<end;++i)band.lineTo(point(model.bands[i].value,model.bands[i].low));
            for(int i=end-1;i>=begin;--i)band.lineTo(point(model.bands[i].value,model.bands[i].high));
            band.closeSubpath();p.fillPath(band,color);
            for(int i=begin;i<end;++i){const auto &b=model.bands[i];p.setPen(color.darker());
                if(b.low==b.high)p.drawEllipse(point(b.value,b.low),3,3);
                else p.drawLine(point(b.value,b.low),point(b.value,b.high));}
            begin=end;
        }
    }
    QVector<QColor> colors;
    for(int i=0;i<model.series.size();++i) {
        const auto &s=model.series[i];const QColor color=QColor::fromHsv((210+i*79)%360,180,190);
        p.setPen(QPen(color,2));QPainterPath path;
        for(int k=0;k<s.points.size();++k) { const auto v=point(s.points[k].x(),s.points[k].y());if(k)path.lineTo(v);else path.moveTo(v);p.drawEllipse(v,3,3); }
        p.drawPath(path);colors.append(color);
    }
    p.setPen(palette().text().color());
    p.drawText(QRectF(2,area.top(),60,20),Qt::AlignLeft,QString::number(yhigh,'g',5));
    p.drawText(QRectF(2,area.bottom()-20,60,20),Qt::AlignLeft,QString::number(ylow,'g',5));
    p.drawText(QRectF(65,height()-44,width()-80,20),Qt::AlignLeft,QString::number(xlow,'g',5)+" .. "+QString::number(xhigh,'g',5)+" (swept value)");
    int legendX=8;
    for(int i=0;i<model.series.size();++i){p.setPen(colors[i]);p.drawText(legendX,height()-5,model.series[i].start);legendX+=p.fontMetrics().horizontalAdvance(model.series[i].start)+18;}
}
}
