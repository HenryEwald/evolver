// Guided tutorials, overlay coach: the card (see card.h). The look follows
// #coach, .chead, .cbody, .fb and .cfoot in overlay-coach-mockup.html.
#include "tutorial/card.h"
#include "announce.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QFontDatabase>
#include <QGraphicsEffect>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QRegularExpression>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTextEdit>
#include <QToolButton>
#include <QVBoxLayout>

namespace Tutorial {

namespace {
QString rgba(const QColor &c)
{
    return QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
}
QColor withAlpha(QColor c, double a)
{
    c.setAlphaF(a);
    return c;
}
// A colour between two others, for theme-safe tints.
QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}
// The card's drop shadow. QGraphicsDropShadowEffect blurs again on every
// draw, and the card is drawn again whenever a widget under it repaints (a
// caret, the console, the viewport while it runs), which made the whole
// window slow while a lesson was open. The shadow of a rounded card depends
// only on its size, so it is blurred once per size and kept.
class CardShadow : public QGraphicsEffect
{
public:
    CardShadow(const QColor &color, QObject *parent) : QGraphicsEffect(parent), color_(color) {}
    void setColor(const QColor &c)
    {
        if (c == color_) return;
        color_ = c;
        cache_ = QPixmap();
        update();
    }
    QRectF boundingRectFor(const QRectF &r) const override
    {
        return r.adjusted(-Blur, -Blur + Offset, Blur, Blur + Offset).united(r);
    }

protected:
    void draw(QPainter *p) override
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

private:
    static constexpr int Blur = 20, Offset = 12;   // as the old effect: radius 40, offset (0, 12)
    QPixmap makeShadow(const QSize &size, qreal dpr) const
    {
        const QSize full = ((QSizeF(size) + QSizeF(2 * Blur, 2 * Blur)) * dpr).toSize();
        QImage alpha(full, QImage::Format_Alpha8);
        alpha.fill(0);
        {
            QPainter q(&alpha);
            q.setRenderHint(QPainter::Antialiasing);
            q.setPen(Qt::NoPen);
            q.setBrush(Qt::black);
            q.drawRoundedRect(QRectF(Blur * dpr, Blur * dpr, size.width() * dpr, size.height() * dpr), 16 * dpr, 16 * dpr);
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
    static void boxBlur(QImage &img, int r, bool horizontal)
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
    QColor color_;
    QPixmap cache_;
    QSize cacheFor_;
    qreal cacheDpr_ = 1;
};

bool isTextField(QObject *o)
{
    return qobject_cast<QLineEdit *>(o) || qobject_cast<QTextEdit *>(o) || qobject_cast<QPlainTextEdit *>(o)
           || qobject_cast<QAbstractSpinBox *>(o) || qobject_cast<QComboBox *>(o);
}
} // namespace

QString Card::kindLabel(const QString &kind)
{
    if (kind == "try") return "TRY IT";
    if (kind == "blank") return "FILL IN";
    if (kind == "read") return "READ";
    if (kind.isEmpty()) return QString();
    return kind.toUpper();
}

QString Card::kindIcon(const QString &kind)
{
    // Plain symbols every system font has.
    if (kind == "tour") return QString::fromUtf8("◎");        // ◎
    if (kind == "quiz") return "?";
    if (kind == "blank" || kind == "repair") return QString::fromUtf8("✎");   // ✎
    if (kind == "action") return QString::fromUtf8("▶");      // ▶
    if (kind == "try") return QString::fromUtf8("✓");         // ✓
    if (kind == "predict") return QString::fromUtf8("↗");     // ↗
    if (kind == "challenge") return QString::fromUtf8("⚑");   // ⚑
    if (kind == "recap") return QString::fromUtf8("★");       // ★
    return QString::fromUtf8("◆");                            // ◆ read
}

Card::Card(QWidget *window) : QFrame(window)
{
    setObjectName("tutorialCard");
    setAccessibleName("Tutorial step");
    setAccessibleDescription("The current lesson step. Ctrl+Alt+T moves focus here; Enter runs the primary action, "
                             "Alt+Left goes back and Esc pauses.");
    setFrameShape(QFrame::NoFrame);
    setAutoFillBackground(false);
    setAttribute(Qt::WA_StyledBackground);
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(1, 1, 1, 1);
    v->setSpacing(0);

    progress_ = new QProgressBar;
    progress_->setObjectName("tutorialCardProgress");
    progress_->setRange(0, 1000);
    progress_->setTextVisible(false);
    progress_->setFixedHeight(4);
    progress_->setAccessibleName("Lesson progress");
    v->addWidget(progress_);

    header_ = new QWidget;
    header_->setObjectName("tutorialCardHeader");
    header_->setCursor(Qt::OpenHandCursor);
    auto *h = new QHBoxLayout(header_);
    h->setContentsMargins(18, 12, 12, 0);
    h->setSpacing(10);
    icon_ = new QLabel;
    icon_->setObjectName("tutorialCardIcon");
    h->addWidget(icon_);
    step_ = new QLabel;
    step_->setObjectName("tutorialCardStep");
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setLetterSpacing(QFont::PercentageSpacing, 112);
    step_->setFont(mono);
    h->addWidget(step_, 1);
    // D-258 Task 17: Ask agent, shown while the player has an agent route.
    ask_ = new QToolButton;
    ask_->setObjectName("tutorialCardAskAgent");
    ask_->setText("Ask");   // not "?": the quiz kind icon is one
    ask_->setToolTip("Ask agent about this step");
    ask_->setAccessibleName("Ask agent");
    ask_->setAutoRaise(true);
    ask_->hide();
    h->addWidget(ask_);
    map_ = new QToolButton;
    map_->setObjectName("tutorialCardMap");
    map_->setText(QString::fromUtf8("☰"));   // ☰
    map_->setToolTip("Lesson map");
    map_->setAccessibleName("Lesson map");
    map_->setAutoRaise(true);
    h->addWidget(map_);
    pause_ = new QToolButton;
    pause_->setObjectName("tutorialCardPause");
    pause_->setAutoRaise(true);
    h->addWidget(pause_);
    setPaused(false);
    header_->installEventFilter(this);
    step_->installEventFilter(this);
    icon_->installEventFilter(this);
    v->addWidget(header_);

    // The body scrolls when the step is taller than the window allows
    // (fitHeight); the header and footer stay in view.
    body_ = new QWidget;
    body_->setObjectName("tutorialCardBody");
    auto *b = new QVBoxLayout(body_);
    b->setContentsMargins(18, 10, 18, 4);
    b->setSpacing(10);
    title_ = new QLabel;
    title_->setObjectName("tutorialCardTitle");
    title_->setWordWrap(true);
    QFont tf = title_->font();
    tf.setBold(true);
    tf.setPointSizeF(tf.pointSizeF() * 1.45);
    title_->setFont(tf);
    b->addWidget(title_);
    text_ = new QLabel;
    text_->setObjectName("tutorialCardText");
    text_->setWordWrap(true);
    text_->setTextFormat(Qt::RichText);
    text_->setTextInteractionFlags(Qt::TextBrowserInteraction);
    text_->setOpenExternalLinks(false);
    b->addWidget(text_);
    slot_ = new QVBoxLayout;
    slot_->setContentsMargins(0, 0, 0, 0);
    slot_->setSpacing(6);
    b->addLayout(slot_);
    feedbackLabel_ = new QLabel;
    feedbackLabel_->setObjectName("tutorialCardFeedback");
    feedbackLabel_->setWordWrap(true);
    feedbackLabel_->setTextFormat(Qt::RichText);
    feedbackLabel_->setAccessibleName("Feedback");
    feedbackLabel_->hide();
    b->addWidget(feedbackLabel_);
    scroll_ = new QScrollArea;
    scroll_->setObjectName("tutorialCardScroll");
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll_->setWidget(body_);
    scroll_->viewport()->setAutoFillBackground(false);
    body_->setAutoFillBackground(false);
    v->addWidget(scroll_);

    foot_ = new QWidget;
    foot_->setObjectName("tutorialCardFooter");
    auto *foot = new QHBoxLayout(foot_);
    foot->setContentsMargins(18, 12, 18, 18);
    foot->setSpacing(8);
    back_ = new QPushButton("Back");
    back_->setObjectName("tutorialCardBack");
    back_->setFlat(true);
    foot->addWidget(back_);
    for (int i = 0; i < 3; ++i) {
        auto *l = new QPushButton;
        l->setObjectName(QString("tutorialCardHelp%1").arg(i));
        l->setFlat(true);
        l->hide();
        foot->addWidget(l);
        help_ << l;
        connect(l, &QPushButton::clicked, this, [this, i] {
            if (onHelp) onHelp(i);
        });
    }
    foot->addStretch(1);
    primary_ = new QPushButton;
    primary_->setObjectName("tutorialCardPrimary");
    foot->addWidget(primary_);
    v->addWidget(foot_);

    connect(primary_, &QPushButton::clicked, this, [this] {
        if (onPrimary) onPrimary();
    });
    connect(back_, &QPushButton::clicked, this, [this] {
        if (onBack) onBack();
    });
    connect(map_, &QToolButton::clicked, this, [this] {
        if (onMap) onMap();
    });
    connect(pause_, &QToolButton::clicked, this, [this] {
        if (onPause) onPause();
    });
    connect(ask_, &QToolButton::clicked, this, [this] {
        if (onAskAgent) onAskAgent();
    });

    setGraphicsEffect(new CardShadow(withAlpha(palette().color(QPalette::Shadow), 0.55), this));
    setCardWidth(360);
    restyle();
    // Keys pressed on any of the card's controls (and the activity's).
    qApp->installEventFilter(this);
    hide();
}

void Card::setPaused(bool paused)
{
    pause_->setText(paused ? QString::fromUtf8("▶") : QString::fromUtf8("❚❚"));
    pause_->setToolTip(paused ? "Resume" : "Pause (Esc)");
    pause_->setAccessibleName(paused ? "Resume" : "Pause");
}

void Card::setAskAgent(bool visible)
{
    ask_->setVisible(visible);
}

void Card::setStep(int number, int total, const QString &kind, double progress)
{
    QString label = QString("STEP %1 OF %2").arg(number).arg(total);
    const QString k = kindLabel(kind);
    if (!k.isEmpty()) label += QString::fromUtf8(" · ") + k;
    step_->setText(label);
    icon_->setText(kindIcon(kind));
    progress_->setValue(qBound(0, int(progress * 1000 + 0.5), 1000));
}

void Card::setStepLabel(const QString &text)
{
    step_->setText(text.toUpper());
}

void Card::setTitle(const QString &t)
{
    title_->setText(t);
    title_->setVisible(!t.isEmpty());
}

void Card::setText(const QString &t)
{
    text_->setText(t);
    text_->setVisible(!t.isEmpty());
}

void Card::setActivity(QWidget *w)
{
    if (activity_ == w) return;
    scroll_->verticalScrollBar()->setValue(0);   // a new step starts at its top
    if (activity_) {
        // Out of the layout now, so the card's size is right in this frame.
        activity_->hide();
        slot_->removeWidget(activity_);
        activity_->deleteLater();
    }
    activity_ = w;
    if (w) {
        slot_->addWidget(w);
        w->show();
    }
    adjustSize();
}

QString Card::feedbackText() const
{
    return feedbackLabel_->isVisible() ? feedbackLabel_->text() : QString();
}

void Card::setFeedback(Feedback state, const QString &text)
{
    const bool changed = state != feedback_ || text != feedbackLabel_->text();
    feedback_ = text.isEmpty() ? Feedback::None : state;
    feedbackLabel_->setText(text);
    feedbackLabel_->setVisible(feedback_ != Feedback::None);
    restyle();
    // The strip is a live region: feedback is announced to screen readers.
    if (changed && feedback_ != Feedback::None) {
        QString plain = text;
        plain.remove(QRegularExpression("<[^>]*>"));
        Announce::say(feedbackLabel_, plain, feedback_ == Feedback::TryAgain);
    }
}

void Card::setPrimary(const QString &text, bool enabled)
{
    primary_->setText(text);
    primary_->setVisible(!text.isEmpty());
    primary_->setEnabled(enabled);
}

void Card::setBack(bool visible, bool enabled)
{
    back_->setVisible(visible);
    back_->setEnabled(enabled);
}

void Card::setHelp(const QStringList &labels)
{
    for (int i = 0; i < help_.size(); ++i) {
        help_[i]->setVisible(i < labels.size());
        if (i < labels.size()) help_[i]->setText(labels[i]);
    }
}

void Card::setCardWidth(int dp)
{
    setFixedWidth(qBound(300, dp <= 0 ? 360 : dp, 420));
    if (limit_ > 0) fitHeight(limit_);
}

void Card::fitHeight(int limit)
{
    // FIX: a long step (text, a quiz with long choices) grew the card past
    // the window, which cut off its bottom and its buttons. The body's
    // height for the card's width is used up to what the window leaves after
    // the header, the footer and the progress bar; past that it scrolls.
    limit_ = limit;
    if (auto *l = layout()) l->activate();
    const int width = qMax(1, this->width() - 2);
    auto natural = [&](int w) {
        return body_->hasHeightForWidth() ? body_->heightForWidth(w) : body_->sizeHint().height();
    };
    const int chrome = 2 + progress_->height() + header_->sizeHint().height() + foot_->sizeHint().height();
    int want = natural(width);
    const int room = limit > 0 ? limit - chrome : want;
    if (want > room) want = qMax(qMin(room, natural(width - scroll_->verticalScrollBar()->sizeHint().width())), 80);
    if (scroll_->height() != want || scroll_->minimumHeight() != want) scroll_->setFixedHeight(want);
}

void Card::changeEvent(QEvent *e)
{
    QFrame::changeEvent(e);
    if (!styling_ && (e->type() == QEvent::PaletteChange || e->type() == QEvent::ApplicationPaletteChange)) restyle();
}

void Card::restyle()
{
    if (styling_) return;
    styling_ = true;
    const QPalette p = qApp->palette();
    const QColor window = p.color(QPalette::Window), text = p.color(QPalette::WindowText);
    const QColor accent = p.color(QPalette::Highlight);
    const bool dark = window.lightness() < 128;
    const QColor back = dark ? window.darker(110) : window.lighter(103);
    QColor accent2 = accent.toHsl();
    accent2.setHsl((accent2.hslHue() + 60) % 360, accent2.hslSaturation(), accent2.lightness());
    const QColor muted = mix(back, text, 0.6);
    // Feedback tints: a hue mixed into the card's own background, so the
    // strip reads in light and dark themes alike; grey for could not check.
    QColor hue;
    switch (feedback_) {
    case Feedback::Correct: hue = QColor::fromHsl(150, 150, 110); break;
    case Feedback::TryAgain: hue = QColor::fromHsl(38, 200, 120); break;
    case Feedback::CouldNotCheck: hue = muted; break;
    default: hue = accent; break;
    }
    const QColor fbBack = mix(back, hue, feedback_ == Feedback::CouldNotCheck ? 0.10 : 0.16);
    QString css = QString("QFrame#tutorialCard { background: %1; border: 1px solid %2; border-radius: 16px; }"
                          "QProgressBar#tutorialCardProgress { background: %3; border: none; border-top-left-radius: 15px;"
                          " border-top-right-radius: 15px; }"
                          "QProgressBar#tutorialCardProgress::chunk { background: %4; }"
                          "QScrollArea#tutorialCardScroll, QScrollArea#tutorialCardScroll > QWidget,"
                          " QWidget#tutorialCardBody { background: transparent; border: none; }"
                          "QLabel#tutorialCardStep, QLabel#tutorialCardIcon { color: %4; }"
                          "QLabel#tutorialCardText { color: %5; }"
                          "QLabel#tutorialCardFeedback { background: %6; border: 1px solid %7; border-radius: 9px;"
                          " padding: 8px 11px; color: %8; }"
                          "QPushButton#tutorialCardBack, QPushButton[flat=\"true\"] { color: %5; border: none; padding: 6px 4px; }"
                          "QPushButton#tutorialCardBack:disabled { color: %9; }"
                          "QPushButton#tutorialCardPrimary { color: white; font-weight: bold; border: none; border-radius: 12px;"
                          " padding: 10px 20px; background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 %4, stop:1 %10); }"
                          "QPushButton#tutorialCardPrimary:disabled { background: %9; color: %3; }"
                          "QPushButton#tutorialCardPrimary:focus { border: 2px solid %8; }")
                      .arg(rgba(back), rgba(withAlpha(accent, 0.55)), rgba(mix(back, text, 0.12)), rgba(accent),
                           rgba(mix(back, text, 0.82)), rgba(fbBack), rgba(withAlpha(hue, 0.45)), rgba(text),
                           rgba(withAlpha(muted, 0.6)))
                      .arg(rgba(accent2));
    setStyleSheet(css);
    if (auto *shadow = dynamic_cast<CardShadow *>(graphicsEffect()))
        shadow->setColor(withAlpha(p.color(QPalette::Shadow), 0.55));
    styling_ = false;
}

bool Card::eventFilter(QObject *o, QEvent *e)
{
    // Dragging by the header (its labels included, its buttons not).
    if ((o == header_ || o == step_ || o == icon_) && parentWidget()) {
        if (e->type() == QEvent::MouseButtonPress) {
            auto *m = static_cast<QMouseEvent *>(e);
            if (m->button() == Qt::LeftButton) {
                pressing_ = true;
                pressOffset_ = mapFromGlobal(m->globalPosition().toPoint());
                header_->setCursor(Qt::ClosedHandCursor);
                return true;
            }
        } else if (e->type() == QEvent::MouseMove && pressing_) {
            auto *m = static_cast<QMouseEvent *>(e);
            QPoint to = parentWidget()->mapFromGlobal(m->globalPosition().toPoint()) - pressOffset_;
            const QRect area = parentWidget()->rect();
            to.setX(qBound(area.left(), to.x(), qMax(area.left(), area.right() - width())));
            to.setY(qBound(area.top(), to.y(), qMax(area.top(), area.bottom() - height())));
            move(to);
            dragged_ = true;
            draggedPos_ = to;
            return true;
        } else if (e->type() == QEvent::MouseButtonRelease && pressing_) {
            pressing_ = false;
            header_->setCursor(Qt::OpenHandCursor);
            return true;
        }
    }
    if (e->type() == QEvent::KeyPress && isVisible()) {
        auto *w = qobject_cast<QWidget *>(o);
        if (w && (w == this || isAncestorOf(w)) && w->hasFocus()) {
            auto *k = static_cast<QKeyEvent *>(e);
            if (k->key() == Qt::Key_Escape && k->modifiers() == Qt::NoModifier) {
                if (onPause) onPause();
                return true;
            }
            if (k->key() == Qt::Key_Left && k->modifiers() == Qt::AltModifier) {
                if (back_->isVisible() && back_->isEnabled() && onBack) onBack();
                return true;
            }
            if ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && !isTextField(w)) {
                // A focused button runs itself; anything else runs the primary.
                if (auto *b = qobject_cast<QAbstractButton *>(w); b && b != primary_) {
                    if (b->isEnabled()) b->click();
                    return true;
                }
                if (primary_->isVisible() && primary_->isEnabled()) primary_->click();
                return true;
            }
        }
    }
    return QFrame::eventFilter(o, e);
}

} // namespace Tutorial
