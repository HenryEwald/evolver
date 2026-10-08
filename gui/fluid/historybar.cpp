#include "historybar.h"
#include "../shell.h"
#include "../theme.h"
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
    setFixedHeight(StripHeight);
    setMouseTracking(false);
    viewportCentre->installEventFilter(this);
    setGeometry(Margin, viewportCentre->height() - StripHeight - Margin, qMax(1, viewportCentre->width() - 2 * Margin), StripHeight);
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
    if (object == parentWidget() && event->type() == QEvent::Resize) {
        setGeometry(Margin, parentWidget()->height() - StripHeight - Margin, qMax(1, parentWidget()->width() - 2 * Margin), StripHeight);
        clampScroll();
    }
    return QWidget::eventFilter(object, event);
}

void HistoryBar::refresh()
{
    items = Fluid::historyItems(shell->design);
    const QFontMetrics metrics(font());
    widths.clear();
    for (const auto &item : items)
        widths.append(kPad + kIcon + kGap + metrics.horizontalAdvance(item.name + (item.suppressed ? " (suppressed)" : "")) + kPad);
    clampScroll();
    update();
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
    for (int i = 0; i < items.size(); ++i) {
        const auto &item = items[i];
        const QRect cell = itemRect(i);
        if (!cell.intersects(rect()))
            continue;
        const bool selected = item.id == shell->designSelection;
        painter.setPen(item.error ? QPen(tokens.error, 1.5) : selected ? QPen(tokens.accent, 1.5) : QPen(tokens.border, 1));
        painter.setBrush(selected ? tokens.selection : Qt::NoBrush);
        painter.drawRoundedRect(cell, 6, 6);
        painter.setOpacity(item.suppressed ? .5 : 1.0);
        Theme::icon(item.icon).paint(&painter, QRect(cell.left() + kPad, cell.center().y() - kIcon / 2, kIcon, kIcon));
        QFont f = painter.font();
        f.setStrikeOut(item.suppressed);
        painter.setFont(f);
        painter.setPen(item.error ? tokens.error : tokens.text);
        const QString label = item.name + (item.suppressed ? " (suppressed)" : "");
        painter.drawText(QRect(cell.left() + kPad + kIcon + kGap, cell.top(), cell.width() - kPad - kIcon - kGap, cell.height()),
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
    return historyBar && historyBar->isVisible() ? HistoryBar::Reserve : 0;
}
