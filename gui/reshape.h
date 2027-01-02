#pragma once
// D-316: one page turning into another. Each page is taken as a picture with
// its parts (the ribbon, the panels at each side, the view in the middle and
// the cards that float over it). Parts both pages have change size in place;
// a part only one of them has glides from or to its own edge. The live widgets
// are laid out once, out of sight.
#include <QPixmap>
#include <QRect>
#include <QString>
#include <QVector>

class QMainWindow;
class QPainter;
class QWidget;

namespace Reshape {
// Where a part sits, which is also where it comes from and what it holds on to
// while its size changes. View is the 3D scene (held at its centre), Text an
// editor (held at its top left), Float a card over the view.
enum class Edge { Left, Right, Top, Bottom, View, Text, Float };
struct Part {
    QString key;
    Edge edge;
    QRectF area;       // in the region's coordinates
    QPixmap picture;   // empty: this part of the whole picture
};
struct Shot {
    QPixmap whole;
    QVector<Part> parts;
};
// The region of the window as it is on screen, with its parts. `blended` takes
// the picture alone: the window is part-way through another change.
Shot take(QMainWindow *window, const QRect &region, bool blended = false);
// The picture at t in 0..1. At 0 and 1 it is exactly one of the two.
// Without movement (Reduced), or when a shot has no parts, it is an even fade.
void paint(QPainter &painter, const Shot &before, const Shot &after, double t, bool movement);
// Where a part is at m in 0..1. A part missing on one side starts or ends with
// no width (or height) at its edge. Pure, for the unit tests.
inline QRectF between(const Part *from, const Part *to, double m)
{
    const auto closed = [](const Part &part) {
        QRectF r = part.area;
        switch (part.edge) {
        case Edge::Left: r.setWidth(0); break;
        case Edge::Right: r.setLeft(r.right()); break;
        case Edge::Top: r.setHeight(0); break;
        case Edge::Bottom: r.setTop(r.bottom()); break;
        default: break;
        }
        return r;
    };
    const QRectF a = from ? from->area : closed(*to), b = to ? to->area : closed(*from);
    return QRectF(a.topLeft() + (b.topLeft() - a.topLeft()) * m, a.size() + (b.size() - a.size()) * m);
}
}
