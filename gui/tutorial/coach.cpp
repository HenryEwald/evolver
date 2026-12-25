#include <QFormLayout>
#include <QLabel>
#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QLineEdit>
// Guided tutorials, overlay coach: scrim, rings and tags (see coach.h).
// The look follows #spot in planning/gui/tutorial-preview/overlay-coach-mockup.html:
// a 2 px accent line with a soft glow 6 px outside the target, the rest of
// the window dimmed, a rounded cutout of radius 12.
#include "tutorial/coach.h"
#include "../appsettings.h"
#include "../motion.h"
#include "tutorial/coachplace.h"

#include <QApplication>
#include <QEasingCurve>
#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QRegion>
#include <QSettings>
#include <QVariantAnimation>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace Tutorial {

bool Coach::reduceMotion()
{
    if (qEnvironmentVariable("EVOLVER_TUTORIAL_REDUCE_MOTION") == "1") return true;
    // D-275 Task 11: the app-wide Interface motion setting (appearance/motion),
    // which replaced tutorials/reduceMotion. Routes lock motion Off but keep
    // the coach's animations as before, so the lock is not read here.
    if (!Motion::verificationLocked() && Motion::mode() != Motion::Mode::Full) return true;
#ifdef Q_OS_WIN
    BOOL animate = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0) && !animate) return true;
#endif
    return false;
}

bool Coach::highContrast()
{
#ifdef Q_OS_WIN
    HIGHCONTRASTW hc{};
    hc.cbSize = sizeof(hc);
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON)) return true;
#endif
    // Elsewhere: a palette whose window and text are at the extremes of
    // lightness (black on white or white on black) is treated as high contrast.
    const QPalette p = qApp->palette();
    const int window = p.color(QPalette::Window).lightness(), text = p.color(QPalette::WindowText).lightness();
    return (window <= 8 && text >= 247) || (window >= 247 && text <= 8);
}

Coach::Coach(QWidget *window) : QWidget(window), window_(window)
{
    setObjectName("tutorialOverlay");
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setFocusPolicy(Qt::NoFocus);
    window->installEventFilter(this);
    setGeometry(window->rect());
    ringAnim_ = new QVariantAnimation(this);
    ringAnim_->setDuration(180);
    ringAnim_->setEasingCurve(QEasingCurve::OutCubic);
    connect(ringAnim_, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        shown_ = v.toRect();
        applyInput();
        update();
    });
    scrimAnim_ = new QVariantAnimation(this);
    scrimAnim_->setDuration(120);
    connect(scrimAnim_, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        alpha_ = v.toDouble();
        update();
    });
    pulseAnim_ = new QVariantAnimation(this);
    pulseAnim_->setDuration(700);
    pulseAnim_->setStartValue(0.0);
    pulseAnim_->setEndValue(1.0);
    pulseAnim_->setEasingCurve(QEasingCurve::OutCubic);
    connect(pulseAnim_, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        pulse_ = v.toDouble();
        update();
    });
    connect(pulseAnim_, &QVariantAnimation::finished, this, [this] {
        pulse_ = -1;
        update();
    });
    hide();
}

QRect Coach::cutout() const
{
    return shown_.isNull() ? QRect() : shown_;
}

bool Coach::animating() const
{
    return ringAnim_->state() == QAbstractAnimation::Running || scrimAnim_->state() == QAbstractAnimation::Running;
}

void Coach::moveRing(const QRect &to)
{
    const QRect target = to.isNull() ? QRect() : to.adjusted(-Pad, -Pad, Pad, Pad);
    if (target == shown_ && ringAnim_->state() != QAbstractAnimation::Running) return;
    if (ringAnim_->state() == QAbstractAnimation::Running && ringAnim_->endValue().toRect() == target) return;
    ringAnim_->stop();
    // A ring that appears, disappears or moves under reduced motion jumps.
    if (shown_.isNull() || target.isNull() || reduceMotion() || !isVisible()) {
        shown_ = target;
        applyInput();
        update();
        return;
    }
    ringAnim_->setStartValue(shown_);
    ringAnim_->setEndValue(target);
    ringAnim_->start();
}

void Coach::setScene(const QList<Ring> &rings, const QList<Note> &notes, ScrimPolicy policy, double dim)
{
    QRect primary;
    for (const auto &r : rings)
        if (r.primary) primary = r.rect;
    bool sameRings = rings.size() == rings_.size();
    for (int i = 0; sameRings && i < rings.size(); ++i)
        sameRings = rings[i].rect == rings_[i].rect && rings[i].number == rings_[i].number && rings[i].primary == rings_[i].primary;
    if (sameRings && sameNotes(notes) && policy == policy_ && qFuzzyCompare(1 + dim, 1 + dim_)) return;
    const bool scrimWas = policy_ != ScrimPolicy::None && !primary_.isNull();
    rings_ = rings;
    notes_ = notes;
    primary_ = primary;
    policy_ = policy;
    dim_ = dim;
    // The edge marker: the ring's target lies outside the window.
    edgeShown_ = !primary_.isNull() && !rect().intersects(primary_);
    edgePoint_ = edgeShown_ ? edgeMarker(rect().adjusted(14, 14, -14, -14), primary_, &edgeSide_) : QPoint();
    if (!edgeShown_) edgeSide_.clear();
    moveRing(edgeShown_ ? QRect() : primary_);
    // The scrim fades in over 120 ms when it appears.
    const bool scrimNow = policy_ != ScrimPolicy::None;
    scrimAnim_->stop();
    if (!scrimNow) alpha_ = 0;
    else if (!scrimWas && !reduceMotion() && isVisible()) {
        scrimAnim_->setStartValue(0.0);
        scrimAnim_->setEndValue(dim_);
        scrimAnim_->start();
    } else alpha_ = dim_;
    layoutTags();
    applyInput();
    update();
}

bool Coach::inspectorTarget(QWidget *field,const QString &key)
{
    if (field->objectName()=="parameter_"+key || field->objectName()==key) return true;
    if (!field->property("inspectorRowKey").toString().startsWith("label/")) return false;
    // The row cache uses the stable object name. Read the displayed caption
    // from the form instead of deriving it from that cache key.
    auto *form=qobject_cast<QFormLayout *>(field->parentWidget()->layout());
    auto *title=form ? qobject_cast<QLabel *>(form->labelForField(field)) : nullptr;
    return title && title->text().compare(key+":",Qt::CaseInsensitive)==0;
}

QWidget *Coach::namedTarget(QWidget *window,const QString &name,bool mainWindowOnly,
                            QWidget **fallback)
{
    for (auto *c : window->findChildren<QWidget *>(name)) {
        if (mainWindowOnly && (!c->isVisible() || c->window()!=window)) continue;
        if (c->isVisible() && !c->visibleRegion().isEmpty()) return c;
        if (!*fallback) *fallback=c;
    }
    return nullptr;
}

QList<QRect> Coach::controlRects(QWidget *window,QWidget *dock)
{
    QList<QRect> controls;
    for (auto *c : window->findChildren<QWidget *>()) {
        if (!(qobject_cast<QAbstractButton *>(c) || qobject_cast<QLineEdit *>(c) || qobject_cast<QAbstractSpinBox *>(c)
              || qobject_cast<QComboBox *>(c))
            || !c->isVisible() || c->window() != window || (dock && dock->isAncestorOf(c)))
            continue;
        controls << QRect(c->mapTo(window, QPoint(0, 0)), c->size());
    }
    return controls;
}

void Coach::setTagContext(bool tags, const QRect &dock, const QList<QRect> &controls)
{
    if (tags == tags_ && dock == dock_ && controls == controls_) return;
    tags_ = tags;
    dock_ = dock;
    controls_ = controls;
    layoutTags();
    update();
}

void Coach::applyInput()
{
    // Dim and None pass every click through. Block swallows clicks on the
    // scrim and lets those inside the cutout reach the control below.
    const bool block = policy_ == ScrimPolicy::Block;
    setAttribute(Qt::WA_TransparentForMouseEvents, !block && !capture_);
    QRect cut;
    if (capture_) {
        clearMask();   // the cutout too: a hotspot click is answered, not forwarded
    } else if (block) {
        QRegion region(rect());
        // The cutout is the target itself (2 px in from the ring's line, so
        // the ring stays painted inside the mask).
        if (!shown_.isNull()) {
            cut = shown_.adjusted(Pad - 2, Pad - 2, 2 - Pad, 2 - Pad);
            region -= QRegion(cut);
        }
        setMask(region);
    } else {
        clearMask();
    }
    // FIX: a gliding ring left copies of itself over the target. Pixels this
    // layer painted where the new cutout now is lie outside its mask, so its
    // own repaint never clears them; repaint the window there instead.
    if (cut != maskedCut_) {
        const QRect stale = maskedCut_.isNull() ? cut : cut.isNull() ? maskedCut_ : maskedCut_.united(cut);
        maskedCut_ = cut;
        if (parentWidget() && isVisible() && !stale.isNull()) parentWidget()->update(stale);
    }
}

void Coach::setCapture(bool capture)
{
    if (capture == capture_) return;
    capture_ = capture;
    applyInput();
}

void Coach::pulse()
{
    if (reduceMotion()) return;
    pulseAnim_->stop();
    pulseAnim_->start();
}

bool Coach::eventFilter(QObject *o, QEvent *e)
{
    if (o == window_ && e->type() == QEvent::Resize) {
        setGeometry(window_->rect());
        layoutTags();
        applyInput();
    }
    return QWidget::eventFilter(o, e);
}

void Coach::mousePressEvent(QMouseEvent *e)
{
    // Under Block, outside the cutout; while capturing, anywhere.
    e->accept();
    const QPoint at = e->position().toPoint();
    if (capture_ && !shown_.isNull() && shown_.contains(at)) {
        if (onCutoutClicked) onCutoutClicked(mapTo(window(), at));
        return;
    }
    pulse();
    if (onScrimClicked) onScrimClicked();
}

void Coach::mouseReleaseEvent(QMouseEvent *e)
{
    e->accept();
}

void Coach::drawRing(QPainter &p, const QRectF &r, const QColor &accent, bool primary)
{
    if (!primary) {
        p.setPen(QPen(accent, 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r, 8, 8);
        return;
    }
    const bool contrast = highContrast();
    if (!contrast) {
        // A soft glow: three widening strokes of falling alpha.
        for (int i = 3; i >= 1; --i) {
            QColor g = accent;
            g.setAlphaF(0.10 + 0.08 * (3 - i));
            p.setPen(QPen(g, 2 + 5.0 * i));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r, 12, 12);
        }
    }
    p.setPen(QPen(accent, contrast ? 3 : 2));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, 12, 12);
    if (pulse_ >= 0) {
        QColor h = accent;
        h.setAlphaF(0.8 * (1 - pulse_));
        p.setPen(QPen(h, 2 + 16 * pulse_));
        p.drawRoundedRect(r.adjusted(-9 * pulse_, -9 * pulse_, 9 * pulse_, 9 * pulse_), 12, 12);
    }
}

void Coach::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor accent = palette().color(QPalette::Highlight);
    // The scrim, with a rounded cutout around the ring.
    if (policy_ != ScrimPolicy::None && alpha_ > 0) {
        // The palette's Shadow hue, taken to near black: the theme sets Shadow
        // to a light bevel grey in Light (QA-029), and a scrim must darken in
        // every theme, as the mockup's does.
        const QColor base = palette().color(QPalette::Shadow).toHsl();
        QColor shade = QColor::fromHsl(qMax(0, base.hslHue()), base.hslSaturation(), qMin(base.lightness(), 12));
        shade.setAlphaF(qBound(0.0, alpha_, 1.0));
        // The path is kept: this layer repaints whenever a widget under it
        // does, and the boolean subtraction is the costly part.
        if (scrimFor_ != shown_ || scrimSize_ != size() || scrimPath_.isEmpty()) {
            QPainterPath path;
            path.addRect(QRectF(rect()));
            if (!shown_.isNull()) {
                QPainterPath hole;
                hole.addRoundedRect(QRectF(shown_), 12, 12);
                path = path.subtracted(hole);
            }
            scrimPath_ = path;
            scrimFor_ = shown_;
            scrimSize_ = size();
        }
        p.fillPath(scrimPath_, shade);
    }
    if (!shown_.isNull()) drawRing(p, QRectF(shown_), accent, true);
    if (edgeShown_) {
        // An arrowhead on the window edge pointing toward the target.
        const QPointF c = edgePoint_;
        const qreal s = 10;
        QPolygonF tri;
        if (edgeSide_ == "left") tri << c + QPointF(-s, 0) << c + QPointF(s, -s) << c + QPointF(s, s);
        else if (edgeSide_ == "right") tri << c + QPointF(s, 0) << c + QPointF(-s, -s) << c + QPointF(-s, s);
        else if (edgeSide_ == "above") tri << c + QPointF(0, -s) << c + QPointF(-s, s) << c + QPointF(s, s);
        else tri << c + QPointF(0, s) << c + QPointF(-s, -s) << c + QPointF(s, -s);
        p.setPen(Qt::NoPen);
        p.setBrush(accent);
        p.drawPolygon(tri);
    }
    for (const auto &r : rings_)
        if (!r.primary && !r.rect.isNull()) drawRing(p, QRectF(r.rect).adjusted(-2, -2, 2, 2), accent, false);
    const QColor tagBack = palette().color(QPalette::ToolTipBase);
    const QColor tagText = palette().color(QPalette::ToolTipText);
    for (int i = 0; i < notes_.size() && i < placed_.size(); ++i) {
        const auto &n = notes_[i];
        const auto &t = placed_[i];
        if (!t.collapsed && t.anchor != t.rect.center()) {
            p.setPen(QPen(accent, 1.5));
            const QPoint edge(qBound(t.rect.left(), t.anchor.x(), t.rect.right()),
                              qBound(t.rect.top(), t.anchor.y(), t.rect.bottom()));
            p.drawLine(t.anchor, edge);
        }
        if (!t.collapsed) {
            p.setPen(QPen(accent, 1.2));
            p.setBrush(tagBack);
            p.drawRoundedRect(QRectF(t.rect), 5, 5);
            QFont bold = font();
            bold.setBold(true);
            p.setFont(bold);
            p.setPen(tagText);
            const QRect inner = t.rect.adjusted(8, 6, -8, -6);
            const int labelH = QFontMetrics(bold).height();
            p.drawText(QRect(inner.left() + markerSize() + 4, inner.top(), inner.width() - markerSize() - 4, labelH),
                       Qt::AlignLeft | Qt::AlignVCenter, n.label);
            p.setFont(font());
            p.drawText(QRect(inner.left(), inner.top() + labelH + 2, inner.width(), inner.height() - labelH - 2),
                       Qt::TextWordWrap, n.text);
            drawMarker(p, QPoint(inner.left() + markerSize() / 2, inner.top() + labelH / 2), n.number, accent);
        }
        drawMarker(p, t.marker, n.number, accent);
    }
}

int Coach::markerSize() const
{
    return QFontMetrics(font()).height() + 2;
}

void Coach::drawMarker(QPainter &p, const QPoint &c, int number, const QColor &accent)
{
    const int d = markerSize();
    p.setPen(Qt::NoPen);
    p.setBrush(accent);
    p.drawEllipse(QRect(c.x() - d / 2, c.y() - d / 2, d, d));
    QFont f = font();
    f.setBold(true);
    p.setFont(f);
    p.setPen(palette().color(QPalette::HighlightedText));
    p.drawText(QRect(c.x() - d / 2, c.y() - d / 2, d, d), Qt::AlignCenter, QString::number(number));
}

bool Coach::sameNotes(const QList<Note> &o) const
{
    if (o.size() != notes_.size()) return false;
    for (int i = 0; i < o.size(); ++i)
        if (o[i].target != notes_[i].target || o[i].label != notes_[i].label || o[i].text != notes_[i].text) return false;
    return true;
}

void Coach::layoutTags()
{
    QList<QRect> avoid;
    if (!primary_.isNull()) avoid << primary_.adjusted(-5, -5, 5, 5);
    for (const auto &n : notes_) avoid << n.target.adjusted(-3, -3, 3, 3);
    if (!dock_.isNull()) avoid << dock_;
    QList<TagRequest> requests;
    QFont bold = font();
    bold.setBold(true);
    const QFontMetrics fm(font()), bm(bold);
    const int width = qMax(200, fm.averageCharWidth() * 34);
    for (const auto &n : notes_) {
        const QRect text = fm.boundingRect(QRect(0, 0, width, 2000), Qt::TextWordWrap, n.text);
        const int w = qMin(width, qMax(bm.horizontalAdvance(n.label) + markerSize() + 4, text.width())) + 16;
        const int h = bm.height() + 2 + (n.text.isEmpty() ? 0 : text.height()) + 12;
        // A highlight around this note's target does not block its tag; the Lesson panel does.
        QList<QRect> around;
        auto surrounds = [&](const QRect &r) { return r != n.target && r.contains(n.target); };
        if (surrounds(primary_)) around << primary_.adjusted(-5, -5, 5, 5);
        for (const auto &o : notes_)
            if (surrounds(o.target)) around << o.target.adjusted(-3, -3, 3, 3);
        requests << TagRequest{n.target, QSize(w, h), n.placement, around};
    }
    placed_ = placeTags(rect().adjusted(4, 4, -4, -4), avoid, requests, 10, controls_);
    const int d = markerSize();
    const QRect safe = rect().adjusted(d/2+2,d/2+2,-d/2-2,-d/2-2);
    QList<QRect> markers;
    if (safe.isValid()) for (int i=0; i<placed_.size(); ++i) {
        const auto &target = notes_[i].target;
        for (auto point : {target.topLeft(),target.topRight(),target.bottomLeft(),target.bottomRight()}) {
            point.setX(qBound(safe.left(),point.x(),safe.right()));
            point.setY(qBound(safe.top(),point.y(),safe.bottom()));
            const QRect box(point-QPoint(d/2,d/2),QSize(d,d));
            bool clear=true;
            for (const auto &other : markers) clear &= !other.intersects(box);
            placed_[i].marker=point;
            if (clear) break;
        }
        markers << QRect(placed_[i].marker-QPoint(d/2,d/2),QSize(d,d));
    }
    if (!tags_)
        for (auto &t : placed_) t.collapsed = true;
}

} // namespace Tutorial
