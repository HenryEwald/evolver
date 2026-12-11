#include "energytrace.h"
#include "engine.h"
#include "responsive.h"
#include "numberdisplay.h"
#include "theme.h"
#include <QFormLayout>
#include <QLabel>
#include <QPainter>
#include <cmath>

class EnergyPlot : public QWidget {
public:
    explicit EnergyPlot(EnergyTrace *trace) : QWidget(trace), trace(trace)
    {
        setObjectName("energyTracePlot");
        setMinimumHeight(fontMetrics().height()*4);
        setAccessibleName("Energy after each command");
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto &tokens=Theme::tokens(Theme::current());
        const auto &samples=trace->samples;
        if(samples.isEmpty()) {
            p.setPen(tokens.mutedText);
            p.drawText(rect(),Qt::AlignCenter|Qt::TextWordWrap,"No energy sample published");
            return;
        }
        const QRectF chart=QRectF(rect()).adjusted(4,5,-4,-fontMetrics().height()-5);
        p.setPen(tokens.border);
        for(qreal y:{chart.top(),chart.center().y(),chart.bottom()})
            p.drawLine(QPointF(chart.left(),y),QPointF(chart.right(),y));
        double low=samples.first().ordinate,high=low;
        for(const auto &sample:samples) {
            low=qMin(low,sample.ordinate);
            high=qMax(high,sample.ordinate);
        }
        // Scaling first avoids overflow when opposite-sign energies are large.
        const double scale=qMax(std::abs(low),std::abs(high));
        const double range=scale>0 ? high/scale-low/scale : 0;
        p.setPen(QPen(tokens.accent,1.6));
        p.setBrush(tokens.accent);
        QPointF last;
        for(int i=0;i<samples.size();++i) {
            const auto &sample=samples[i];
            const double x=double(i)/qMax(1,samples.size()-1);
            const double y=range>0 ? (sample.ordinate/scale-low/scale)/range : 0.5;
            const QPointF point(chart.left()+chart.width()*x,chart.bottom()-chart.height()*y);
            if(i && !sample.gap) p.drawLine(last,point);
            p.drawEllipse(point,2,2);
            last=point;
        }
        // Critique F3 and F16: say what a point is, and give the plotted range.
        p.setPen(tokens.mutedText);
        QString caption="Energy after each command";
        if(high>low) caption+=QString::fromUtf8(" · %1 to %2").arg(QString::number(low,'g',4),QString::number(high,'g',4));
        const QRectF line(0,chart.bottom()+3,width(),fontMetrics().height());
        p.drawText(line,Qt::AlignCenter,fontMetrics().elidedText(caption,Qt::ElideRight,width()));
    }

private:
    EnergyTrace *trace;
};

EnergyTrace::EnergyTrace(QWidget *parent) : QWidget(parent)
{
    setObjectName("inspectorEnergyTrace");
    auto form=new QFormLayout(this);
    form->setProperty("compactNumericRows",true);
    form->setContentsMargins(8,5,8,5);
    form->setVerticalSpacing(2);
    auto title=new QLabel("Energy trace",this);
    auto font=title->font();
    font.setBold(true);
    title->setFont(font);
    form->addRow(title);
    plot=new EnergyPlot(this);
    form->addRow(plot);
    baseline=new QLabel(this);
    baseline->setObjectName("energyTraceBaseline");
    baseline->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->addRow("Baseline",baseline);
    latest=new QLabel(this);
    latest->setObjectName("energyTraceLatest");
    latest->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->addRow("Latest",latest);
    refresh();
}

void EnergyTrace::observe(const Engine &engine)
{
    if(!engine.haveState) return;
    if(!engine.stateValues.value("model_present").toBool()) {
        clear();
        return;
    }
    if(engine.stateGeneration!=generation) {
        generation=engine.stateGeneration;
        samples.clear();
        counts={};
        refresh();
    }
    if(engine.stateName!="READY_MAIN" ||
       (!samples.isEmpty() && engine.stateRevision<=samples.last().revision)) return;

    const auto energy=engine.stateValues.value("total_energy").toString();
    bool numeric=false;
    const double ordinate=energy.toDouble(&numeric);
    if(!numeric || !std::isfinite(ordinate)) return;

    const auto topology=engine.stateValues.value("counts").toObject();
    const bool gap=!samples.isEmpty() && counts!=topology;
    counts=topology;
    constexpr int capacity=128;
    if(samples.size()==capacity) {
        // Keep the original baseline and mark the missing span.
        samples.removeAt(1);
        samples[1].gap=true;
    }
    samples.append({engine.stateRevision,energy,ordinate,gap});
    refresh();
}

void EnergyTrace::clear()
{
    generation=0;
    counts={};
    if(samples.isEmpty()) return;
    samples.clear();
    refresh();
}

void EnergyTrace::refresh()
{
    const bool have=!samples.isEmpty();
    const QString first=have?samples.first().energy:QString("-"),last=have?samples.last().energy:QString("-");
    Responsive::exactText(baseline,first,NumberDisplay::format(first));
    Responsive::exactText(latest,last,NumberDisplay::format(last));
    setProperty("sampleCount",samples.size());
    setProperty("sampleGeneration",generation);
    setProperty("sampleRevision",have?samples.last().revision:quint64(0));
    setProperty("latestStartsSegment",have && samples.last().gap);
    plot->update();
}
