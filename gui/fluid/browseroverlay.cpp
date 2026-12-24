#include "browseroverlay.h"
#include "../theme.h"
#include <algorithm>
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
    const bool selected=selectionModel()&&selectionModel()->isSelected(index);
    QColor fill = tokens.accent;
    fill.setAlpha(option.state & QStyle::State_MouseOver ? 45 : 0);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(fill);
    const QRect backing = option.rect;
    painter->drawRoundedRect(backing, 4, 4);
    if (selected) {
        painter->setBrush(Theme::selectedFill(Theme::current()));
        painter->drawRoundedRect(backing, 4, 4);
    }
    painter->restore();
    QStyleOptionViewItem plain = option;
    plain.state &= ~QStyle::State_MouseOver;
    // FIX-182: the tree's transparent background is also its Base colour, and
    // Fusion fills a check box with Base without its alpha, which is black.
    plain.palette.setColor(QPalette::Base, tokens.panel);
    // Fusion draws the frame of the box in a darker shade of Window, transparent here too.
    plain.palette.setColor(QPalette::Window, tokens.mutedText);
    if(selected) {
        const auto selectedFill=Theme::selectedFill(Theme::current());
        plain.state|=QStyle::State_Selected;
        plain.palette.setColor(QPalette::Highlight,selectedFill);
        plain.palette.setColor(QPalette::HighlightedText,Theme::readableOn(selectedFill));
        plain.palette.setColor(QPalette::Text,Theme::readableOn(selectedFill));
    } else plain.state&=~QStyle::State_Selected;
    QTreeWidget::drawRow(painter, plain, index);
}

BrowserOverlay::BrowserOverlay(QWidget *viewportCentre) : QWidget(viewportCentre)
{
    setAttribute(Qt::WA_NoSystemBackground);
    setAutoFillBackground(false);
    auto layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetNoConstraint);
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
    Theme::themed(collapse,"ev-collapse");
    collapse->setAutoRaise(true);
    collapse->setToolTip("Collapse Browser");
    collapse->setAccessibleName("Collapse Browser");   // D-244 stage 6: icon-only
    chipLayout->addWidget(collapse);
    headerLayout->addWidget(chip);
    auto modeChip = new QWidget(header);
    modeChip->setObjectName("designModeChip");
    auto modeLayout = new QVBoxLayout(modeChip);
    modeLayout->setContentsMargins(4, 2, 4, 2);
    modeLayout->setSpacing(2);
    // Critique F3: plain words; the Design camera is its own, as before.
    auto modeTitle = new QLabel(QStringLiteral("Design view"), modeChip);
    modeTitle->setObjectName("designModeTitle");
    modeTitle->setToolTip(QStringLiteral("Design keeps its own camera; Evolve's view is unchanged"));
    modeLayout->addWidget(modeTitle);
    triangleCount = new QLabel(triangleText, modeChip);
    triangleCount->setObjectName("designTriangleCount");
    triangleCount->setMinimumWidth(0);
    triangleCount->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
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
    connect(collapse, &QToolButton::clicked, this, [this] {
        // FIX-150: record the choice first. setCollapsed lays the overlays out
        // at once, and the height rule must already see the user's choice.
        const bool fold=!folded;
        if(collapseChosen)collapseChosen();
        setCollapsed(fold);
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
    QString grouped=QString::number(count);
    for(int at=grouped.size()-3;at>0;at-=3)grouped.insert(at,QChar(0x2009));
    triangleText=grouped+" triangles";
    triangleCount->setToolTip(QString("%1 display triangles").arg(count));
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
    if(auto collapse=findChild<QToolButton *>("browserCollapse")) {
        Theme::themed(collapse,folded?"chevron-right":"ev-collapse");
        collapse->setToolTip(folded?"Expand Browser":"Collapse Browser");
        collapse->setAccessibleName(collapse->toolTip());
    }
    updateMask();
}

int BrowserOverlay::foldedHeight() const
{
    return header->height()+12;
}

int BrowserOverlay::expandedMinimumHeight() const
{
    const int row=items->topLevelItemCount()>0?items->sizeHintForRow(0):0;
    return foldedHeight()+4+std::max({row,items->fontMetrics().height()+4,items->minimumSizeHint().height()});
}

QRect BrowserOverlay::headerRect() const
{
    return header->geometry();
}

QRect BrowserOverlay::panelRect() const
{
    return panel;
}

QSize BrowserOverlay::sizeHint() const
{
    if(!header||!items)return QWidget::sizeHint();
    int preferredWidth=header->sizeHint().width()+12;
    if(auto mode=header->findChild<QWidget *>("designModeChip"))
        preferredWidth=qMax(preferredWidth,header->sizeHint().width()-mode->sizeHint().width()+
            qMax(mode->sizeHint().width(),triangleCount->fontMetrics().horizontalAdvance(triangleText)+8)+12);
    int preferredHeight=header->height()+12;
    if(!folded) {
        preferredHeight+=4;
        for(QTreeWidgetItemIterator it(items);*it;++it) {
            bool visible=!(*it)->isHidden();
            for(auto ancestor=(*it)->parent();visible&&ancestor;ancestor=ancestor->parent())
                visible=ancestor->isExpanded()&&!ancestor->isHidden();
            if(!visible)continue;
            const auto index=items->indexFromItem(*it);
            preferredWidth=qMax(preferredWidth,items->contentRect(index).width()+12+
                items->verticalScrollBar()->sizeHint().width());
            preferredHeight+=qMax(1,items->sizeHintForIndex(index).height());
        }
    }
    return QSize(preferredWidth,preferredHeight);
}

void BrowserOverlay::updateMask()
{
    if(updating)return;
    updating=true;
    layout()->activate();
    const auto text=triangleCount->fontMetrics().elidedText(triangleText,Qt::ElideRight,
        qMax(0,triangleCount->contentsRect().width()));
    if(triangleCount->text()!=text)triangleCount->setText(text);
    if(panel!=rect()) {panel=rect();setMask(QRegion(panel));update();}
    updating=false;
    if(layoutRequested)layoutRequested();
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
