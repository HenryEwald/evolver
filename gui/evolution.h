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
#include "motion.h"

// The history plot. A pure view: it owns no engine state, sends no command and
// holds only the samples the shell handed it.
class SolverPlot : public QWidget
{
public:
    enum Series { Energy, Scale, Residual };
    explicit SolverPlot(QWidget *parent=nullptr) : QWidget(parent)
    {
        setMinimumHeight(140);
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
        const QRectF area=QRectF(rect()).adjusted(8,22,-8,-18);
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
