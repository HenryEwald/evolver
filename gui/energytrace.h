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

private:
    struct Sample {
        quint64 revision;
        QString energy;
        double ordinate;
        bool gap;
    };
    friend class EnergyPlot;
    QVector<Sample> samples;
    quint64 generation=0;
    QJsonObject counts;
    EnergyPlot *plot;
    QLabel *baseline, *latest;
};
