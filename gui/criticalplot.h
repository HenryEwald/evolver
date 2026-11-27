#pragma once
// D-243: the small line plot the Stability panel and the Convergence monitor
// share, and the point-type colours the regime map uses too.
#include "criticalpoint.h"
#include <QColor>
#include <QPointF>
#include <QVector>
#include <QWidget>

namespace Critical {

// Point-type colours. Each type also has a short mark, so colour is never
// the only encoding: "Min", "S1" (saddle of index 1), "~" (marginal),
// "x" (not critical), "?" (not classified).
QColor typeColor(PointType, bool dark);
QString typeMark(PointType, int index = 0);

struct PlotSeries {
    QString name;
    QVector<QPointF> points;     // data coordinates; NaN y values break the line
    QColor color;
    Qt::PenStyle style = Qt::SolidLine;
    qreal width = 2;
    bool markers = false;
};

class LinePlot : public QWidget {
public:
    explicit LinePlot(QWidget *parent = nullptr);
    void setSeries(const QVector<PlotSeries> &);
    const QVector<PlotSeries> &series() const { return lines; }
    void setTitle(const QString &t) { title = t; update(); }
    void setAxisLabels(const QString &x, const QString &y) { xLabel = x; yLabel = y; update(); }
    void setEmptyText(const QString &t) { empty = t; update(); }
    // Log scale on y: only positive values are drawn.
    void setLogY(bool on) { logY = on; update(); }
    // A horizontal line at y = 0 (linear scale only).
    void setZeroLine(bool on) { zeroLine = on; update(); }
    // A dashed vertical marker with a label, NaN for none.
    void setMarkerX(double x, const QString &label) { markerX = x; markerLabel = label; update(); }
    // A dashed horizontal marker (e.g. the tolerance), NaN for none.
    void setMarkerY(double y, const QString &label) { markerY = y; markerYLabel = label; update(); }
    // The last plotted data range, for tests.
    QRectF dataRange() const;
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QVector<PlotSeries> lines;
    QString title, xLabel, yLabel, empty = "No data yet", markerLabel, markerYLabel;
    bool logY = false, zeroLine = false;
    double markerX = NAN, markerY = NAN;
};

}
