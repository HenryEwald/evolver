// Editor workspace Task 20 (D-238): see searchpanel.h. A result row reads
// "line  text" with the match marked, and "old → new" while a replacement is
// typed (card G).
#include "ide/searchpanel.h"

#include <QCheckBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace Ide {
namespace {
QToolButton *toggle(const QString &text,const QString &tip,const QString &name)
{
    auto b=new QToolButton; b->setText(text); b->setToolTip(tip); b->setCheckable(true); b->setAutoRaise(true);
    b->setObjectName(name);
    return b;
}
}

SearchPanel::SearchPanel(QWidget *parent) : QWidget(parent)
{
    setObjectName("ideSearch");
    auto l=new QVBoxLayout(this); l->setContentsMargins(6,4,6,4); l->setSpacing(3);
    auto row1=new QHBoxLayout; row1->setSpacing(4);
    query=new QLineEdit; query->setObjectName("ideSearchQuery"); query->setPlaceholderText("Search the project");
    caseButton=toggle("Aa","Match case","ideSearchCase"); wordButton=toggle("ab","Whole word","ideSearchWord");
    regexButton=toggle(".*","Regular expression","ideSearchRegex");
    row1->addWidget(query,1); row1->addWidget(caseButton); row1->addWidget(wordButton); row1->addWidget(regexButton);
    auto row2=new QHBoxLayout; row2->setSpacing(4);
    replacement=new QLineEdit; replacement->setObjectName("ideSearchReplace"); replacement->setPlaceholderText("Replace");
    auto every=new QToolButton; every->setObjectName("ideSearchReplaceAll"); every->setText("Replace all"); every->setAutoRaise(true);
    row2->addWidget(replacement,1); row2->addWidget(every);
    auto row3=new QHBoxLayout; row3->setSpacing(10);
    row3->addWidget(new QLabel("In:"));
    declarations=new QCheckBox("declarations"); elements=new QCheckBox("elements");
    readScope=new QCheckBox("read / .cmd"); comments=new QCheckBox("comments");
    for(auto *c:{declarations,elements,readScope,comments}) { c->setChecked(true); row3->addWidget(c); }
    declarations->setObjectName("ideSearchDeclarations"); elements->setObjectName("ideSearchElements");
    readScope->setObjectName("ideSearchRead"); comments->setObjectName("ideSearchComments");
    row3->addSpacing(12); row3->addWidget(new QLabel("Files:"));
    filter=new QLineEdit("*.fe *.cmd"); filter->setObjectName("ideSearchFiles"); filter->setMaximumWidth(180);
    row3->addWidget(filter); row3->addStretch();
    summary=new QLabel; summary->setObjectName("ideSearchSummary"); row3->addWidget(summary);
    tree=new QTreeWidget; tree->setObjectName("ideSearchResults"); tree->setColumnCount(2); tree->header()->hide();
    tree->setFrameShape(QFrame::NoFrame); tree->setUniformRowHeights(true);
    tree->header()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    l->addLayout(row1); l->addLayout(row2); l->addLayout(row3); l->addWidget(tree,1);
    connect(query,&QLineEdit::returnPressed,this,[this] { runSearch(); });
    connect(filter,&QLineEdit::returnPressed,this,[this] { runSearch(); });
    connect(replacement,&QLineEdit::textChanged,this,[this] { if(!query->text().isEmpty()) runSearch(); });
    for(auto *b:{caseButton,wordButton,regexButton}) connect(b,&QToolButton::toggled,this,[this] { runSearch(); });
    for(auto *c:{declarations,elements,readScope,comments}) connect(c,&QCheckBox::toggled,this,[this] { runSearch(); });
    connect(every,&QToolButton::clicked,this,[this] { runSearch(); if(!found.isEmpty() && replaceAll) replaceAll(found); });
    connect(tree,&QTreeWidget::itemActivated,this,[this](QTreeWidgetItem *item,int) {
        if(!item->parent() || !activatedAt) return;
        activatedAt(item->parent()->data(0,Qt::UserRole).toString(),item->data(0,Qt::UserRole).toInt(),item->data(0,Qt::UserRole+1).toInt());
    });
}

SearchOptions SearchPanel::options() const
{
    SearchOptions o;
    o.caseSensitive=caseButton->isChecked(); o.wholeWord=wordButton->isChecked(); o.regex=regexButton->isChecked();
    o.declarations=declarations->isChecked(); o.elements=elements->isChecked();
    o.read=readScope->isChecked(); o.comments=comments->isChecked();
    return o;
}

void SearchPanel::setOptions(const SearchOptions &o)
{
    const QSignalBlocker b1(caseButton), b2(wordButton), b3(regexButton), b4(declarations), b5(elements), b6(readScope), b7(comments);
    caseButton->setChecked(o.caseSensitive); wordButton->setChecked(o.wholeWord); regexButton->setChecked(o.regex);
    declarations->setChecked(o.declarations); elements->setChecked(o.elements);
    readScope->setChecked(o.read); comments->setChecked(o.comments);
}

void SearchPanel::focusQuery(bool replace)
{
    (replace?replacement:query)->setFocus();
    (replace?replacement:query)->selectAll();
}

void SearchPanel::runSearch()
{
    found.clear();
    QString error;
    const QString with=replacement->text();
    if(!query->text().isEmpty() && files) found=search(files(filter->text()),query->text(),options(),&with,&error);
    if(!error.isEmpty()) { tree->clear(); summary->setText("Bad pattern: "+error); return; }
    fill();
}

void SearchPanel::fill()
{
    tree->clear();
    int total=0;
    const bool replacing=!replacement->text().isEmpty();
    for(const auto &f:found) {
        auto file=new QTreeWidgetItem(tree,{QFileInfo(f.path).fileName(),QString::number(f.matches.size())});
        file->setData(0,Qt::UserRole,f.path); file->setToolTip(0,f.path);
        QFont bold=file->font(0); bold.setBold(true); file->setFont(0,bold);
        for(const auto &m:f.matches) {
            QString shown=m.lineText.trimmed();
            if(replacing) {
                const QString lead=m.lineText.left(m.column), tail=m.lineText.mid(m.column+m.length);
                shown=(lead+m.matched+QString::fromUtf8(" → ")+m.replacement+tail).trimmed();
            }
            auto row=new QTreeWidgetItem(file,{QString::number(m.line+1),shown});
            row->setData(0,Qt::UserRole,m.line); row->setData(0,Qt::UserRole+1,m.column);
            row->setTextAlignment(0,Qt::AlignRight|Qt::AlignVCenter);
        }
        file->setExpanded(true);
        total+=int(f.matches.size());
    }
    summary->setText(query->text().isEmpty()?QString():QString("%1 in %2 files").arg(total).arg(found.size()));
}

}
