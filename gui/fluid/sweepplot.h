#pragma once
#include "sweep.h"
#include <QPointF>
#include <QWidget>
namespace Fluid {
struct SweepSeries { QString start; QVector<QPointF> points; QString seed; double bond=0; int segment=0; };
struct SweepBand { double value=0, low=0, high=0; double bond=0; int segment=0; };
struct SweepPlotModel { QVector<SweepSeries> series; QVector<SweepBand> bands; };
// Columns: liquid xyz, gas xyz, energy. Values remain engine model units.
SweepPlotModel sweepPlotModel(const QVector<SweepRow> &, int column);
QByteArray sweepCsv(const QVector<SweepRow> &);
class SweepPlot : public QWidget {
public:
    explicit SweepPlot(QWidget *parent=nullptr);
    void setRows(const QVector<SweepRow> &, int column);
    const SweepPlotModel &drawnSeries() const { return drawn; }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    SweepPlotModel model,drawn;
    int column=0;
};
}
