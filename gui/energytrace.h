#pragma once

#include <QJsonObject>
#include <QVector>
#include <QWidget>

class Engine;
class QLabel;
class EnergyPlot;

// The trace consumes authoritative state notifications only. The plot's
// floating point coordinates are separate from the selectable engine strings.
class EnergyTrace : public QWidget {
public:
    explicit EnergyTrace(QWidget *parent=nullptr);
    void observe(const Engine &engine);
    void clear();
    void refresh();   // re-reads the display precision (critique F2)
    // D-310: the plot's iterations. The engine prints one energy per iteration
    // and publishes one per command, so the curve is read from its output and
    // joined to the published value at each boundary.
    void printed(const QString &text);
    void runSettled(int iterations);   // every command that ended: its iterations, or 0

private:
    struct Sample {
        quint64 revision;
        QString energy;
        double ordinate;
        bool gap;
    };
    struct Point { int iteration; double energy; bool step; };   // step: changed without iterating
    friend class EnergyPlot;
    void addPoint(int iteration,double energy,bool step);
    void publishCurve();
    QVector<Point> curve;
    QString partial;           // an output line still arriving
    int iterations=0, printedInRun=0;
    QVector<Sample> samples;
    quint64 generation=0;
    QJsonObject counts;
    EnergyPlot *plot;
    QLabel *baseline, *latest;
};
