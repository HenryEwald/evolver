#include "energytrace.h"
#include "engine.h"
#include "responsive.h"
#include "numberdisplay.h"
#include "plotaxis.h"
#include "theme.h"
#include <QFormLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <cmath>

class EnergyPlot : public QWidget {
public:
    explicit EnergyPlot(EnergyTrace *trace) : QWidget(trace), trace(trace)
    {
        setObjectName("energyTracePlot");
        setMinimumHeight(fontMetrics().height()*10);
        setAccessibleName("Energy against iteration");
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto &tokens=Theme::tokens(Theme::current());
        const auto &curve=trace->curve;
        const int line=fontMetrics().height();
        if(curve.isEmpty() || !trace->iterations) {
            const QRectF box=QRectF(rect()).adjusted(0.5,4.5,-0.5,-4.5);
            p.setPen(QPen(tokens.border,1,Qt::DashLine));
            p.drawRoundedRect(box,4,4);
            p.setPen(tokens.mutedText);
            p.drawText(box.adjusted(12,0,-12,0),Qt::AlignCenter|Qt::TextWordWrap,
                       curve.isEmpty()?"Load a model to plot its energy.":"Run the model to plot energy against iteration.");
            return;
        }
        double low=curve.first().energy,high=low;
        for(const auto &at:curve) { low=qMin(low,at.energy); high=qMax(high,at.energy); }
        // A converged run is flat: give it a band, so its value gets a label.
        double pad=(high-low)*0.06;
        if(!(high-low>std::abs(high)*1e-13)) pad=qMax(std::abs(high)*1e-3,1e-12);
        const double bottom=low-pad,top=high+pad;
        if(!std::isfinite(top-bottom)) return;
        const double by=PlotAxis::step(bottom,top,qBound(2,(height()-4*line)/(2*line),5));
        const auto levels=PlotAxis::ticks(bottom,top,by);
        int wide=0;
        for(double level:levels) wide=qMax(wide,fontMetrics().horizontalAdvance(PlotAxis::label(level,by)));
        const QRectF chart=QRectF(rect()).adjusted(wide+8,line+5,-8,-2*line-6);
        if(chart.width()<20 || chart.height()<20) return;
        const double last=trace->iterations;
        const auto at=[&](double iteration,double energy) {
            return QPointF(chart.left()+chart.width()*iteration/last,
                           chart.bottom()-chart.height()*((energy-bottom)/(top-bottom)));
        };
        p.setPen(tokens.mutedText);
        p.drawText(QRectF(0,0,width(),line),Qt::AlignLeft|Qt::AlignVCenter,"Energy");
        for(double level:levels) {
            const double y=at(0,level).y();
            p.setPen(tokens.border);
            p.drawLine(QPointF(chart.left(),y),QPointF(chart.right(),y));
            p.setPen(tokens.mutedText);
            p.drawText(QRectF(0,y-line/2.0,wide,line),Qt::AlignRight|Qt::AlignVCenter,PlotAxis::label(level,by));
        }
        const int room=qMax(2,int(chart.width()/(fontMetrics().horizontalAdvance(QString::number(int(last)))+22)));
        const double across=qMax(1.0,PlotAxis::step(0,last,qMin(room,6)));
        for(double tick:PlotAxis::ticks(0,last,across)) {
            const double x=at(tick,bottom).x();
            p.setPen(tokens.mutedText);
            p.drawLine(QPointF(x,chart.bottom()),QPointF(x,chart.bottom()+3));
            const QString text=QString::number(int(std::lround(tick)));
            const double w=fontMetrics().horizontalAdvance(text)+2;
            p.drawText(QRectF(qMin(x-w/2,width()-w),chart.bottom()+4,w,line),Qt::AlignCenter,text);
        }
        p.setPen(tokens.mutedText);
        p.drawLine(chart.bottomLeft(),chart.bottomRight());
        p.drawLine(chart.topLeft(),chart.bottomLeft());
        p.drawText(QRectF(chart.left(),chart.bottom()+line+5,chart.width(),line),Qt::AlignCenter,"Iteration");

        QPainterPath path,steps;
        for(int i=0;i<curve.size();++i) {
            const QPointF point=at(curve[i].iteration,curve[i].energy);
            if(!i) path.moveTo(point);
            else if(curve[i].step) {   // refined or edited: not an iteration
                steps.moveTo(at(curve[i-1].iteration,curve[i-1].energy));
                steps.lineTo(point);
                path.moveTo(point);
            } else path.lineTo(point);
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(tokens.mutedText,1.2,Qt::DotLine));
        p.drawPath(steps);
        p.setPen(QPen(tokens.accent,1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.drawPath(path);
        p.setPen(Qt::NoPen);
        p.setBrush(tokens.accent);
        if(curve.size()<=40) for(const auto &each:curve) p.drawEllipse(at(each.iteration,each.energy),2,2);
        p.drawEllipse(at(curve.last().iteration,curve.last().energy),3.5,3.5);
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
        curve.clear();
        iterations=printedInRun=0;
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
    if(curve.isEmpty()) addPoint(0,ordinate,false);
    else if(iterations>curve.last().iteration) addPoint(iterations,ordinate,false);
    else if(std::abs(ordinate-curve.last().energy)>1e-10*qMax(std::abs(ordinate),std::abs(curve.last().energy)))
        addPoint(iterations,ordinate,true);
    refresh();
}

// "  3. area:  5.1392 energy:  5.1392  scale: 0.1857": one finished iteration.
// The number in front counts down, so the iterations are counted here.
void EnergyTrace::printed(const QString &text)
{
    if(curve.isEmpty()) return;   // no model yet, or its first state is on the way
    partial+=text;
    const int end=partial.lastIndexOf('\n');
    if(end<0) { partial=partial.right(4096); return; }
    const QString lines=partial.left(end);
    partial.remove(0,end+1);
    if(!lines.contains(QLatin1String("energy:"))) return;
    static const QRegularExpression iteration(
        QStringLiteral("^(?:[^\\n]*: )?\\s*\\d+\\. [^\\n]*?energy:\\s*([-+.0-9eE]+)\\s+scale:"),QRegularExpression::MultilineOption);
    QString newest;
    for(auto match=iteration.globalMatch(lines);match.hasNext();) {
        bool numeric=false;
        const QString text=match.next().captured(1);
        const double energy=text.toDouble(&numeric);
        ++iterations;
        ++printedInRun;
        if(numeric && std::isfinite(energy)) { addPoint(iterations,energy,false); newest=text; }
    }
    // The published value replaces this one when the run ends.
    if(!newest.isEmpty()) Responsive::exactText(latest,newest,NumberDisplay::format(newest));
    publishCurve();
    plot->update();
}

// Every command that ends comes here, after its published state; count is the
// iterations it asked for, 0 when it was not a run. They are added only when
// the run printed none of them.
void EnergyTrace::runSettled(int count)
{
    const bool counted=printedInRun>0;
    printedInRun=0;
    if(curve.isEmpty() || count<1 || counted) return;
    if(curve.last().iteration==iterations && curve.last().step) {
        // The published value came first and was taken for an edit.
        iterations+=count;
        curve.last().iteration=iterations;
        curve.last().step=false;
    } else iterations+=count;
    publishCurve();
    plot->update();
}

void EnergyTrace::addPoint(int iteration,double energy,bool step)
{
    constexpr int capacity=4096;
    if(curve.size()>=capacity) {
        // Every second point of a long run; its steps and both ends stay.
        QVector<Point> kept;
        kept.reserve(capacity);
        for(int i=0;i<curve.size();++i)
            if(i%2==0 || i+1==curve.size() || curve[i].step || (i+1<curve.size() && curve[i+1].step)) kept.append(curve[i]);
        curve=kept;
    }
    curve.append({iteration,energy,step});
}

void EnergyTrace::publishCurve()
{
    setProperty("plottedIterations",iterations);
    setProperty("plottedPoints",curve.size());
    setProperty("plottedEnergy",curve.isEmpty()?0.0:curve.last().energy);
}

void EnergyTrace::clear()
{
    generation=0;
    counts={};
    curve.clear();
    partial.clear();
    iterations=printedInRun=0;
    publishCurve();
    plot->update();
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
    publishCurve();
    plot->update();
}
