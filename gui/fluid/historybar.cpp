#include "historybar.h"
#include "../shell.h"
#include "../theme.h"
#include "../motion.h"
#include <QPointer>
#include <QSet>
#include <QContextMenuEvent>
#include <QEvent>
#include <QFontMetrics>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

namespace {
constexpr int kIcon = 16;
constexpr int kPad = 10;
constexpr int kGap = 6;
constexpr int kDragStart = 6;
}

HistoryBar::HistoryBar(QWidget *viewportCentre, Shell *owner)
    : QWidget(viewportCentre), shell(owner)
{
    setObjectName("designHistory");
    setFixedHeight(36);
    setMouseTracking(true);
    setProperty("historyHover",-1);
    installEventFilter(this);
    viewportCentre->installEventFilter(this);
    setGeometry(Margin, viewportCentre->height() - height() - Margin, qMax(1, viewportCentre->width() - 2 * Margin), height());
    hide();
}

HistoryBar::~HistoryBar()
{
    if (parentWidget())
        parentWidget()->removeEventFilter(this);
}

// Bottom of viewportCentre, full width: the Browser, the section panel, the HUD and the sketch hints sit above it.
bool HistoryBar::eventFilter(QObject *object, QEvent *event)
{
    if(object==this&&event->type()==QEvent::Leave) {
        setProperty("historyHover",-1);
        update();
    }
    if (object == parentWidget() && event->type() == QEvent::Resize) {
        setGeometry(Margin, parentWidget()->height() - height() - Margin, qMax(1, parentWidget()->width() - 2 * Margin), height());
        clampScroll();
    }
    return QWidget::eventFilter(object, event);
}

void HistoryBar::refresh()
{
    const bool wasEmpty=items.isEmpty();
    const bool hasContent=shell->designFacts().hasContent;
    const bool contentChanged=property("startHasContent").toBool()!=hasContent;
    setProperty("startHasContent",hasContent);
    QSet<QString> before, failedBefore;
    for (const auto &item : items) { before.insert(item.id); if (item.error) failedBefore.insert(item.id); }
    items = Fluid::historyItems(shell->design);
    // D-252 S10: a tile that was not there enters with the 8 px slide and a
    // fade (Emphasis, out); a tile that just failed pulses its dot once.
    if (!wasEmpty || !before.isEmpty()) {
        QPointer<HistoryBar> self(this);
        for (const auto &item : items) {
            if (!before.contains(item.id)) {
                const QString id = item.id;
                const QByteArray channel = "enter:" + id.toUtf8();
                const int ms = Motion::duration(Motion::Emphasis);
                if (ms > 0) ++entries;
                Motion::animate(this, channel.constData(), 0.0, 1.0, ms, Motion::out(),
                    [self, id](const QVariant &v) { if (self) { self->entering[id] = v.toDouble(); self->update(); } },
                    [self, id] { if (self) { self->entering.remove(id); self->update(); } });
            }
            if (item.error && !failedBefore.contains(item.id) && Motion::loops()) {
                const QString id = item.id;
                const QByteArray channel = "pulse:" + id.toUtf8();
                ++pulses;
                Motion::animate(this, channel.constData(), 0.0, 1.0, int(Motion::duration(Motion::Emphasis) * 1.6), Motion::out(),
                    [self, id](const QVariant &v) { if (self) { self->pulsing[id] = v.toDouble(); self->update(); } },
                    [self, id] { if (self) { self->pulsing.remove(id); self->update(); } });
            }
        }
    }
    setFixedHeight(items.isEmpty()?36:StripHeight);
    setGeometry(Margin,parentWidget()->height()-height()-Margin,qMax(1,parentWidget()->width()-2*Margin),height());
    const QFontMetrics metrics(font());
    widths.clear();
    for (const auto &item : items)
        widths.append(kPad + (item.error?8:0) + kIcon + kGap + metrics.horizontalAdvance(item.name + (item.suppressed ? " (suppressed)" : "")) + kPad);
    clampScroll();
    update();
    if(wasEmpty!=items.isEmpty()||contentChanged)shell->layoutDesignOverlays();
}

int HistoryBar::contentWidth() const
{
    int total = 0;
    for (int w : widths)
        total += w + kGap;
    return total;
}

void HistoryBar::clampScroll()
{
    scroll = qBound(0, scroll, qMax(0, contentWidth() - width()));
}

QString HistoryBar::idAt(int index) const
{
    return index >= 0 && index < items.size() ? items[index].id : QString();
}

QRect HistoryBar::itemRect(int index) const
{
    if (index < 0 || index >= widths.size())
        return {};
    int x = kGap - scroll;
    for (int i = 0; i < index; ++i)
        x += widths[i] + kGap;
    return QRect(x, 4, widths[index], height() - 8);
}

int HistoryBar::indexAt(const QPoint &point) const
{
    for (int i = 0; i < items.size(); ++i) {
        if (itemRect(i).contains(point))
            return i;
    }
    return -1;
}

void HistoryBar::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto tokens = Theme::tokens(Theme::current());
    auto background = tokens.raised;
    background.setAlphaF(.92);
    painter.setPen(Qt::NoPen);
    painter.setBrush(background);
    painter.drawRoundedRect(rect(), 8, 8);
    painter.setClipRect(rect().adjusted(2, 0, -2, 0));
    if(items.isEmpty()) {
        painter.setPen(tokens.mutedText);
        painter.drawText(rect(),Qt::AlignCenter,"Features you add appear here, in build order.");
    }
    for (int i = 0; i < items.size(); ++i) {
        const auto &item = items[i];
        const double entry = entering.value(item.id, 1.0);
        const QRect cell = itemRect(i).translated(int(Motion::slide() * (1 - entry)), 0);
        if (!cell.intersects(rect()))
            continue;
        painter.setOpacity(entry);
        const bool selected = item.id == shell->designSelection;
        const auto fill=selected?Theme::selectedFill(Theme::current()):property("historyHover").toInt()==i?tokens.raised:tokens.panel;
        const auto textColour=selected?Theme::readableOn(fill):item.error?tokens.error:tokens.text;
        painter.setPen(item.error ? QPen(tokens.error, 1.5) : selected ? QPen(tokens.accent, 2) : QPen(tokens.border, 1));
        painter.setBrush(fill);
        painter.drawRoundedRect(cell, 6, 6);
        if(selected)painter.fillRect(QRect(cell.left()+6,cell.bottom()-3,cell.width()-12,3),tokens.accent);
        painter.setOpacity((item.suppressed ? .5 : 1.0) * entry);
        if (item.error && pulsing.contains(item.id)) {
            const double t = pulsing.value(item.id);
            QColor ring = tokens.error;
            ring.setAlphaF(1 - t);
            painter.setPen(QPen(ring, 1.2));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(QPointF(cell.left() + kPad + 3, cell.center().y()), 3 + 7 * t, 3 + 7 * t);
        }
        const int iconLeft=cell.left()+kPad+(item.error?8:0);
        if(selected&&item.error) {
            painter.setPen(Qt::NoPen);painter.setBrush(tokens.error);
            painter.drawEllipse(QRect(cell.left()+kPad,cell.center().y()-3,6,6));
        }
        Theme::icon(item.icon,textColour).paint(&painter, QRect(iconLeft, cell.center().y() - kIcon / 2, kIcon, kIcon));
        QFont f = painter.font();
        f.setStrikeOut(item.suppressed);
        painter.setFont(f);
        painter.setPen(textColour);
        const QString label = item.name + (item.suppressed ? " (suppressed)" : "");
        painter.drawText(QRect(iconLeft + kIcon + kGap, cell.top(), cell.right() - iconLeft - kIcon - kGap, cell.height()),
                         Qt::AlignVCenter | Qt::AlignLeft, label);
        painter.setOpacity(1.0);
    }
    if (dragging && dropTarget >= 0) {
        const QRect cell = itemRect(dropTarget);
        painter.setPen(QPen(tokens.accent, 3));
        const int x = dropTarget > pressed ? cell.right() + kGap / 2 : cell.left() - kGap / 2;
        painter.drawLine(x, cell.top(), x, cell.bottom());
    }
}

void HistoryBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    pressed = indexAt(event->pos());
    pressPoint = event->pos();
    dragging = false;
    dropTarget = -1;
}

void HistoryBar::mouseMoveEvent(QMouseEvent *event)
{
    const int hovered=indexAt(event->pos());
    if(property("historyHover").toInt()!=hovered){setProperty("historyHover",hovered);update();}
    if (pressed < 0 || !(event->buttons() & Qt::LeftButton))
        return;
    if (!dragging && (event->pos() - pressPoint).manhattanLength() < kDragStart)
        return;
    if (items[pressed].isSketch)
        return;
    dragging = true;
    dragPoint = event->pos();
    const int over = indexAt(event->pos());
    dropTarget = over >= 0 && !items[over].isSketch && over != pressed ? over : -1;
    setCursor(dropTarget >= 0 ? Qt::DragMoveCursor : Qt::ForbiddenCursor);
    update();
}

void HistoryBar::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || pressed < 0) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    const int from = pressed;
    const int to = dropTarget;
    const bool wasDragging = dragging;
    pressed = -1;
    dragging = false;
    dropTarget = -1;
    unsetCursor();
    update();
    if (wasDragging) {
        dropOn(from, to);
        return;
    }
    if (indexAt(event->pos()) == from)
        activate(from);
}

void HistoryBar::wheelEvent(QWheelEvent *event)
{
    const int delta = event->angleDelta().y() != 0 ? event->angleDelta().y() : event->angleDelta().x();
    scroll -= delta / 2;
    clampScroll();
    update();
}

void HistoryBar::contextMenuEvent(QContextMenuEvent *event)
{
    showMenu(indexAt(event->pos()), event->globalPos());
}

// A feature opens in its command dialog; a sketch becomes the selection.
void HistoryBar::activate(int index)
{
    if (index < 0 || index >= items.size())
        return;
    const auto item = items[index];
    if (item.isSketch) {
        shell->designSelection = item.id;
        shell->renderDesign();
        return;
    }
    shell->openCommandEdit(item.id);
}

// `from` and `to` are history indices; only features move, and only among features.
void HistoryBar::dropOn(int from, int to)
{
    if (from < 0 || to < 0 || from >= items.size() || to >= items.size())
        return;
    if (items[from].isSketch || items[to].isSketch)
        return;
    const auto after = Fluid::moveFeature(shell->design, items[from].featureIndex, items[to].featureIndex);
    shell->applyDesignEdit(after, "Reorder features");
}

void HistoryBar::showMenu(int index, const QPoint &global)
{
    if (index < 0 || index >= items.size())
        return;
    const auto item = items[index];
    QMenu menu;
    menu.setObjectName("designHistoryMenu");
    auto edit = menu.addAction("Edit");
    QAction *suppress = nullptr;
    QAction *remove = nullptr;
    if (!item.isSketch) {
        suppress = menu.addAction(item.suppressed ? "Unsuppress" : "Suppress");
        remove = menu.addAction("Delete");
    }
    const auto *chosen = menu.exec(global);
    if (!chosen)
        return;
    if (chosen == edit) {
        if (item.isSketch)
            shell->editSketch(item.id);
        else
            shell->openCommandEdit(item.id);
    } else if (chosen == suppress) {
        shell->applyDesignEdit(Fluid::toggleSuppressed(shell->design, item.id), "Suppress feature");
    } else if (chosen == remove) {
        if (shell->designSelection == item.id)
            shell->designSelection.clear();
        shell->applyDesignEdit(Fluid::deleteFeature(shell->design, item.id), "Delete feature");
    }
}

int Shell::historyReserve() const
{
    return historyBar && historyBar->isVisible() ? historyBar->height()+2*HistoryBar::Margin : 0;
}
