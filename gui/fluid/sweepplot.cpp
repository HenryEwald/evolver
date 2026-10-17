#include "sweepplot.h"
#include <QPainter>
#include <QPainterPath>
namespace Fluid {
SweepPlot::SweepPlot(QWidget *parent):QWidget(parent)
{
    setObjectName("fluidSweepPlot");setAccessibleName("Fluid sweep plot");
    setMinimumHeight(180);
    setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
    setToolTip("Engine output in model units. Drawing sends no command. Band shows the observed range across starts, not an error bound.");
}
void SweepPlot::setRows(const QVector<SweepRow> &rows,int which)
{
    column=which;model=sweepPlotModel(rows,column);update();
}
void SweepPlot::paintEvent(QPaintEvent *)
{
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(),palette().base());drawn=model;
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
