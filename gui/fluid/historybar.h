// gui/fluid/historybar.h
// The Design History bar (R5, RD-18): a 40 px strip at the bottom of
// viewportCentre listing sketches and features in document order. A click
// opens a feature's command dialog in edit mode, the context menu offers
// Edit, Suppress and Delete, and a drag reorders features. Every document
// change goes through Shell::applyDesignEdit.
#pragma once
#include "historymodel.h"
#include <QHash>
#include <QWidget>
class Shell;
class HistoryBar : public QWidget {
public:
    static constexpr int StripHeight = 40;
    static constexpr int Margin = 8;
    static constexpr int Reserve = StripHeight + 2 * Margin;    // the strip and the gap above it
    HistoryBar(QWidget *viewportCentre, Shell *owner);
    ~HistoryBar() override;
    void refresh();
    int count() const { return int(items.size()); }
    QString idAt(int index) const;
    QRect itemRect(int index) const;
    // The same actions the mouse reaches, for the route and the context menu.
    void activate(int index);
    void dropOn(int from, int to);
    void showMenu(int index, const QPoint &global);
protected:
    bool eventFilter(QObject *, QEvent *) override;
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
private:
    int indexAt(const QPoint &) const;
    int contentWidth() const;
    void clampScroll();
    Shell *shell;
    QVector<Fluid::HistoryItem> items;
    QVector<int> widths;
    int scroll = 0;
    int pressed = -1;
    QPoint pressPoint;
    bool dragging = false;
    int dropTarget = -1;
    QPoint dragPoint;
    // D-252 S10: entry progress of new tiles and the error dot's one pulse.
    QHash<QString, double> entering, pulsing;
public:
    int entries = 0, pulses = 0;
};
