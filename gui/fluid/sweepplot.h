#pragma once
#include "sweep.h"
#include <QPointF>
#include <QWidget>
#include <QColor>
class QPainter;
namespace Fluid {
struct SweepSeries { QString start; QVector<QPointF> points; QString seed; double bond=0; int segment=0; };
struct SweepBand { double value=0, low=0, high=0; double bond=0; int segment=0; };
struct SweepPlotModel { QVector<SweepSeries> series; QVector<SweepBand> bands; };
struct SweepMarker { QPointF centre, probe; int row=0; QString state, label; QColor color; bool hollow=false; };
// Columns: liquid xyz, gas xyz, energy. Values remain engine model units.
SweepPlotModel sweepPlotModel(const QVector<SweepRow> &, int column);
QByteArray sweepCsv(const QVector<SweepRow> &);
inline QString sweepDisplayState(const SweepRow &row) {
    if(row.seam&&(row.state.isEmpty()||(row.state=="valid"&&!row.audit)))return "missing audit";
    return row.state;
}
class SweepPlot : public QWidget {
public:
    explicit SweepPlot(QWidget *parent=nullptr);
    void setRows(const QVector<SweepRow> &, int column);
    void setLengthUnitLabel(const QString &);
    QString ordinateLabel() const;
    const SweepPlotModel &drawnSeries() const { return drawn; }
    const QVector<SweepMarker> &drawnMarkers() const { return markers; }
    const QStringList &legendLabels() const { return drawnLabels; }
protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
private:
    void paintSeam(QPainter &);
    int captionHeight() const;
    void legendSize();
    SweepPlotModel model,drawn;
    QVector<SweepRow> samples;
    QVector<SweepMarker> markers;
    QStringList labels, drawnLabels;
    QString lengthUnit="model length";
    int legendHeight=0;
    bool seamPresentation=false;
    int column=0;
};
}
