#pragma once
// The shared look of the tutorial card and the run pill: surface, shadow,
// eyebrow and caption labels, muted text and the gradient primary button.
// Other floating cards (the Evolve first-run panel, the drop overlay, About)
// use the same helpers so every card reads as one family. All colours come
// from the application palette, so light and dark themes both work.
#include <QColor>
#include <QGraphicsEffect>
#include <QPixmap>
#include <QString>

class QLabel;
class QWidget;

namespace Tutorial::CardStyle {

QString rgba(const QColor &c);
QColor withAlpha(QColor c, double a);
// A colour between two others, for theme-safe tints.
QColor mix(const QColor &a, const QColor &b, double t);
// The card surface: the window colour darker(110) in dark, lighter(103) in light.
QColor surface();
// "QFrame#name { surface, accent border at 55%, radius }". `darker` is the
// dark-theme darkening factor; the pill and lesson map use 115.
QString frameRule(const QString &selector, int radius, int darker = 110);
// "color: ..." for secondary text: the window text at 72% alpha.
QString mutedStyle();
// A small uppercase muted label over a value, as the pill's ESTIMATED FINISH.
QLabel *caption(const QString &text, QWidget *parent = nullptr);
// The card's step line: fixed font, 112% letter spacing, uppercase, accent.
void setEyebrow(QLabel *label, const QString &text);
// The rules for a gradient primary button (accent to accent hue +60, white
// bold text, radius 12), with its disabled and focus states.
QString primaryButtonRule(const QString &selector);

// The card's drop shadow. QGraphicsDropShadowEffect blurs again on every
// draw, and the card is drawn again whenever a widget under it repaints (a
// caret, the console, the viewport while it runs), which made the whole
// window slow while a lesson was open. The shadow of a rounded card depends
// only on its size, so it is blurred once per size and kept.
class Shadow : public QGraphicsEffect
{
public:
    Shadow(const QColor &color, QObject *parent, int radius = 16);
    void setColor(const QColor &c);
    QRectF boundingRectFor(const QRectF &r) const override;
    // The palette shadow colour at 55%, as the tutorial card uses.
    static QColor defaultColor();

protected:
    void draw(QPainter *p) override;

private:
    static constexpr int Blur = 20, Offset = 12;   // as the old effect: radius 40, offset (0, 12)
    QPixmap makeShadow(const QSize &size, qreal dpr) const;
    QColor color_;
    int radius_;
    QPixmap cache_;
    QSize cacheFor_;
    qreal cacheDpr_ = 1;
};

} // namespace Tutorial::CardStyle
