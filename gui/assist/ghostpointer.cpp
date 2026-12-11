#include "assist/ghostpointer.h"
#include "motion.h"
#include "theme.h"
#include <QPainter>
#include <QPainterPath>
#include <QTimer>

namespace Assist {
namespace {
const char *Channel = "agentPointer";
}

GhostPointer::GhostPointer(QWidget *window) : QWidget(window)
{
    setObjectName("agentGhostPointer");
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TranslucentBackground);
    setFocusPolicy(Qt::NoFocus);
    setAccessibleName("Agent pointer");
    QFont f = font();
    f.setBold(true);
    const QFontMetrics fm(f);
    resize(14 + fm.horizontalAdvance("Agent") + 18, 18 + fm.height() + 8);
    hide();
}

void GhostPointer::travel(QWidget *window, const QPoint &tip, std::function<void()> arrived)
{
    const int serial = ++serial_;   // an older move's done sees a newer serial
    if (window && parentWidget() != window) {
        Motion::finish(this, Channel);
        setParent(window);
        hide();
    }
    arrived_ = std::move(arrived);
    travelling_ = true;
    QPoint from = pos();
    if (!isVisible() && parentWidget()) {
        // Start from the Agent dock's side of the window.
        from = QPoint(parentWidget()->width() - width(), parentWidget()->height() / 2);
    }
    move(from);
    show();
    raise();
    // Full: 700 ms of travel; Reduced and Off: there at once.
    const int ms = Motion::mode() == Motion::Mode::Full ? int(TravelMs * Motion::scale()) : 0;
    Motion::animate(this, Channel, QPointF(from), QPointF(tip), ms, Motion::inOut(),
                    [this](const QVariant &v) { move(v.toPointF().toPoint()); },
                    [this, serial] {
                        if (serial != serial_) return;
                        travelling_ = false;
                        raise();
                        auto done = std::move(arrived_);
                        arrived_ = nullptr;
                        QTimer::singleShot(HideMs, this, [this, serial] {
                            if (serial == serial_ && !travelling_) hide();
                        });
                        if (done) done();
                    });
}

void GhostPointer::stop()
{
    ++serial_;
    arrived_ = nullptr;
    travelling_ = false;
    if (Motion::running(this, Channel)) {
        // Finishing would run the old done; the serial makes it a no-op.
        Motion::finish(this, Channel);
    }
    hide();
}

void GhostPointer::paintEvent(QPaintEvent *)
{
    const auto &t = Theme::tokens(Theme::current());
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    // The arrow, tip at (1, 1), as the system arrow is drawn.
    QPainterPath arrow;
    arrow.moveTo(1, 1);
    arrow.lineTo(1, 19);
    arrow.lineTo(6, 14.5);
    arrow.lineTo(9.5, 22);
    arrow.lineTo(12.5, 20.5);
    arrow.lineTo(9, 13.5);
    arrow.lineTo(15, 13.5);
    arrow.closeSubpath();
    p.setPen(QPen(Qt::white, 1.4));
    p.setBrush(t.agentAccent);
    p.drawPath(arrow);
    // The label below and to the right of the tip.
    QFont f = font();
    f.setBold(true);
    p.setFont(f);
    const QString text = "Agent";
    const QRect box(14, 18, p.fontMetrics().horizontalAdvance(text) + 14, p.fontMetrics().height() + 4);
    p.setPen(Qt::NoPen);
    p.setBrush(t.agentAccent);
    p.drawRoundedRect(box, box.height() / 2.0, box.height() / 2.0);
    p.setPen(Qt::white);
    p.drawText(box, Qt::AlignCenter, text);
}

}  // namespace Assist
