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
#include <QTimer>
#include <QVBoxLayout>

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

QRect DesignTree::contentRect(const QModelIndex &index) const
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
    QColor fill = tokens.accent;
    fill.setAlpha(option.state & QStyle::State_MouseOver ? 45 : 0);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(fill);
    const QRect backing = option.rect;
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
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(4);
    header = new QWidget(this);
    auto headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(4);
    auto chip = new QWidget(header);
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
    auto modeChip = new QWidget(header);
    modeChip->setObjectName("designModeChip");
    auto modeLayout = new QVBoxLayout(modeChip);
    modeLayout->setContentsMargins(4, 2, 4, 2);
    modeLayout->setSpacing(2);
    modeLayout->addWidget(new QLabel(QStringLiteral("Design \u00b7 local camera"), modeChip));
    triangleCount = new QLabel("0 display triangles", modeChip);
    triangleCount->setObjectName("designTriangleCount");
    modeLayout->addWidget(triangleCount);
    headerLayout->addWidget(modeChip);
    header->setFixedHeight(header->sizeHint().height());
    layout->addWidget(header);
    items = new DesignTree;
    items->setObjectName("designTree");
    items->setHeaderHidden(true);
    items->setMouseTracking(true);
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
    auto treeChanged = [this] {
        updateMask();
        QTimer::singleShot(0, this, [this] { updateMask(); });
    };
    connect(items, &QTreeWidget::itemExpanded, this, treeChanged);
    connect(items, &QTreeWidget::itemCollapsed, this, treeChanged);
    connect(items->model(), &QAbstractItemModel::modelReset, this, [this] { updateMask(); });
    connect(items->model(), &QAbstractItemModel::rowsInserted, this, [this] { updateMask(); });
    connect(items->model(), &QAbstractItemModel::rowsRemoved, this, [this] { updateMask(); });
    connect(items->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this] { updateMask(); });
    connect(items->model(), &QAbstractItemModel::dataChanged, this, [this] { updateMask(); });
    connect(items->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { updateMask(); });
    viewportCentre->installEventFilter(this);
    items->viewport()->installEventFilter(this);
    setGeometry(8, 8, 260, viewportCentre->height() - 16);
    updateMask();
}

BrowserOverlay::~BrowserOverlay()
{
    // Child model/scrollbar teardown can emit signals after the header is gone.
    updating = true;
    QObject::disconnect(items, nullptr, this, nullptr);
    QObject::disconnect(items->model(), nullptr, this, nullptr);
    QObject::disconnect(items->verticalScrollBar(), nullptr, this, nullptr);
    QObject::disconnect(items->horizontalScrollBar(), nullptr, this, nullptr);
    parentWidget()->removeEventFilter(this);
    items->viewport()->removeEventFilter(this);
}

void BrowserOverlay::setTriangleCount(qsizetype count)
{
    triangleCount->setText(QString("%1 display triangles").arg(count));
    updateMask();
}

void BrowserOverlay::setBottomInset(int pixels)
{
    if (pixels == bottomInset)
        return;
    bottomInset = pixels;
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

QRect BrowserOverlay::panelRect() const
{
    return panel;
}

void BrowserOverlay::updateMask()
{
    if (updating)
        return;
    updating = true;
    const int available = qMax(1, parentWidget()->width() - 16);
    int panelWidth = header->sizeHint().width() + 12;
    for (QTreeWidgetItemIterator it(items); !folded && *it; ++it) {
        const QModelIndex index = items->indexFromItem(*it);
        const QRect cell = items->visualRect(index);
        if (cell.isValid() && cell.intersects(items->viewport()->rect()))
            panelWidth = qMax(panelWidth, items->contentRect(index).width() + 12);
    }
    if (items->verticalScrollBar()->isVisible())
        panelWidth += items->verticalScrollBar()->sizeHint().width();
    setGeometry(8, 8, qMin(available, panelWidth), qMax(header->height() + 12, parentWidget()->height() - 16 - bottomInset));
    layout()->activate();
    int bottom = header->geometry().bottom() + 6;
    for (QTreeWidgetItemIterator it(items); !folded && *it; ++it) {
        const QRect visible = items->visualItemRect(*it).intersected(items->viewport()->rect());
        if (!visible.isValid())
            continue;
        bottom = qMax(bottom, items->viewport()->mapTo(this, visible.bottomRight()).y() + 6);
    }
    panel = QRect(0, 0, width(), qMin(height(), bottom + 1));
    setMask(QRegion(panel));
    update();
    updating = false;
}

void BrowserOverlay::paintEvent(QPaintEvent *)
{
    QColor fill = Theme::tokens(Theme::current()).panel;
    fill.setAlpha(184);
    QPainter painter(this);
    painter.fillRect(panel, fill);
}

bool BrowserOverlay::eventFilter(QObject *object, QEvent *event)
{
    if (object == parentWidget() && event->type() == QEvent::Resize) {
        updateMask();
    }
    if (object == items->viewport() && (event->type() == QEvent::Resize || event->type() == QEvent::Show))
        updateMask();
    return QWidget::eventFilter(object, event);
}
