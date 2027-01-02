// gui/motionwidgets.h
#pragma once
// D-252 phase 2: the selection indicator and the grabbed-overlay crossfade.
//
// Both leave the resting picture to the style sheet. An indicator appears
// only while it travels: it starts on the previous selection, moves to the new
// one, and then hands back to the style sheet's checked fill, edge or line, so
// with motion Off (every verification route) the chrome is pixel-identical to
// D-244. A crossfade puts a grab of the outgoing content in an overlay, swaps
// the real content at once and fades the overlay out; live widgets, and the
// QOpenGLWidget viewport in particular, never get an opacity effect.
#include "motion.h"
#include <QColor>
#include <QPointer>
#include <QRect>
#include <QWidget>
#include <functional>

class SelectionIndicator : public QWidget {
public:
    enum class Shape { Pill, Edge, TopLine, Underline };
    // The indicator lives in parent's coordinates; parent is a common
    // ancestor of every target.
    SelectionIndicator(QWidget *parent, Shape shape, const char *name);
    // Moves from the current indicator position (or from `from`) to `to`.
    // Returns false and does nothing when motion would be instant.
    bool travel(QWidget *from, QWidget *to);
    // The same between two rectangles in parent coordinates; `transit` is
    // the widget whose style-sheet mark is hidden while the indicator moves.
    bool travelTo(const QRect &from, const QRect &to, QWidget *transit);
    // Colour of the moving mark, and the Pill's corner radius.
    QColor tint;
    double radius = 4;
    bool moving() const;
    QRect restingRect(QWidget *target) const;
    QRect markRect(const QRect &bounds) const;
    QRectF current() const { return at; }
    QRect destination() const { return end; }
    // Finished travels, for verification.
    int completed = 0;
protected:
    void paintEvent(QPaintEvent *) override;
private:
    void setTransit(QWidget *widget, bool on);
    void arrive();
    Shape shape;
    QPointer<QWidget> transit;
    QRectF at;
    QRect end;
    double alpha = 1;
};

namespace Motion {
// Grabs `area` (or `region` of it), runs swap() at once and fades the grab
// out over token (an exit when exit is true). In Full the overlay also moves
// by (dx, dy). Instant when motion is Off or the area is not on screen.
// Returns the overlay while it fades.
QWidget *crossfade(QWidget *area, const std::function<void()> &swap, Token token = Standard,
                   bool exit = false, QPoint slide = QPoint(), QRect region = QRect());
// D-316: the window below its header turns from one page, or one set of panels,
// into another (reshape.h). swap() runs at once; settle() runs after the new
// layout has come to rest and before its picture is taken, so nothing moves
// once it is on screen. With motion Off both run at once.
// inside is the window or any widget in it. A change made while another one
// still waits for its new picture joins that one.
QWidget *reshape(QWidget *inside, const std::function<void()> &swap, const std::function<void()> &settle = {});
// Crossfades over window that still wait to take the new picture: a change made
// now is part of it.
bool reshapePending(QWidget *window);
// A document opening: the picture of what was there is wiped away from the top.
QWidget *unroll(QWidget *area, const std::function<void()> &swap, QRect region = QRect());
// The overlay of the newest running crossfade over area, for verification.
QWidget *crossfadeOverlay(QWidget *area);
// Repolishes a widget after a dynamic property change used by a style sheet.
void repolish(QWidget *widget);
}
