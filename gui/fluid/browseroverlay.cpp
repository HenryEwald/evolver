#include "browseroverlay.h"
#include "../theme.h"
#include <QDropEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QScrollBar>
#include <QStyle>
#include <QToolButton>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

namespace {
class BrowserChip : public QWidget {
public:
    explicit BrowserChip(QWidget *parent) : QWidget(parent) {}
protected:
    void paintEvent(QPaintEvent *) override
    {
        QColor fill = Theme::tokens(Theme::current()).panel;
        fill.setAlpha(184);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRoundedRect(rect(), 4, 4);
    }
};
}

void DesignTree::dropEvent(QDropEvent *e)
{
    auto selected=currentItem();
    if(!selected || !selected->parent() || selected->parent()->text(0)!="Features") {
        e->ignore();
        return;
    }
    auto parent=selected->parent();
    auto target=itemAt(e->position().toPoint());
    if(!target || target->parent()!=parent) {
        e->ignore();
        return;
    }
    const int to=parent->indexOfChild(target);
    parent->takeChild(parent->indexOfChild(selected));
    parent->insertChild(to,selected);
    e->accept();
    if(reordered) reordered();
}

QRect DesignTree::backingRect(const QModelIndex &index) const
{
    const QRect cell = visualRect(index);
    const int text = fontMetrics().horizontalAdvance(index.data(Qt::DisplayRole).toString());
    const int iconExtent = iconSize().isValid() ? iconSize().width() : style()->pixelMetric(QStyle::PM_SmallIconSize, nullptr, this);
    const int icon = index.data(Qt::DecorationRole).isNull() ? 0 : iconExtent + 6;
    const int check = index.data(Qt::CheckStateRole).isValid() ? 22 : 0;
    return QRect(0, cell.top() + 1, cell.left() + check + icon + text + 16, cell.height() - 2);
}

void DesignTree::drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const auto tokens = Theme::tokens(Theme::current());
    QColor fill = tokens.panel;
    fill.setAlpha(option.state & QStyle::State_MouseOver ? 210 : 184);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(fill);
    const QRect backing = backingRect(index);
    painter->drawRoundedRect(backing, 4, 4);
    if (selectionModel() && selectionModel()->isSelected(index)) {
        QColor accent = tokens.accent;
        accent.setAlpha(70);
        painter->setBrush(accent);
        painter->drawRoundedRect(backing, 4, 4);
    }
    painter->restore();
    QStyleOptionViewItem plain = option;
    plain.state &= ~(QStyle::State_Selected | QStyle::State_MouseOver);
    QTreeWidget::drawRow(painter, plain, index);
}

BrowserOverlay::BrowserOverlay(QWidget *viewportCentre) : QWidget(viewportCentre)
{
    setAttribute(Qt::WA_NoSystemBackground);
    setAutoFillBackground(false);
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    header = new QWidget(this);
    auto headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(4);
    auto chip = new BrowserChip(header);
    chip->setObjectName("browserHeader");
    auto chipLayout = new QHBoxLayout(chip);
    chipLayout->setContentsMargins(4, 2, 4, 2);
    chipLayout->setSpacing(2);
    chipLayout->addWidget(new QLabel("BROWSER", chip));
    auto collapse = new QToolButton(chip);
    collapse->setObjectName("browserCollapse");
    collapse->setIcon(Theme::icon("ev-collapse"));
    collapse->setAutoRaise(true);
    collapse->setToolTip("Collapse Browser");
    chipLayout->addWidget(collapse);
    headerLayout->addWidget(chip);
    auto modeChip = new BrowserChip(header);
    modeChip->setObjectName("designModeChip");
    auto modeLayout = new QHBoxLayout(modeChip);
    modeLayout->setContentsMargins(4, 2, 4, 2);
    modeLayout->addWidget(new QLabel(QStringLiteral("Design \u00b7 local camera"), modeChip));
    headerLayout->addWidget(modeChip);
    header->setFixedHeight(header->sizeHint().height());
    layout->addWidget(header);
    items = new DesignTree;
    items->setObjectName("designTree");
    items->setHeaderHidden(true);
    items->setDragDropMode(QAbstractItemView::InternalMove);
    items->setContextMenuPolicy(Qt::CustomContextMenu);
    items->setFrameShape(QFrame::NoFrame);
    items->setAutoFillBackground(false);
    items->viewport()->setAutoFillBackground(false);
    items->viewport()->setAttribute(Qt::WA_TranslucentBackground);
    items->setStyleSheet("QTreeWidget { background: transparent; } QTreeWidget::item:selected, QTreeWidget::item:hover { background: transparent; }");
    layout->addWidget(items, 1);
    layout->addStretch();
    connect(collapse, &QToolButton::clicked, this, [this, collapse] {
        setCollapsed(!folded);
        collapse->setToolTip(folded ? "Expand Browser" : "Collapse Browser");
    });
    connect(items, &QTreeWidget::itemExpanded, this, [this] { updateMask(); });
    connect(items, &QTreeWidget::itemCollapsed, this, [this] { updateMask(); });
    connect(items->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { updateMask(); });
    viewportCentre->installEventFilter(this);
    items->viewport()->installEventFilter(this);
    setGeometry(8, 8, 260, viewportCentre->height() - 16);
    updateMask();
}

void BrowserOverlay::setCollapsed(bool on)
{
    folded = on;
    items->setVisible(!folded);
    updateMask();
}

QRect BrowserOverlay::headerRect() const
{
    return header->geometry();
}

QRegion BrowserOverlay::rowRegion() const
{
    QRegion region;
    if (folded)
        return region;
    for (QTreeWidgetItemIterator it(items); *it; ++it) {
        const QModelIndex index = items->indexFromItem(*it);
        const QRect cell = items->visualRect(index);
        if (!cell.isValid() || !items->viewport()->rect().intersects(cell))
            continue;
        const QRect backing = items->backingRect(index);
        region += QRect(items->viewport()->mapTo(this, backing.topLeft()), backing.size());
    }
    return region;
}

void BrowserOverlay::updateMask()
{
    layout()->activate();
    setMask(rowRegion() + QRegion(headerRect()));
}

bool BrowserOverlay::eventFilter(QObject *object, QEvent *event)
{
    if (object == parentWidget() && event->type() == QEvent::Resize) {
        setGeometry(8, 8, 260, parentWidget()->height() - 16);
        updateMask();
    }
    if (object == items->viewport() && (event->type() == QEvent::Resize || event->type() == QEvent::Show))
        updateMask();
    return QWidget::eventFilter(object, event);
}
