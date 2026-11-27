#pragma once
#include "regime.h"
#include <QColor>
#include <QPointF>
#include <QRectF>
#include <QWidget>
namespace Fluid {
// Task 42: regime map plot (plan 5.2). x = V*, y = theta, like the paper's figures.
// Data coordinates throughout the model; `area` maps them to widget pixels.
struct RegimeCell { double theta = 0, v = 0; QRectF rect; QString cls, family, runnerUp; bool tie = false; double margin = 0; int candidates = 0; };
// Existence stage only (no winners): one band per family and theta from its accepted points.
struct RegimeBand { QString family; double theta = 0, vLow = 0, vHigh = 0; QRectF rect; };
// One polyline per family and cause: x = (vOk + vFail)/2, y = theta, sorted by theta.
struct RegimeBoundaryLine { QString family, cause; QVector<QPointF> points; };
struct RegimeHit { int cell = -1, boundary = -1, band = -1; };
struct RegimePlotModel {
    QVector<RegimeCell> cells; QVector<RegimeBand> bands; QVector<RegimeBoundaryLine> boundaries;
    QRectF range;               // data: x V*, y theta (y grows upward on screen)
    QStringList legend;         // classes present in fixed colour order, then "Tie" when a tie exists; families for bands
    QRectF area;                // widget pixels of the plot area; set by the widget
    QPointF toScreen(QPointF data) const;
    QPointF toData(QPointF pixel) const;
    // The cell (or existence band) under the pixel, else the nearest boundary within 6 px.
    RegimeHit hit(QPointF pixel) const;
};
RegimePlotModel regimePlotModel(const QVector<RegimePoint> &, const QVector<RegimeBoundary> &, const QVector<RegimeWinner> &, const QString &geometry);
// Fixed categorical order (dataviz reference palette); Plug, Drop and Sleeve take the
// three slots that stay distinct in every pair. Unknown classes are neutral grey.
QStringList regimeClassOrder();
QColor regimeClassColor(const QString &cls, bool dark);
QString regimeClassMark(const QString &cls);   // short cell label, the secondary encoding
class RegimePlot : public QWidget {
public:
    explicit RegimePlot(QWidget *parent = nullptr);
    void setData(const QVector<RegimePoint> &, const QVector<RegimeBoundary> &, const QVector<RegimeWinner> &, const QString &geometry);
    void setFamilyNames(const QMap<QString, QString> &id2name);
    void setOverlay(const QVector<QVector<QPointF>> &polylines, const QString &label);   // trace polylines in data coordinates (Task 43)
    // D-243: colour cells (and, in the existence stage, each accepted point) by the
    // Hessian type the point's own record gives: negative count, neutral count, lambda_min.
    enum class Colouring { Class, PointType };
    void setColouring(Colouring);
    Colouring colouring() const { return colourBy; }
    const RegimePlotModel &model() const { return plot; }
    int overlayLines() const { return overlay.size(); }
    RegimeHit selected() const { return chosen; }
    QPointF clickedData() const { return clicked; }   // data coordinates of the last left click
    std::function<void(RegimeHit)> onSelect;
protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void resizeEvent(QResizeEvent *) override;
private:
    void layoutArea();
    QString tip(const RegimeHit &) const;
    QString familyName(const QString &) const;
    RegimePlotModel plot; QVector<RegimePoint> points; QMap<QString, QString> names;
    QVector<QVector<QPointF>> overlay; QString overlayLabel; RegimeHit chosen; QPointF clicked;
    Colouring colourBy = Colouring::Class;
    const RegimePoint *cellPoint(const RegimeCell &) const;
};
}
