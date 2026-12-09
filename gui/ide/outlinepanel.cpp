// Editor workspace (D-238): see outlinepanel.h. Icon letters and colours
// follow the mockup's .ic classes, taken from the syntax palette so both
// themes keep their contrast.
#include "ide/outlinepanel.h"
#include "ide/festylerpalette.h"

#include <QHeaderView>
#include <QPainter>
#include <QScrollBar>
#include <QStandardItemModel>

namespace Ide {
namespace {
constexpr int LineRole=Qt::UserRole+1, ColumnRole=Qt::UserRole+2, KeyRole=Qt::UserRole+3;

QColor iconColour(const QString &icon,Theme::Scheme scheme)
{
    const auto &p=syntaxPalette(scheme);
    auto style=[&](Style s) { return p.style[int(s)]; };
    if(icon==u"P" || icon==QString(QChar(0x2699))) return style(Style::Parameter);
    if(icon==u"#") return style(Style::Macro);
    if(icon==u"C" || icon==QString(QChar(0x2202))) return style(Style::Keyword);
    if(icon==u"V") return style(Style::Number);
    if(icon==u"E") return style(Style::Reference);
    if(icon==u"F") return style(Style::NegativeReference);
    if(icon==u"B") return style(Style::SectionWord);
    if(icon==u"R" || icon==QString(QChar(0x0192)) || icon==u"x") return style(Style::Command);
    return style(Style::Attribute);
}

QIcon letterIcon(const QString &icon,Theme::Scheme scheme,qreal dpr)
{
    if(icon.isEmpty()) return {};
    QPixmap pm(QSize(16,16)*dpr); pm.setDevicePixelRatio(dpr); pm.fill(Qt::transparent);
    QPainter painter(&pm); painter.setRenderHint(QPainter::TextAntialiasing);
    QFont f=painter.font(); f.setPixelSize(11); f.setBold(true); painter.setFont(f);
    painter.setPen(iconColour(icon,scheme));
    painter.drawText(QRect(0,0,16,16),Qt::AlignCenter,icon);
    return QIcon(pm);
}
}

OutlinePanel::OutlinePanel(QWidget *parent) : QTreeView(parent)
{
    setObjectName("ideOutline");
    model=new QStandardItemModel(this); model->setColumnCount(2);
    setModel(model);
    setHeaderHidden(true); setFrameShape(QFrame::NoFrame); setUniformRowHeights(true);
    setEditTriggers(NoEditTriggers); setSelectionMode(SingleSelection); setIndentation(14);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    header()->setStretchLastSection(false);
    header()->setSectionResizeMode(0,QHeaderView::Stretch);
    header()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
    connect(this,&QTreeView::clicked,this,[this](const QModelIndex &index) {
        const QModelIndex first=index.siblingAtColumn(0);
        const QVariant line=first.data(LineRole);
        if(line.isValid() && line.toInt()>=0 && activatedAt) activatedAt(line.toInt(),first.data(ColumnRole).toInt());
    });
    connect(this,&QTreeView::expanded,this,[this](const QModelIndex &i) {
        if(rebuilding) return; const auto k=i.data(KeyRole).toString(); expandedKeys.insert(k); collapsedKeys.remove(k); });
    connect(this,&QTreeView::collapsed,this,[this](const QModelIndex &i) {
        if(rebuilding) return; const auto k=i.data(KeyRole).toString(); collapsedKeys.insert(k); expandedKeys.remove(k); });
}

void OutlinePanel::addNode(QStandardItem *parent,const OutlineNode &n,const QString &key,Theme::Scheme scheme,int depth)
{
    auto name=new QStandardItem(letterIcon(n.icon,scheme,devicePixelRatioF()),n.name);
    name->setData(n.line,LineRole); name->setData(n.column,ColumnRole); name->setData(key,KeyRole);
    if(depth==0 && !n.children.isEmpty()) name->setForeground(palette().color(QPalette::Disabled,QPalette::Text).lighter(130));
    // Long comments are cut so the name column keeps its room (mockup .c).
    QString shortDetail=n.detail.size()>22?n.detail.left(21)+QChar(0x2026):n.detail;
    auto detail=new QStandardItem(shortDetail);
    detail->setToolTip(n.detail);
    detail->setTextAlignment(Qt::AlignRight|Qt::AlignVCenter);
    QFont small=font(); small.setPointSizeF(qMax(7.0,small.pointSizeF()-1)); detail->setFont(small);
    detail->setForeground(n.errors?syntaxPalette(scheme).style[int(Style::Invalid)]:
                                   palette().color(QPalette::Disabled,QPalette::Text));
    parent->appendRow({name,detail});
    for(const auto &c:n.children) addNode(name,c,key+u'/'+c.name,scheme,depth+1);
}

void OutlinePanel::setOutline(const QVector<OutlineNode> &tree,Theme::Scheme scheme)
{
    // D-261: the same tree in the same scheme keeps its rows, selection and scroll.
    if(shownScheme==scheme && tree==nodes) return;
    shownScheme=scheme;
    rebuilding=true;
    const int scroll=verticalScrollBar()->value();
    nodes=tree;
    model->removeRows(0,model->rowCount());
    for(const auto &n:tree) addNode(model->invisibleRootItem(),n,n.name,scheme,0);
    // Declarations and read start open, element sections closed (mockup).
    for(int i=0;i<model->rowCount();++i) {
        const auto index=model->index(i,0);
        const QString key=index.data(KeyRole).toString();
        const bool open=expandedKeys.contains(key) ||
                        (!collapsedKeys.contains(key) && (key==u"Declarations" || key==u"read"));
        setExpanded(index,open);
    }
    verticalScrollBar()->setValue(scroll);
    rebuilding=false;
}

void OutlinePanel::clearOutline()
{
    nodes.clear(); shownScheme.reset(); model->removeRows(0,model->rowCount());
}

void OutlinePanel::selectLine(int line)
{
    const auto path=outlinePath(nodes,line);
    if(path.isEmpty()) { clearSelection(); return; }
    QModelIndex index;
    for(int i:path) index=model->index(i,0,index);
    rebuilding=true;
    for(QModelIndex p=index.parent();p.isValid();p=p.parent()) setExpanded(p,true);
    rebuilding=false;
    setCurrentIndex(index);
    selectionModel()->select(index,QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);
    scrollTo(index);
}

}
