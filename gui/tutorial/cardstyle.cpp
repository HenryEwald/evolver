// The shared card look (see cardstyle.h).
#include "tutorial/cardstyle.h"

#include <QApplication>
#include <QFontDatabase>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QPalette>
#include <QVector>

namespace Tutorial::CardStyle {

QString rgba(const QColor &c)
{
    return QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
}

QColor withAlpha(QColor c, double a)
{
    c.setAlphaF(a);
    return c;
}

QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

namespace {
QColor surfaceFor(int darker)
{
    const QColor window = qApp->palette().color(QPalette::Window);
    return window.lightness() < 128 ? window.darker(darker) : window.lighter(103);
}
} // namespace

QColor surface()
{
    return surfaceFor(110);
}

QString frameRule(const QString &selector, int radius, int darker)
{
    const QPalette p = qApp->palette();
    return QString("%1 { background: %2; border: 1px solid %3; border-radius: %4px; }")
        .arg(selector, rgba(surfaceFor(darker)), rgba(withAlpha(p.color(QPalette::Highlight), 0.55)))
        .arg(radius);
}

QString mutedStyle()
{
    return QString("color: %1;").arg(rgba(withAlpha(qApp->palette().color(QPalette::WindowText), 0.72)));
}

QLabel *caption(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text.toUpper(), parent);
    QFont f = l->font();
    f.setPointSizeF(f.pointSizeF() * 0.8);
    f.setLetterSpacing(QFont::PercentageSpacing, 106);
    l->setFont(f);
    l->setStyleSheet(mutedStyle());
    return l;
}

void setEyebrow(QLabel *label, const QString &text)
{
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setLetterSpacing(QFont::PercentageSpacing, 112);
    label->setFont(mono);
    label->setText(text.toUpper());
    label->setStyleSheet(QString("color: %1;").arg(rgba(qApp->palette().color(QPalette::Highlight))));
}

QString primaryButtonRule(const QString &selector)
{
    const QPalette p = qApp->palette();
    const QColor text = p.color(QPalette::WindowText), accent = p.color(QPalette::Highlight);
    const QColor back = surface();
    QColor accent2 = accent.toHsl();
    accent2.setHsl((accent2.hslHue() + 60) % 360, accent2.hslSaturation(), accent2.lightness());
    const QColor muted = mix(back, text, 0.6);
    return QString("%1 { color: white; font-weight: bold; border: none; border-radius: 12px;"
                   " padding: 10px 20px; background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 %2, stop:1 %3); }"
                   "%1:disabled { background: %4; color: %5; }"
                   "%1:focus { border: 2px solid %6; }")
        .arg(selector, rgba(accent), rgba(accent2), rgba(withAlpha(muted, 0.6)), rgba(mix(back, text, 0.12)),
             rgba(text));
}

Shadow::Shadow(const QColor &color, QObject *parent, int radius)
    : QGraphicsEffect(parent), color_(color), radius_(radius)
{
}

QColor Shadow::defaultColor()
{
    return withAlpha(qApp->palette().color(QPalette::Shadow), 0.55);
}

void Shadow::setColor(const QColor &c)
{
    if (c == color_) return;
    color_ = c;
    cache_ = QPixmap();
    update();
}

QRectF Shadow::boundingRectFor(const QRectF &r) const
{
    return r.adjusted(-Blur, -Blur + Offset, Blur, Blur + Offset).united(r);
}

void Shadow::draw(QPainter *p)
{
    QPoint offset;
    const QPixmap source = sourcePixmap(Qt::LogicalCoordinates, &offset, QGraphicsEffect::NoPad);
    if (source.isNull()) return;
    const qreal dpr = source.devicePixelRatio();
    const QSize size = (QSizeF(source.size()) / dpr).toSize();
    if (cache_.isNull() || cacheFor_ != size || !qFuzzyCompare(cacheDpr_, dpr)) {
        cache_ = makeShadow(size, dpr);
        cacheFor_ = size;
        cacheDpr_ = dpr;
    }
    p->drawPixmap(offset + QPoint(-Blur, -Blur + Offset), cache_);
    p->drawPixmap(offset, source);
}

namespace {
void boxBlur(QImage &img, int r, bool horizontal)
{
    const int w = img.width(), h = img.height();
    const int lines = horizontal ? h : w, len = horizontal ? w : h;
    QVector<uchar> line(len);
    for (int l = 0; l < lines; ++l) {
        auto at = [&](int i) -> uchar & { return horizontal ? img.scanLine(l)[i] : img.scanLine(i)[l]; };
        for (int i = 0; i < len; ++i) line[i] = at(i);
        int sum = 0;
        for (int i = -r; i <= r; ++i) sum += line[qBound(0, i, len - 1)];
        for (int i = 0; i < len; ++i) {
            at(i) = uchar(sum / (2 * r + 1));
            sum += line[qMin(i + r + 1, len - 1)] - line[qMax(i - r, 0)];
        }
    }
}
} // namespace

QPixmap Shadow::makeShadow(const QSize &size, qreal dpr) const
{
    const QSize full = ((QSizeF(size) + QSizeF(2 * Blur, 2 * Blur)) * dpr).toSize();
    QImage alpha(full, QImage::Format_Alpha8);
    alpha.fill(0);
    {
        QPainter q(&alpha);
        q.setRenderHint(QPainter::Antialiasing);
        q.setPen(Qt::NoPen);
        q.setBrush(Qt::black);
        q.drawRoundedRect(QRectF(Blur * dpr, Blur * dpr, size.width() * dpr, size.height() * dpr), radius_ * dpr,
                          radius_ * dpr);
    }
    // Three box blurs each way approximate a Gaussian of the old radius.
    const int r = qMax(1, int(Blur * dpr / 3));
    for (int pass = 0; pass < 3; ++pass) {
        boxBlur(alpha, r, true);
        boxBlur(alpha, r, false);
    }
    QImage out(full, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    {
        QPainter q(&out);
        q.drawImage(0, 0, alpha);   // an Alpha8 image paints as black at its alpha
        q.setCompositionMode(QPainter::CompositionMode_SourceIn);
        q.fillRect(out.rect(), color_);
    }
    QPixmap pm = QPixmap::fromImage(out);
    pm.setDevicePixelRatio(dpr);
    return pm;
}

} // namespace Tutorial::CardStyle
