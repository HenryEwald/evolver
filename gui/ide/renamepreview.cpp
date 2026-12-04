// Editor workspace Task 21 (D-238): see renamepreview.h. A row reads
// "line  before → after" with the whole changed line, so a sign kept on a
// renumbered reference shows.
#include "theme.h"
#include "ide/renamepreview.h"

#include <QDialogButtonBox>
#include <QFileInfo>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace Ide {

RenamePreview::RenamePreview(QWidget *parent) : QDialog(parent)
{
    setObjectName("ideRenamePreview");
    setWindowTitle("Rename preview");
    auto l=new QVBoxLayout(this);
    heading=new QLabel; heading->setObjectName("ideRenameHeading"); heading->setTextFormat(Qt::PlainText);
    name=new QLineEdit; name->setObjectName("ideRenameName");
    refusal=new QLabel; refusal->setObjectName("ideRenameRefusal"); refusal->setWordWrap(true);
    refusal->setStyleSheet("QLabel { color: #e06c5a; }");
    view=new QTreeWidget; view->setObjectName("ideRenameList"); view->setColumnCount(2); view->header()->hide();
    view->setUniformRowHeights(true); view->header()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    auto buttons=new QDialogButtonBox;
    apply=buttons->addButton("Apply",QDialogButtonBox::AcceptRole); apply->setObjectName("ideRenameApply");
    auto cancel=buttons->addButton(QDialogButtonBox::Cancel); cancel->setObjectName("ideRenameCancel");
    Theme::styleButtonBox(buttons);
    l->addWidget(heading); l->addWidget(name); l->addWidget(refusal); l->addWidget(view,1); l->addWidget(buttons);
    connect(name,&QLineEdit::textChanged,this,[this] { recompute(); });
    connect(apply,&QPushButton::clicked,this,[this] {
        if(!current.refusal.isEmpty() || current.edits.isEmpty()) return;
        const RenamePlan p=current;
        accept();
        if(applied) applied(p);
    });
    connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
    resize(640,420);
}

void RenamePreview::showPlan(const QString &title,const QString &initial,bool editable)
{
    heading->setText(title);
    name->setVisible(editable);
    { const QSignalBlocker b(name); name->setText(initial); }
    recompute();
    open();
    if(editable) { name->setFocus(); name->selectAll(); }
}

void RenamePreview::recompute()
{
    current=planFor?planFor(name->text()):RenamePlan();
    view->clear();
    refusal->setText(current.refusal);
    refusal->setVisible(!current.refusal.isEmpty());
    apply->setEnabled(current.refusal.isEmpty() && !current.edits.isEmpty());
    // Group by file; each changed line once, before and after.
    QStringList order;
    QHash<QString,QVector<int>> byFile;
    for(int i=0;i<current.edits.size();++i) {
        const QString f=current.files.value(i);
        if(!byFile.contains(f)) order<<f;
        byFile[f].append(i);
    }
    for(const QString &f:order) {
        const QString text=textOf?textOf(f):QString();
        auto file=new QTreeWidgetItem(view,{f.isEmpty()?QStringLiteral("this file"):QFileInfo(f).fileName(),
                                            QString("%1 edits").arg(byFile[f].size())});
        QFont bold=file->font(0); bold.setBold(true); file->setFont(0,bold);
        QVector<TextEdit> edits; for(int i:byFile[f]) edits.append(current.edits[i]);
        std::sort(edits.begin(),edits.end(),[](const TextEdit &a,const TextEdit &b) { return a.begin<b.begin; });
        int e=0;
        while(e<edits.size()) {
            const qsizetype lineStart=edits[e].begin>0?text.lastIndexOf(u'\n',edits[e].begin-1)+1:0;
            qsizetype lineEnd=text.indexOf(u'\n',edits[e].begin); if(lineEnd<0) lineEnd=text.size();
            QVector<TextEdit> onLine;
            while(e<edits.size() && edits[e].begin>=lineStart && edits[e].begin<=lineEnd) {
                onLine.append({edits[e].begin-lineStart,edits[e].end-lineStart,edits[e].replacement}); ++e;
            }
            const QString before=text.mid(lineStart,lineEnd-lineStart);
            const QString after=applyEdits(before,onLine);
            const int line=int(text.left(lineStart).count(u'\n'))+1;
            auto row=new QTreeWidgetItem(file,{QString::number(line),before.trimmed()+QString::fromUtf8("   →   ")+after.trimmed()});
            row->setTextAlignment(0,Qt::AlignRight|Qt::AlignVCenter);
        }
        file->setExpanded(true);
    }
}

}
