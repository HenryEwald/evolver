// gui/feedback.cpp
// D-252 phase 3 feedback widgets (feedback.h).
#include "feedback.h"
#include "announce.h"
#include "motionwidgets.h"
#include "theme.h"
#include <QAbstractScrollArea>
#include <QEnterEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QShortcut>
#include <QToolButton>
#include <QVariantAnimation>

namespace {
int overlays = -1;   // -1: follow the verification lock
bool visibleNow(QWidget *w)
{
    return w && w->isVisible() && w->window() && !(w->window()->windowState() & Qt::WindowMinimized);
}

// Paints the decaying highlight over a target; one per target, retargeted.
class FlashOverlay : public QWidget {
public:
    explicit FlashOverlay(QWidget *target) : QWidget(target)
    {
        setObjectName("motionFlash");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFocusPolicy(Qt::NoFocus);
    }
    double level = 0;
protected:
    void paintEvent(QPaintEvent *) override
    {
        QColor c = Theme::tokens(Theme::current()).accent;
        c.setAlphaF(0.34 * level);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRoundedRect(QRectF(rect()), 3, 3);
    }
};
} // namespace

bool Feedback::overlaysEnabled() { return overlays < 0 ? !Motion::verificationLocked() : overlays == 1; }
void Feedback::setOverlaysEnabled(bool on) { overlays = on ? 1 : 0; }

bool Feedback::flash(QWidget *target)
{
    const int ms = Motion::duration(Motion::Flash);
    if (!target || ms <= 0 || !visibleNow(target)) return false;
    // FlashOverlay has no Q_OBJECT, so Qt 6.8's findChild<FlashOverlay *> does
    // not compile; find it by its object name instead.
    auto overlay = static_cast<FlashOverlay *>(target->findChild<QWidget *>("motionFlash", Qt::FindDirectChildrenOnly));
    if (!overlay) overlay = new FlashOverlay(target);
    overlay->setGeometry(target->rect());
    overlay->show();
    overlay->raise();
    QPointer<FlashOverlay> self(overlay);
    // A new value restarts the decay at full strength.
    Motion::animate(overlay, "flash", 1.0, 0.0, ms, Motion::out(),
        [self](const QVariant &v) { if (self) { self->level = v.toDouble(); self->update(); } },
        [self] { if (self) self->hide(); });
    if (auto a = Motion::running(overlay, "flash")) a->setStartValue(1.0);
    overlay->level = 1;
    overlay->update();
    return true;
}

Feedback::Kind Feedback::classify(const QString &text)
{
    static const QRegularExpression error(QStringLiteral("\\b(refused|failed|fail|cannot|could not|invalid|error|not sent|unavailable)\\b"),
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression warning(QStringLiteral("\\b(busy|cancelled|unsaved|problems|first|select|needs|warning|retained|suppressed|fix)\\b"),
                                            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression good(QStringLiteral("\\b(saved|loaded|exported|copied|applied|placed|projected|refreshed|removed|new design)\\b"),
                                         QRegularExpression::CaseInsensitiveOption);
    if (error.match(text).hasMatch()) return Kind::Error;
    if (warning.match(text).hasMatch()) return Kind::Warning;
    if (good.match(text).hasMatch()) return Kind::Good;
    return Kind::Info;
}

QString Feedback::kindName(Kind kind)
{
    switch (kind) {
    case Kind::Auto: return "auto";
    case Kind::Status: return "status";
    case Kind::Info: return "info";
    case Kind::Good: return "good";
    case Kind::Warning: return "warning";
    case Kind::Error: return "error";
    }
    return QString();
}

Feedback::RunCount Feedback::runCount(const QJsonObject &solver)
{
    RunCount c;
    bool a = false, b = false;
    const int done = solver.value("iterations_done").toString().toInt(&a);
    const int requested = solver.value("iterations_requested").toString().toInt(&b);
    if (a && b && requested > 0 && done >= 0 && done <= requested) { c.known = true; c.done = done; c.requested = requested; }
    return c;
}

QString Feedback::stopLabel(const RunCount &count)
{
    return count.known ? QString("Stop (%1/%2)").arg(count.done).arg(count.requested) : QString("Stop");
}

// ---- BusyLine ----------------------------------------------------------------

BusyLine::BusyLine(QWidget *parent) : QWidget(parent)
{
    setObjectName("engineBusyLine");
    setAccessibleName("Engine running");
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    hide();
    delay.setSingleShot(true);
    hold.setSingleShot(true);
    connect(&delay, &QTimer::timeout, this, [this] {
        if (!wanted || !Feedback::overlaysEnabled()) return;
        place();
        show();
        raise();
        ++shownCount;
        visibleFor.start();
        if (Motion::loops()) {
            if (!sweep) {
                sweep = new QVariantAnimation(this);
                sweep->setStartValue(0.0);
                sweep->setEndValue(1.0);
                sweep->setLoopCount(-1);
                connect(sweep, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { phase = v.toDouble(); update(); });
            }
            sweep->setDuration(qMax(1, int(1200 * Motion::scale())));
            sweep->start();
        }
    });
    connect(&hold, &QTimer::timeout, this, [this] {
        if (wanted) return;
        if (sweep) sweep->stop();
        hide();
    });
    parent->installEventFilter(this);
}

void BusyLine::place() { if (parentWidget()) setGeometry(0, parentWidget()->height() - 2, parentWidget()->width(), 2); }

bool BusyLine::eventFilter(QObject *object, QEvent *event)
{
    if (object == parentWidget() && event->type() == QEvent::Resize) place();
    return QWidget::eventFilter(object, event);
}

void BusyLine::setBusy(bool on)
{
    if (on == wanted) return;
    wanted = on;
    if (on) {
        hold.stop();
        if (!isVisible()) delay.start(ShowDelay);
        else if (sweep && Motion::loops() && sweep->state() != QAbstractAnimation::Running) sweep->start();
        return;
    }
    delay.stop();
    if (!isVisible()) return;
    const int left = MinimumVisible - int(visibleFor.elapsed());
    if (left > 0) hold.start(left);
    else { if (sweep) sweep->stop(); hide(); }
}

void BusyLine::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QColor accent = Theme::tokens(Theme::current()).accent;
    if (!sweep || sweep->state() != QAbstractAnimation::Running) {
        p.fillRect(rect(), accent);
        return;
    }
    QColor faint = accent;
    faint.setAlphaF(0.25);
    p.fillRect(rect(), faint);
    const int segment = qMax(40, width() / 4);
    const int x = int((width() + segment) * phase) - segment;
    QLinearGradient g(x, 0, x + segment, 0);
    QColor clear = accent;
    clear.setAlphaF(0);
    g.setColorAt(0, clear);
    g.setColorAt(0.5, accent);
    g.setColorAt(1, clear);
    p.fillRect(QRect(x, 0, segment, height()), g);
}

// ---- notices -------------------------------------------------------------------

namespace {
QColor kindColour(Feedback::Kind k)
{
    const auto &t = Theme::tokens(Theme::current());
    switch (k) {
    case Feedback::Kind::Good: return t.axisY;
    case Feedback::Kind::Warning: return t.warning;
    case Feedback::Kind::Error: return t.error;
    default: return t.accent;
    }
}
constexpr int CardWidth = 340, Pad = 10;
}

NoticeHost::NoticeHost(QWidget *window, QWidget *anchorWidget) : QWidget(window), anchor(anchorWidget)
{
    setObjectName("noticeHost");
    setAccessibleName("Notices");
    setAttribute(Qt::WA_TransparentForMouseEvents, false);
    setFocusPolicy(Qt::NoFocus);
    hide();
    window->installEventFilter(this);
    if (anchorWidget) anchorWidget->installEventFilter(this);
}

bool NoticeHost::eventFilter(QObject *object, QEvent *event)
{
    if ((object == parentWidget() || object == anchor) &&
        (event->type() == QEvent::Resize || event->type() == QEvent::Move || event->type() == QEvent::Show || event->type() == QEvent::Hide))
        QTimer::singleShot(0, this, [this] { relayout(); });
    return QWidget::eventFilter(object, event);
}

QList<NoticeCard *> NoticeHost::cards() const
{
    QList<NoticeCard *> list;
    for (const auto &c : shown) if (c) list.append(c);
    return list;
}

NoticeCard *NoticeHost::post(const Notice &input)
{
    Notice n = input;
    if (n.kind == Feedback::Kind::Auto) n.kind = Feedback::classify(n.text);
    n.time = QDateTime::currentDateTime();
    kept.prepend(n);
    while (kept.size() > HistorySize) kept.removeLast();
    // Errors and warnings are assertive; the rest polite.
    Announce::say(parentWidget(), QString(n.text).replace(QLatin1Char('\n'), QLatin1String(". ")),
                  n.kind == Feedback::Kind::Error);
    if (!Feedback::overlaysEnabled()) return nullptr;
    // A repeated notice replaces the shown copy instead of stacking: warnings
    // stay until dismissed, and three copies covered the Design command
    // dialog's OK and Cancel.
    for (auto same : cards())
        if (same->notice().kind == n.kind && same->notice().text == n.text) {
            shown.removeAll(same);
            same->deleteLater();
        }
    auto card = new NoticeCard(this, n);
    shown.append(card);
    // At most three: the oldest leaves at once.
    QList<NoticeCard *> live = cards();
    while (live.size() > MaxShown) {
        auto oldest = live.takeFirst();
        shown.removeAll(oldest);
        oldest->deleteLater();
    }
    show();
    raise();
    relayout();
    card->enter();
    return card;
}

void NoticeHost::remove(NoticeCard *card)
{
    shown.removeAll(card);
    card->deleteLater();
    QTimer::singleShot(0, this, [this] { relayout(); });
}

void NoticeHost::relayout()
{
    const auto list = cards();
    if (list.isEmpty() || !parentWidget()) { hide(); return; }
    int height = 0;
    for (auto c : list) height += c->sizeHint().height() + 6;
    QRect area = parentWidget()->rect();
    if (anchor && anchor->isVisible()) area = QRect(anchor->mapTo(parentWidget(), QPoint(0, 0)), anchor->size());
    const int right = area.right() - 12, bottom = area.bottom() - bottomReserve;
    setGeometry(right - CardWidth, bottom - height, CardWidth, height);
    int y = 0;
    for (auto c : list) {
        const int h = c->sizeHint().height();
        c->setGeometry(0, y, CardWidth, h);
        c->show();
        y += h + 6;
    }
    raise();
}

QToolButton *NoticeHost::historyButton(QWidget *parent)
{
    auto button = new QToolButton(parent);
    button->setObjectName("noticeHistoryButton");
    button->setText("Notices");
    button->setToolTip("Recent notices (the last 20)");
    button->setAccessibleName("Notice history");
    button->setAutoRaise(true);
    button->setPopupMode(QToolButton::InstantPopup);
    auto menu = new QMenu(button);
    menu->setObjectName("noticeHistoryMenu");
    button->setMenu(menu);
    connect(menu, &QMenu::aboutToShow, this, [this, menu] {
        menu->clear();
        if (kept.isEmpty()) { menu->addAction("No notices yet")->setEnabled(false); return; }
        for (const auto &n : kept) {
            auto a = menu->addAction(n.time.toString("HH:mm:ss") + "  " +
                                     QString(n.text).replace(QLatin1Char('\n'), QLatin1String(" - ")).left(120) +
                                     (n.action.isEmpty() ? QString() : "  - " + n.action));
            a->setToolTip(n.text);
            if (n.run) connect(a, &QAction::triggered, this, n.run);
        }
    });
    return button;
}

NoticeCard::NoticeCard(NoticeHost *h, const Notice &n) : QWidget(h), host(h), data(n)
{
    setObjectName("notice");
    setProperty("noticeKind", Feedback::kindName(n.kind));
    setAccessibleName(n.text);
    setAccessibleDescription(Feedback::kindName(n.kind) + " notice");
    setFocusPolicy(Qt::TabFocus);
    setMouseTracking(true);
    setToolTip(n.text);
    left = (n.kind == Feedback::Kind::Error || n.kind == Feedback::Kind::Warning) ? 0 : int(NoticeHost::LifeMs * qMax(0.25, Motion::scale()));
    life.setSingleShot(true);
    connect(&life, &QTimer::timeout, this, [this] { dismiss(); });
    tick.setInterval(50);
    connect(&tick, &QTimer::timeout, this, [this] { update(); });
}

// A notice's text is a headline, wrapped, and optional detail lines after a
// newline (a folder, a path), drawn muted on one line each and elided in the
// middle so a path never breaks inside a name.
namespace {
QString headline(const QString &text) { return text.section('\n', 0, 0); }
QStringList details(const QString &text) { return text.section('\n', 1).split('\n', Qt::SkipEmptyParts); }
}

QSize NoticeCard::sizeHint() const
{
    const QFontMetrics m(font());
    const int textWidth = CardWidth - 2 * Pad - 6 - 18;
    const QRect r = m.boundingRect(QRect(0, 0, textWidth, 2000), Qt::TextWordWrap, headline(data.text));
    const int detailRows = int(details(data.text).size()) * (m.height() + 2);
    const int actionRow = data.action.isEmpty() ? 0 : m.height() + 6;
    return QSize(CardWidth, qMax(36, r.height() + detailRows + 2 * Pad + actionRow + 2));
}

QRect NoticeCard::closeRect() const { return QRect(width() - Pad - 14, Pad - 2, 16, 16); }
QRect NoticeCard::actionRect() const
{
    if (data.action.isEmpty()) return {};
    const QFontMetrics m(font());
    const int w = m.horizontalAdvance(data.action) + 12;
    return QRect(width() - Pad - w, height() - Pad - m.height() - 2, w, m.height() + 4);
}

int NoticeCard::remaining() const
{
    if (left <= 0) return 0;
    return pausedNow || !running.isValid() ? left : qMax(0, left - int(running.elapsed()));
}

void NoticeCard::enter()
{
    QPointer<NoticeCard> self(this);
    const int fade = Motion::duration(Motion::Emphasis);
    offset = Motion::slide();
    alpha = fade > 0 ? 0 : 1;
    Motion::animate(this, "enter", 0.0, 1.0, fade, Motion::out(), [self](const QVariant &v) {
        if (!self) return;
        const double t = v.toDouble();
        self->alpha = t;
        self->offset = Motion::slide() * (1 - t);
        self->update();
    });
    startLife();
}

void NoticeCard::startLife()
{
    if (left <= 0 || leaving) return;
    running.start();
    life.start(left);
    tick.start();
}

void NoticeCard::enterEvent(QEnterEvent *e)
{
    QWidget::enterEvent(e);
    if (left > 0 && !pausedNow) {
        left = remaining();
        life.stop();
        tick.stop();
        pausedNow = true;
        update();
    }
}

void NoticeCard::leaveEvent(QEvent *e)
{
    QWidget::leaveEvent(e);
    if (pausedNow) {
        pausedNow = false;
        startLife();
    }
}

void NoticeCard::dismiss()
{
    if (leaving) return;
    leaving = true;
    life.stop();
    tick.stop();
    QPointer<NoticeCard> self(this);
    Motion::animate(this, "leave", alpha, 0.0, Motion::exitDuration(Motion::Standard), Motion::out(),
        [self](const QVariant &v) { if (self) { self->alpha = v.toDouble(); self->update(); } },
        [self] { if (self) self->host->remove(self); });
}

void NoticeCard::mouseReleaseEvent(QMouseEvent *e)
{
    if (closeRect().contains(e->position().toPoint())) { dismiss(); return; }
    if (actionRect().contains(e->position().toPoint())) {
        auto run = data.run;
        dismiss();
        if (run) run();
        return;
    }
    QWidget::mouseReleaseEvent(e);
}

void NoticeCard::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape || e->key() == Qt::Key_Delete) { dismiss(); return; }
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && data.run) { auto run = data.run; dismiss(); run(); return; }
    QWidget::keyPressEvent(e);
}

void NoticeCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(alpha);
    p.translate(0, offset);
    const auto &t = Theme::tokens(Theme::current());
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(t.border, 1));
    p.setBrush(t.raised);
    p.drawRoundedRect(box, 6, 6);
    const QColor kind = kindColour(data.kind);
    p.setPen(Qt::NoPen);
    p.setBrush(kind);
    p.drawRoundedRect(QRectF(0, 0, 4, height()), 2, 2);
    p.setPen(t.text);
    const QRect textRect(Pad + 6, Pad, width() - 2 * Pad - 6 - 18, height() - 2 * Pad);
    QRect drawn;
    p.drawText(textRect, Qt::TextWordWrap | Qt::AlignTop | Qt::AlignLeft, headline(data.text), &drawn);
    const QFontMetrics m(font());
    int y = drawn.bottom() + 3;
    p.setPen(t.mutedText);
    for (const auto &line : details(data.text)) {
        p.drawText(QRect(textRect.left(), y, textRect.width(), m.height()), Qt::AlignLeft | Qt::AlignVCenter,
                   m.elidedText(line, Qt::ElideMiddle, textRect.width()));
        y += m.height() + 2;
    }
    p.setPen(t.mutedText);
    p.drawText(closeRect(), Qt::AlignCenter, QString::fromUtf8("✕"));
    if (!data.action.isEmpty()) {
        p.setPen(QPen(t.accent, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(actionRect()).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
        p.drawText(actionRect(), Qt::AlignCenter, data.action);
    }
    const int total = int(NoticeHost::LifeMs * qMax(0.25, Motion::scale()));
    if (left > 0 && total > 0) {
        const double fraction = double(remaining()) / total;
        p.fillRect(QRectF(4, height() - 2, (width() - 8) * fraction, 2), kind);
    }
}

// ---- error banner ---------------------------------------------------------------

ErrorBanner::ErrorBanner(QWidget *parent) : QWidget(parent)
{
    setObjectName("commandErrorBanner");
    setAccessibleName("Command error");
    setAttribute(Qt::WA_StyledBackground);
    auto row = new QHBoxLayout(this);
    row->setContentsMargins(12, 6, 8, 6);
    label = new QLabel(this);
    label->setObjectName("commandErrorText");
    label->setWordWrap(false);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    row->addWidget(label, 1);
    guideButton = new QPushButton("Fix guide", this);
    guideButton->setObjectName("errorFixGuide");
    guideButton->hide();
    editButton = new QPushButton("Edit in Console", this);
    editButton->setObjectName("commandErrorEdit");
    dismissButton = new QPushButton("Dismiss", this);
    dismissButton->setObjectName("commandErrorDismiss");
    row->addWidget(guideButton);
    row->addWidget(editButton);
    row->addWidget(dismissButton);
    connect(guideButton, &QPushButton::clicked, this, [this] {
        if (openGuide) openGuide();
    });
    connect(editButton, &QPushButton::clicked, this, [this] {
        const QString c = failed;
        dismiss();
        if (editInConsole) editInConsole(c);
    });
    connect(dismissButton, &QPushButton::clicked, this, [this] { dismiss(); });
    setMaximumHeight(0);
    hide();
}

void ErrorBanner::grow(int to)
{
    target = to;
    QPointer<ErrorBanner> self(this);
    if (to > 0) show();
    Motion::animate(this, "height", maximumHeight(), to,
        to > 0 ? Motion::duration(Motion::Standard, true) : Motion::exitDuration(Motion::Standard, true), Motion::out(),
        [self](const QVariant &v) { if (self) self->setMaximumHeight(v.toInt()); },
        [self, to] { if (self && to == 0) self->hide(); });
}

void ErrorBanner::showError(const QString &command, const QString &detail, std::function<void()> guide)
{
    if (!Feedback::overlaysEnabled()) return;
    failed = command;
    openGuide = std::move(guide);
    guideButton->setVisible(bool(openGuide));
    const QString shown = command.size() > 60 ? command.left(57) + "..." : command;
    label->setText(detail.isEmpty() ? QString("“%1” failed.").arg(shown) : QString("“%1” failed: %2").arg(shown, detail));
    label->setToolTip(command + (detail.isEmpty() ? QString() : "\n" + detail));
    const auto &t = Theme::tokens(Theme::current());
    setStyleSheet(QString("QWidget#commandErrorBanner { background: %1; border-bottom: 1px solid %2; border-left: 4px solid %2; }")
                      .arg(t.raised.name(), t.error.name()));
    grow(qMax(32, layout()->sizeHint().height()));
    Announce::say(this, label->text(), true);
}

void ErrorBanner::dismiss() { grow(0); }

// ---- console pill ---------------------------------------------------------------

ConsoleJump::ConsoleJump(QAbstractScrollArea *console) : QWidget(console), area(console)
{
    setObjectName("consoleNewLines");
    setAttribute(Qt::WA_TransparentForMouseEvents, false);
    auto row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    button = new QPushButton(this);
    button->setObjectName("consoleNewLinesButton");
    button->setFocusPolicy(Qt::NoFocus);
    button->setCursor(Qt::PointingHandCursor);
    row->addWidget(button);
    connect(button, &QPushButton::clicked, this, [this] { jump(); });
    console->installEventFilter(this);
    console->viewport()->installEventFilter(this);
    connect(console->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int value) {
        if (value >= area->verticalScrollBar()->maximum() && count) { count = 0; sync(); }
    });
    // Ctrl+End always jumps to the end, wherever focus is in the console.
    auto end = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_End), console);
    end->setContext(Qt::WidgetWithChildrenShortcut);
    connect(end, &QShortcut::activated, this, [this] { jump(); });
    hide();
}

void ConsoleJump::linesArrived(int lines, bool following)
{
    if (following || lines <= 0) { if (following && count) { count = 0; sync(); } return; }
    count += lines;
    sync();
}

void ConsoleJump::sync()
{
    if (count <= 0 || !Feedback::overlaysEnabled()) { hide(); return; }
    button->setText(QString::fromUtf8("↓ %1 new line%2").arg(count).arg(count == 1 ? "" : "s"));
    button->setAccessibleName(button->text() + ", scroll to the end");
    const bool appearing = !isVisible();
    place();
    show();
    raise();
    if (appearing) Feedback::flash(button);
}

void ConsoleJump::place()
{
    adjustSize();
    const QRect v = area->viewport()->geometry();
    move(v.right() - width() - 12, v.bottom() - height() - 8);
}

bool ConsoleJump::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::Resize && isVisible()) place();
    return QWidget::eventFilter(o, e);
}

void ConsoleJump::jump()
{
    auto bar = area->verticalScrollBar();
    count = 0;
    sync();
    QPointer<QScrollBar> b(bar);
    Motion::animate(bar, "scroll", bar->value(), bar->maximum(), Motion::duration(Motion::Standard, true), Motion::out(),
        [b](const QVariant &v) { if (b) b->setValue(qMin(v.toInt(), b->maximum())); },
        [b] { if (b) b->setValue(b->maximum()); });
}

// ---- skeleton rows --------------------------------------------------------------

SkeletonRows::SkeletonRows(QWidget *panel) : QWidget(panel)
{
    setObjectName("skeletonRows");
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAccessibleName("Reading from the engine");
    hide();
    delay.setSingleShot(true);
    connect(&delay, &QTimer::timeout, this, [this] {
        if (!parentWidget() || !visibleNow(parentWidget())) return;
        setGeometry(QRect(0, 0, parentWidget()->width(), qMin(parentWidget()->height(), 110)));
        show();
        raise();
    });
}

void SkeletonRows::pending(bool on)
{
    if (!Feedback::overlaysEnabled()) return;
    if (on) { if (!isVisible()) delay.start(Delay); return; }
    delay.stop();
    if (isVisible()) Motion::crossfade(this, [this] { hide(); }, Motion::Fast);
}

void SkeletonRows::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto &t = Theme::tokens(Theme::current());
    p.fillRect(rect(), t.panel);
    QColor bar = t.raised;
    p.setPen(Qt::NoPen);
    p.setBrush(bar);
    const double widths[] = {0.9, 0.7, 0.85};
    for (int i = 0; i < 3; ++i)
        p.drawRoundedRect(QRectF(12, 14 + i * 28, (width() - 24) * widths[i], 14), 4, 4);
}
