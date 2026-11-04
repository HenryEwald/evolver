// Editor workspace (D-238): see completionpopup.h. Colours follow the
// mockup's .pop, .tag and .tg-* classes.
#include "ide/completionpopup.h"

#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

namespace Ide {
namespace {
constexpr int TagRole=Qt::UserRole+1, DetailRole=Qt::UserRole+2, TagColourRole=Qt::UserRole+3;

struct TagColours { QColor back, text; };
TagColours tagColours(const QString &tag,const QString &element,const QString &detail,bool dark)
{
    QString family=element;
    if(tag==u"method") family=detail.section(u' ',0,0).toLower();
    if(tag==u"element") family=element;
    auto pick=[&](const char *db,const char *dt,const char *lb,const char *lt) {
        return dark?TagColours{QColor(db),QColor(dt)}:TagColours{QColor(lb),QColor(lt)}; };
    if(tag==u"attr" || tag==u"method" || tag==u"element") {
        if(family==u"edge") return pick("#24435a","#9cdcfe","#dbeefc","#0b5a8a");
        if(family==u"face" || family==u"facet") return pick("#4a3524","#f2a66b","#fbe6d6","#8a4a12");
        if(family==u"vertex") return pick("#2f4523","#9fd36b","#e2f2d6","#3c6a14");
        if(family==u"body") return pick("#42284a","#d98ee6","#f3e0f6","#7a2e8a");
    }
    return pick("#333344","#cfd6e0","#e6e8ee","#3a3f45");
}

class ItemDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p,const QStyleOptionViewItem &option,const QModelIndex &index) const override
    {
        p->save();
        const bool selected=option.state & QStyle::State_Selected;
        const QPalette &pal=option.palette;
        if(selected) p->fillRect(option.rect,pal.color(QPalette::Highlight));
        QRect r=option.rect.adjusted(8,0,-8,0);
        QFont tagFont=option.font; tagFont.setPixelSize(10); tagFont.setBold(true);
        const QString tag=index.data(TagRole).toString();
        const auto colours=index.data(TagColourRole).value<QPair<QColor,QColor>>();
        const QFontMetrics tm(tagFont);
        const QRect chip(r.left(),r.center().y()-7,tm.horizontalAdvance(tag)+8,15);
        QPainterPath path; path.addRoundedRect(chip,3,3);
        p->fillPath(path,colours.first);
        p->setFont(tagFont); p->setPen(colours.second); p->drawText(chip,Qt::AlignCenter,tag);
        p->setFont(option.font);
        p->setPen(selected?pal.color(QPalette::HighlightedText):pal.color(QPalette::Text));
        const QRect text(qMax(chip.right()+8,r.left()+58),r.top(),r.width(),r.height());
        const QString label=index.data(Qt::DisplayRole).toString();
        p->drawText(text,Qt::AlignLeft|Qt::AlignVCenter,label);
        QFont small=option.font; small.setPointSizeF(qMax(7.0,small.pointSizeF()-1)); p->setFont(small);
        p->setPen(pal.color(QPalette::Disabled,QPalette::Text));
        const int used=QFontMetrics(option.font).horizontalAdvance(label)+16;
        const QRect detail(text.left()+used,r.top(),r.right()-text.left()-used,r.height());
        p->drawText(detail,Qt::AlignRight|Qt::AlignVCenter,
                    QFontMetrics(small).elidedText(index.data(DetailRole).toString(),Qt::ElideRight,detail.width()));
        p->restore();
    }
    QSize sizeHint(const QStyleOptionViewItem &option,const QModelIndex &) const override
    {
        return QSize(300,QFontMetrics(option.font).height()+6);
    }
};
}

CompletionPopup::CompletionPopup(QWidget *viewport) : QFrame(viewport)
{
    setObjectName("ideCompletion");
    setFrameShape(QFrame::StyledPanel);
    setFocusPolicy(Qt::NoFocus);
    auto l=new QVBoxLayout(this); l->setContentsMargins(1,1,1,1); l->setSpacing(0);
    list=new QListWidget; list->setObjectName("ideCompletionList");
    list->setFocusPolicy(Qt::NoFocus); list->setFrameShape(QFrame::NoFrame);
    list->setItemDelegate(new ItemDelegate(list)); list->setUniformItemSizes(true);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    l->addWidget(list);
    doc=new QLabel; doc->setObjectName("ideCompletionDoc"); doc->setWordWrap(true);
    doc->setTextFormat(Qt::RichText); doc->setMargin(7); doc->setFocusPolicy(Qt::NoFocus);
    l->addWidget(doc);
    connect(list,&QListWidget::currentRowChanged,this,[this](int) { refreshDoc(); });
    connect(list,&QListWidget::itemClicked,this,[this](QListWidgetItem *) {
        const int row=list->currentRow(); if(row>=0 && row<shown.size() && accepted) accepted(shown[row]); });
    hide();
}

void CompletionPopup::showItems(const QVector<CompletionItem> &items,const QString &element,QPoint topLeft,bool dark)
{
    shown=items;
    list->clear();
    for(const auto &i:items) {
        auto *it=new QListWidgetItem(i.label);
        it->setData(TagRole,i.snippet?QStringLiteral("snip"):i.kindTag);
        it->setData(DetailRole,i.detail);
        const auto c=tagColours(i.kindTag,element,i.detail,dark);
        it->setData(TagColourRole,QVariant::fromValue(QPair<QColor,QColor>(c.back,c.text)));
        list->addItem(it);
    }
    if(items.isEmpty()) { hide(); return; }
    setStyleSheet(dark?"#ideCompletion { background: #252b33; border: 1px solid #46505d; border-radius: 5px; }"
                       "#ideCompletionDoc { border-top: 1px solid #39414c; color: #b9c1cb; }"
                      :"#ideCompletion { background: #ffffff; border: 1px solid #b8c0cc; border-radius: 5px; }"
                       "#ideCompletionDoc { border-top: 1px solid #d8dde4; color: #3a3f45; }");
    list->setCurrentRow(0);
    const int rows=qMin(8,int(items.size()));
    list->setFixedHeight(rows*(QFontMetrics(list->font()).height()+6)+4);
    setFixedWidth(360);
    refreshDoc();
    adjustSize();
    // Keep it inside the viewport: above the line when there is no room below.
    QPoint at=topLeft;
    const QWidget *vp=parentWidget();
    if(at.y()+height()>vp->height()) at.setY(qMax(0,topLeft.y()-height()-QFontMetrics(font()).height()-4));
    if(at.x()+width()>vp->width()) at.setX(qMax(0,vp->width()-width()));
    move(at);
    show(); raise();
}

int CompletionPopup::currentRow() const { return list->currentRow(); }

void CompletionPopup::refreshDoc()
{
    const int row=list->currentRow();
    const QString text=row>=0 && row<shown.size() && documentation?documentation(shown[row]):QString();
    doc->setText(text); doc->setVisible(!text.isEmpty());
    adjustSize();
}

bool CompletionPopup::handleKey(QKeyEvent *e)
{
    if(!isVisible()) return false;
    const int n=list->count(), row=list->currentRow(), page=8;
    switch(e->key()) {
    case Qt::Key_Up: list->setCurrentRow(row<=0?n-1:row-1); return true;
    case Qt::Key_Down: list->setCurrentRow(row+1>=n?0:row+1); return true;
    case Qt::Key_PageUp: list->setCurrentRow(qMax(0,row-page)); return true;
    case Qt::Key_PageDown: list->setCurrentRow(qMin(n-1,row+page)); return true;
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Tab:
        if(e->modifiers() & ~(Qt::KeypadModifier)) return false;
        if(row>=0 && row<shown.size() && accepted) { const auto item=shown[row]; hide(); accepted(item); }
        return true;
    case Qt::Key_Escape: hide(); return true;
    default: return false;
    }
}

}
