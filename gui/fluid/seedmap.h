// gui/fluid/seedmap.h
// The starting-shape seed map (D-207): a plan view of the vane copies where a
// click keeps or drops a sector and opens or caps a window. The pure layout,
// hit testing and state transitions are separate from the widget so they can
// be tested without a widget application. No engine, no 3D camera.
#pragma once
#include "seamseed.h"
#include <QPointF>
#include <QSize>
#include <QStringList>
#include <QWidget>
#include <functional>
namespace Fluid {
struct SeedMapLayout {
    QPointF centre;
    double radius = 0;     // outer circle
    double hole = 0;       // inner hole, .34 radius
    int count = 0;
};
// Disk centre (width/2, (height-24)/2), radius min(width, height-24)/2 - 24; 24 px footer.
SeedMapLayout seedMapLayout(QSize, int count);
// Screen angle of copy k in radians: copy 0 at 3 o'clock, positive quarter-turn upward.
double seedMapAngle(int copy, int count);
QPointF seedMapToggle(const SeedMapLayout &, int copy);      // the window toggle of copy k, at .72 radius
// Items: sectors 0..count-1 (sector k between copies k and k+1), windows count..2*count-1 (crossing at copy k).
// Toggles win over sectors; hole, outside and margins hit nothing (-1).
int seedMapHit(const SeedMapLayout &, QPointF);
// '+x', '+y', '-x', '-y' for axis-aligned copies, otherwise 'Vane N' (1-based).
QStringList seedMapLabels(const VaneSet &);
struct SeedMapModel {
    int count = 0;
    SeedState state;
    int focus = -1;       // keyboard item, -1 for none
    int hover = -1;
    // The click or key transition. Returns true when the state changed, which is
    // exactly one edited callback. `refusal` receives the tooltip of a refused window.
    bool activate(int item, QString *refusal);
    bool key(int key, QString *refusal);
};
class SeedMap : public QWidget {
public:
    explicit SeedMap(QWidget *parent = nullptr);
    void setSeed(const VaneSet &, const SeedState &);
    SeedState seed() const;
    SeedSummary summary() const;
    std::function<void(const SeedState &)> edited;
    QSize sizeHint() const override; // 280 x 260
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
private:
    SeedMapModel model;
    QStringList labels;
    void changed(bool edited, const QString &refusal, QPoint at);
};
}
