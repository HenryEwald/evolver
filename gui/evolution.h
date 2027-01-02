#pragma once
// Phase 13 - the evolution history plot.
//
// A pure view of samples the shell collected from state snapshots the engine
// already published. It owns no engine state, sends no command and computes no
// model value: painting it cannot change a solver setting or an iteration
// count. The acceptance run reads `drawn`, `low` and `high` to assert that what
// was drawn is exactly the published numbers.
#include "shell.h"
#include <QList>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QWidget>
#include <cmath>
#include <QPointer>
#include "plotaxis.h"
#include "motion.h"

// The history plot. A pure view: it owns no engine state, sends no command and
// holds only the samples the shell handed it.
class SolverPlot : public QWidget
{
public:
    enum Series { Energy, Scale, Residual };
    explicit SolverPlot(QWidget *parent=nullptr) : QWidget(parent)
    {
        setMinimumHeight(170);
        setObjectName("solverHistoryPlot");
        setAccessibleName("Evolution history plot");
        setToolTip("Values the engine published at its own boundaries. Drawing "
                   "this plot sends no command.");
    }
    void setSamples(const QList<Shell::SolverSample> *source) { samples=source; update(); }
    void setSeries(Series which) { series=which; update(); }
    Series currentSeries() const { return series; }
    // What the plot actually drew, so the acceptance run can assert it drew the
    // published numbers and nothing else.
    int drawn=0;
    double low=0,high=0;
    bool logScale=false;
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(),palette().base());
        painter.setPen(palette().mid().color());
        painter.drawRect(rect().adjusted(0,0,-1,-1));
        QList<double> points;
        if(samples) for(const auto &sample : *samples) {
            if(series==Residual && !sample.haveResidual) continue;
            const double v=series==Energy?sample.energy:
                           series==Scale?sample.scale:sample.residual;
            if(std::isfinite(v)) points << v;
        }
        drawn=points.size();
        const QString caption=series==Energy?"Total energy":
                              series==Scale?"Scale factor":"Volume residual";
        painter.setPen(palette().text().color());
        if(points.size()<2) {
            painter.drawText(rect().adjusted(8,6,-8,-6),Qt::AlignTop|Qt::AlignLeft,
                caption+": "+(points.isEmpty()?
                    QString("no published samples yet"):
                    QString("one sample; a plot needs two boundaries")));
            return;
        }
        low=high=points.first();
        for(double v : points) { low=qMin(low,v); high=qMax(high,v); }
        // A residual can be negative and spans many decades; a signed log
        // transform keeps it readable without inventing a value.
        logScale=series==Residual;
        auto transform=[this](double v) {
            if(!logScale) return v;
            const double a=std::fabs(v);
            const double s=a<=0?0.0:std::log10(a)+16.0;
            return v<0?-qMax(0.0,s):qMax(0.0,s);
        };
        double lo=transform(low),hi=transform(high);
        for(double v : points) { lo=qMin(lo,transform(v)); hi=qMax(hi,transform(v)); }
        if(hi-lo<1e-300) { hi=lo+1; lo-=1; }
        // D-310: values at the left, the boundary's number along the bottom.
        const int line=painter.fontMetrics().height();
        const int most=qBound(2,(height()-22-2*line)/(2*line),5);
        const double by=PlotAxis::step(lo,hi,most);
        QList<QPair<double,QString>> levels;
        if(logScale) for(int i=0;i<=2;++i) {
            const double s=lo+(hi-lo)*i/2,value=std::fabs(s)<1e-9?0.0:std::copysign(std::pow(10.0,std::fabs(s)-16),s);
            levels.append({s,QString::number(value,'e',1)});
        } else for(double v:PlotAxis::ticks(lo,hi,by)) levels.append({v,PlotAxis::label(v,by)});
        int wide=0;
        for(const auto &level:levels) wide=qMax(wide,painter.fontMetrics().horizontalAdvance(level.second));
        const QRectF area=QRectF(rect()).adjusted(wide+14,line+10,-12,-2*line-8);
        for(const auto &level:levels) {
            const double y=area.bottom()-area.height()*((level.first-lo)/(hi-lo));
            painter.setPen(palette().mid().color());
            painter.drawLine(QPointF(area.left(),y),QPointF(area.right(),y));
            painter.setPen(palette().text().color());
            painter.drawText(QRectF(6,y-line/2.0,wide,line),Qt::AlignRight|Qt::AlignVCenter,level.second);
        }
        const double each=qMax(1.0,PlotAxis::step(1,points.size(),5));
        QList<int> numbers{1};
        for(double v:PlotAxis::ticks(1,points.size(),each)) if(v>1+each*0.4) numbers<<int(std::lround(v));
        for(int number:numbers) {
            const double x=area.left()+area.width()*(number-1)/(points.size()-1);
            const double w=painter.fontMetrics().horizontalAdvance(QString::number(number))+4;
            painter.drawText(QRectF(qMin(x-w/2,width()-w-2),area.bottom()+3,w,line),Qt::AlignCenter,QString::number(number));
        }
        QPainterPath path;
        for(int i=0;i<points.size();++i) {
            const double x=area.left()+area.width()*
                (points.size()==1?0.5:double(i)/(points.size()-1));
            const double y=area.bottom()-area.height()*
                ((transform(points.at(i))-lo)/(hi-lo));
            if(i) path.lineTo(x,y); else path.moveTo(x,y);
        }
        painter.setPen(QPen(palette().highlight().color(),2));
        painter.drawPath(path);
        // D-252 S6: a sample that arrives gets a head dot with a one-shot ring
        // pulse (Full only); at rest the plot is drawn as before.
        const QPointF head=path.currentPosition();
        const int arrived=samples?int(samples->size()):0;
        if(arrived>seen && seen>0 && Motion::loops()) {
            QPointer<SolverPlot> self(this);
            Motion::animate(this,"headPulse",0.0,1.0,int(Motion::duration(Motion::Emphasis)*1.6),Motion::out(),
                [self](const QVariant &v) { if(self) { self->pulse=v.toDouble(); self->update(); } },
                [self] { if(self) { self->pulse=-1; self->update(); } });
        }
        seen=arrived;
        if(pulse>=0) {
            painter.setRenderHint(QPainter::Antialiasing);
            QColor ring=palette().highlight().color();
            painter.setPen(Qt::NoPen);painter.setBrush(ring);
            painter.drawEllipse(head,3,3);
            ring.setAlphaF(1-pulse);
            painter.setPen(QPen(ring,1.2));painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(head,3+9*pulse,3+9*pulse);
        }
        painter.setPen(palette().text().color());
        painter.drawText(rect().adjusted(8,4,-8,0),Qt::AlignTop|Qt::AlignLeft,
            caption+QString(" - %1 boundary samples").arg(points.size()));
        painter.drawText(rect().adjusted(8,0,-8,-2),Qt::AlignBottom|Qt::AlignLeft,
            QString::number(points.first(),'g',6)+"  ->  "+
            QString::number(points.last(),'g',6)+
            (logScale?QString("  (signed log axis)"):QString()));
    }
private:
    const QList<Shell::SolverSample> *samples=nullptr;
    Series series=Energy;
public:
    int seen=0;
    double pulse=-1;
};
