#include "quickwheel.h"
#include "quickwheelgeometry.h"
#include "theme.h"
#include <QAbstractButton>
#include <QApplication>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QToolTip>

using WheelGeometry::diameter;
using WheelGeometry::hub;

bool QuickWheel::Entry::enabled() const
{
    return action ? action->isEnabled() : button && button->isEnabled();
}

bool QuickWheel::Entry::checked() const
{
    return action ? action->isChecked() : button && button->isChecked();
}

QString QuickWheel::Entry::tip() const
{
    const QString text = action ? action->toolTip() : button ? button->toolTip() : QString();
    return text.isEmpty() ? label : text;
}

void QuickWheel::bind(int i, const QString &label, const QString &icon, QAction *action)
{
    auto &e = entries.at(i);
    e.label = label;
    e.action = action;
    e.button = nullptr;
    e.normal = Theme::icon(icon, QColor("#bcd8ff"));
    e.highlighted = Theme::icon(icon, Qt::white);
    if (action)
        connect(action, &QAction::changed, this, [this] { update(); });
}

void QuickWheel::bind(int i, const QString &label, const QString &icon, QAbstractButton *button)
{
    bind(i, label, icon, static_cast<QAction *>(nullptr));
    entries[i].button = button;
}

QStringList QuickWheel::shortcuts() const
{
    QStringList result;
    for (const auto &e : entries)
        result << ((e.action || e.button) && !e.normal.isNull() ? e.label : QString());
    return result;
}

QSize QuickWheel::sizeHint() const
{
    const int side = qMax(diameter, fontMetrics().height() * 20);
    return {side, side};
}

void QuickWheel::openWheel(const QPoint &global, const QString &context)
{
    caption = context.toUpper();
    setAccessibleDescription("Clockwise from the top, keys 1 to 8: "+shortcuts().join(", "));
    setAccessibleName(context + " quick actions. Arrow keys select, Enter activates, Space opens full menu.");
    setWindowFlag(Qt::NoDropShadowWindowHint);
    // Windows blends a translucent window only when it is frameless; otherwise the corners are black.
    setWindowFlag(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    const auto screen = QApplication::screenAt(global);
    const QRect area = (screen ? screen : this->screen())->availableGeometry();
    const int side = qMin(sizeHint().width(), qMin(area.width(), area.height()));
    setFixedSize(side, side);
    const QPoint pos(qBound(area.left(), global.x()-side/2, area.right()+1-side),
                     qBound(area.top(), global.y()-side/2, area.bottom()+1-side));
    QMenu::exec(pos);
    // Leave the popup loop before opening forms, starting a tool or sending a command.
    if (chosen == hub) {
        QMenu full(parentWidget());
        full.setObjectName("quickFullMenu");
        full.setToolTipsVisible(true);
        full.addActions(actions());
        const bool dark = Theme::current() == Theme::Scheme::Dark;
        full.setStyleSheet(QString(
            "QMenu#quickFullMenu {background:%1;color:%2;border:1px solid %3;padding:5px;}"
            "QMenu#quickFullMenu::item {padding:5px 28px 5px 26px;border-radius:4px;}"
            "QMenu#quickFullMenu::item:selected {background:%4;}"
            "QMenu#quickFullMenu::item:disabled {color:%5;}"
            "QMenu#quickFullMenu::separator {height:1px;background:%3;margin:4px 6px;}")
            .arg(dark?"#222832":"#ffffff", dark?"#edf3fb":"#192434", dark?"#536073":"#bac5d3",
                 dark?"#30517a":"#d9eaff", dark?"#9ba9ba":"#697383"));
        full.exec(global);
    } else if (chosen >= 0) {
        const auto &e = entries[chosen];
        if (!e.enabled()) return;
        if (e.button) e.button->click();
        else if (auto menu = e.action->menu()) menu->exec(global);
        else e.action->trigger();
    }
}

int QuickWheel::hit(QPointF p) const
{
    return WheelGeometry::sector(p,width());
}

void QuickWheel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(QRectF(rect()).center());
    p.scale(double(width())/diameter, double(width())/diameter);
    p.setPen(QColor("#677486"));
    p.setBrush(QColor("#161c25"));
    p.drawEllipse(QPointF(),171,171);
    QFont f = font();
    f.setWeight(QFont::DemiBold);
    f.setPixelSize(13);
    p.setFont(f);
    for (int i=0; i<8; ++i) {
        const auto &e = entries[i];
        const bool active = hover==i && e.enabled();
        p.save();
        p.rotate(45*i);
        QPainterPath path;
        path.arcMoveTo(-166,-166,332,332,112);
        path.arcTo(-166,-166,332,332,112,-44);
        path.arcTo(-69,-69,138,138,68.8,42.4);
        path.closeSubpath();
        p.setPen(QPen(QColor(active?"#82bcff":"#495363"),active?1.6:0.8));
        p.setBrush(QColor(active?"#1465c9":e.checked()?"#304c70":"#282f3a"));
        p.drawPath(path);
        p.translate(0,-118);
        p.rotate(-45*i);
        if (!e.enabled()) p.setOpacity(0.52);
        (active?e.highlighted:e.normal).paint(&p, QRect(-12,-21,24,24));
        p.setPen(QColor("#edf3fb"));
        const int space = i==4 ? 80 : 88;
        p.drawText(QRect(-space/2,5,space,19),Qt::AlignCenter,
                   p.fontMetrics().elidedText(e.label,Qt::ElideRight,space));
        p.restore();
    }
    p.setBrush(QColor(hover==hub?"#304c70":"#191f29"));
    p.setPen(QColor(hover==hub?"#82bcff":"#495363"));
    p.drawEllipse(QPointF(),64,64);
    p.setPen(QColor("#edf3fb"));
    p.drawText(QRect(-56,17,112,22),Qt::AlignCenter,"Full menu");
    p.setPen(QPen(Qt::white,1.8,Qt::SolidLine,Qt::RoundCap));
    for (int y : {-2,4,10}) p.drawLine(-10,y,10,y);
    f.setPixelSize(11);
    f.setLetterSpacing(QFont::AbsoluteSpacing,1);
    p.setFont(f);
    p.setPen(QColor("#97c5ff"));
    p.drawText(QRect(-54,-32,108,22),Qt::AlignCenter,caption);
}

void QuickWheel::highlight(int i)
{
    if (hover==i) return;
    hover=i;
    QToolTip::hideText();
    update();
}

void QuickWheel::choose(int i)
{
    if (i<0 || (i!=hub && !entries[i].enabled())) return;
    chosen=i;
    close();
}

void QuickWheel::mouseMoveEvent(QMouseEvent *e) { highlight(hit(e->position())); }
void QuickWheel::leaveEvent(QEvent *) { highlight(-1); }

void QuickWheel::mousePressEvent(QMouseEvent *e)
{
    pressed=hit(e->position());
    if (pressed<0 || e->button()!=Qt::LeftButton) close();
    else highlight(pressed);
}

void QuickWheel::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button()==Qt::LeftButton && pressed==hit(e->position())) choose(pressed);
    pressed=-1;
}

void QuickWheel::keyPressEvent(QKeyEvent *e)
{
    switch (e->key()) {
    case Qt::Key_Escape: close(); break;
    case Qt::Key_Space: case Qt::Key_Menu: choose(hub); break;
    case Qt::Key_Right: case Qt::Key_Down: case Qt::Key_Tab:
        highlight(hover<0 || hover==hub ? 0 : (hover+1)%8); break;
    case Qt::Key_Left: case Qt::Key_Up: case Qt::Key_Backtab:
        highlight(hover<0 || hover==hub ? 7 : (hover+7)%8); break;
    case Qt::Key_Return: case Qt::Key_Enter:
        if (hover<0 && activeAction()) QMenu::keyPressEvent(e);
        else choose(hover<0?hub:hover);
        break;
    default:
        if (e->key()>=Qt::Key_1 && e->key()<=Qt::Key_8) choose(e->key()-Qt::Key_1);
    }
}

bool QuickWheel::event(QEvent *event)
{
    // The viewport keeps the focus behind a popup and has its own 1, 3, 7 and H
    // shortcuts, so an open wheel claims every key first.
    if (event->type()==QEvent::ShortcutOverride) {
        event->accept();
        return true;
    }
    if (event->type()==QEvent::ToolTip) {
        auto help=static_cast<QHelpEvent *>(event);
        const int i=hit(help->pos());
        if (i>=0) QToolTip::showText(help->globalPos(),i==hub?"Full menu (Space)":entries[i].tip(),this);
        return true;
    }
    return QMenu::event(event);
}
