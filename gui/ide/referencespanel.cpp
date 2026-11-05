// Editor workspace Task 18 (D-238): see referencespanel.h. Rows read
// "line  label  detail" as in card K.
#include "ide/referencespanel.h"

#include <QHeaderView>
#include <QLabel>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace Ide {

ReferencesPanel::ReferencesPanel(QWidget *parent) : QWidget(parent)
{
    setObjectName("ideReferences");
    auto l=new QVBoxLayout(this); l->setContentsMargins(0,0,0,0); l->setSpacing(0);
    heading=new QLabel; heading->setObjectName("ideReferencesHeading"); heading->setTextFormat(Qt::RichText);
    heading->setMargin(4); heading->setIndent(8);
    view=new QTreeWidget; view->setObjectName("ideReferencesTree"); view->setColumnCount(3);
    view->header()->hide(); view->setRootIsDecorated(true); view->setFrameShape(QFrame::NoFrame);
    view->setUniformRowHeights(true);
    view->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    // The line column fits five digits; group titles span all columns.
    view->header()->setSectionResizeMode(0,QHeaderView::Fixed);
    view->header()->resizeSection(0,view->fontMetrics().horizontalAdvance(QStringLiteral("00000"))+view->indentation()+12);
    connect(view,&QTreeWidget::itemActivated,this,[this](QTreeWidgetItem *item,int) {
        if(!item->parent() || !activatedAt) return;
        activatedAt(file,item->data(0,Qt::UserRole).toInt(),item->data(0,Qt::UserRole+1).toInt());
    });
    l->addWidget(heading); l->addWidget(view,1);
    clearResult();
}

void ReferencesPanel::clearResult()
{
    current={}; file.clear(); view->clear();
    heading->setText("Shift+F12 on a symbol or element label lists its references here.");
}

void ReferencesPanel::setResult(const ReferenceResult &r,const QString &path,const std::function<QString(int)> &lineText)
{
    current=r; file=path; view->clear();
    if(!r.valid) { clearResult(); return; }
    int total=0; for(const auto &g:r.groups) total+=int(g.items.size());
    heading->setText(QString("References to <b>%1</b> &middot; line %2 &middot; %3 found")
                         .arg(r.subject.toHtmlEscaped()).arg(r.definitionLine+1).arg(total));
    for(const auto &g:r.groups) {
        auto group=new QTreeWidgetItem(view,{QString("%1   %2").arg(g.title).arg(g.items.size())});
        QFont bold=group->font(0); bold.setBold(true); group->setFont(0,bold);
        for(const auto &i:g.items) {
            const QString detail=i.label.isEmpty()&&lineText?lineText(i.line).trimmed():i.detail;
            auto row=new QTreeWidgetItem(group,{QString::number(i.line+1),i.label,detail});
            row->setData(0,Qt::UserRole,i.line); row->setData(0,Qt::UserRole+1,i.column);
            row->setTextAlignment(0,Qt::AlignRight|Qt::AlignVCenter);
        }
        group->setExpanded(!g.items.isEmpty());
        group->setFirstColumnSpanned(true);      // card K: "as an edge end 3" over the rows
    }
}

}
