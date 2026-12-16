// Editor workspace Task 20 (D-238): see searchpanel.h. Card G: a file row
// reads "▾ mound.fe 4" (bold, faint count); a match row reads "  4  PARAMETER
// angletheta = 90" with the old text struck through on red and the new text
// on green while a replacement is typed.
#include "theme.h"
#include "ide/searchpanel.h"
#include "responsive.h"
#include "ide/popupstyle.h"

#include <QAbstractTextDocumentLayout>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QTextDocument>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace Ide {
namespace {
constexpr int HtmlRole=Qt::UserRole+5;

QToolButton *chip(const QString &text,const QString &tip,const QString &name)
{
    auto b=new QToolButton; b->setText(text); b->setToolTip(tip); b->setCheckable(true);
    b->setObjectName(name); b->setFocusPolicy(Qt::NoFocus); b->setCursor(Qt::PointingHandCursor);
    Theme::setRole(b,"segment");
    return b;
}

// One rich-text line per row, the .res row of card G.
class ResultDelegate : public QStyledItemDelegate {
public:
    ResultDelegate(QObject *parent,const bool *dark) : QStyledItemDelegate(parent), dark(dark) {}
    void paint(QPainter *p,const QStyleOptionViewItem &option,const QModelIndex &index) const override
    {
        const PopupPalette pal=popupPalette(*dark);
        p->save();
        if(option.state & QStyle::State_Selected) p->fillRect(option.rect,pal.selected);
        QTextDocument doc; doc.setDocumentMargin(0); doc.setDefaultFont(option.font);
        doc.setDefaultStyleSheet(QString("body { color: %1; }").arg(pal.text.name()));
        doc.setHtml("<body>"+index.data(HtmlRole).toString()+"</body>");
        const int y=option.rect.top()+(option.rect.height()-int(doc.size().height()))/2;
        p->translate(option.rect.left()+10,y);
        p->setClipRect(QRect(0,0,option.rect.width()-12,option.rect.height()));
        doc.documentLayout()->draw(p,QAbstractTextDocumentLayout::PaintContext());
        p->restore();
    }
    QSize sizeHint(const QStyleOptionViewItem &option,const QModelIndex &) const override
    {
        return QSize(400,QFontMetrics(option.font).height()+4);
    }
private:
    const bool *dark;
};
}

SearchPanel::SearchPanel(QWidget *parent) : QWidget(parent)
{
    setObjectName("ideSearch");
    auto l=new QVBoxLayout(this); l->setContentsMargins(0,0,0,0); l->setSpacing(0);
    auto field=[&](QHBoxLayout *row) { row->setContentsMargins(10,6,10,0); row->setSpacing(6); l->addLayout(row); };
    auto row1=new QHBoxLayout; field(row1);
    query=new QLineEdit; query->setObjectName("ideSearchQuery"); query->setPlaceholderText("Search the project");
    caseButton=chip("Aa","Match case","ideSearchCase"); wordButton=chip("ab","Whole word","ideSearchWord");
    regexButton=chip(".*","Regular expression","ideSearchRegex");
    row1->addWidget(query,1); row1->addWidget(caseButton); row1->addWidget(wordButton); row1->addWidget(regexButton);
    auto row2=new QHBoxLayout; field(row2);
    replacement=new QLineEdit; replacement->setObjectName("ideSearchReplace"); replacement->setPlaceholderText("Replace");
    auto every=new QToolButton; every->setObjectName("ideSearchReplaceAll"); every->setText("Replace all");
    every->setFocusPolicy(Qt::NoFocus); every->setCursor(Qt::PointingHandCursor);
    Theme::setRole(every,"command","replace-all");
    row2->addWidget(replacement,1); row2->addWidget(every);
    auto row3=new QHBoxLayout; field(row3); row3->setContentsMargins(10,6,10,4);
    // D-253: the scope segments wrap in a flow row, so their role padding
    // does not set the Editor's minimum width (QA-008).
    auto scopes=new QWidget; auto scopeFlow=new FlowLayout(scopes,6); scopeFlow->setContentsMargins(0,0,0,0);
    scopeFlow->addWidget(new QLabel("In:"));
    row3->addWidget(scopes,1);
    declarations=chip("declarations","Header declarations","ideSearchDeclarations");
    elements=chip("elements","Element rows","ideSearchElements");
    readScope=chip("read / .cmd","Read commands and scripts","ideSearchRead");
    comments=chip("comments","Comments","ideSearchComments");
    for(auto *c:{declarations,elements,readScope,comments}) { c->setChecked(true); scopeFlow->addWidget(c); }
    // QA-008: the file filter shares the short Replace row, and the summary
    // takes only the room left (a long "Bad pattern" text must not widen
    // the Editor), so this page does not set the Editor's minimum width.
    row2->addSpacing(8); row2->addWidget(new QLabel("Files:"));
    filter=new QLineEdit("*.fe *.cmd"); filter->setObjectName("ideSearchFiles"); filter->setFixedWidth(120);
    row2->addWidget(filter);
    summary=new QLabel; summary->setObjectName("ideSearchSummary");
    summary->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); summary->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
    row3->addSpacing(8); row3->addWidget(summary,1);
    tree=new QTreeWidget; tree->setObjectName("ideSearchResults"); tree->setColumnCount(1); tree->header()->hide();
    tree->setFrameShape(QFrame::NoFrame); tree->setUniformRowHeights(true); tree->setRootIsDecorated(false);
    tree->setIndentation(0); tree->setItemDelegate(new ResultDelegate(tree,&dark));
    l->addWidget(tree,1);
    connect(query,&QLineEdit::returnPressed,this,[this] { runSearch(); });
    connect(filter,&QLineEdit::returnPressed,this,[this] { runSearch(); });
    connect(replacement,&QLineEdit::textChanged,this,[this] { if(!query->text().isEmpty()) runSearch(); });
    for(auto *b:{caseButton,wordButton,regexButton,declarations,elements,readScope,comments})
        connect(b,&QToolButton::toggled,this,[this] { runSearch(); });
    connect(every,&QToolButton::clicked,this,[this] {
        // F2: a preview of other inputs is refreshed first; Replace all then commits what it shows.
        if(foundKey!=inputsKey()) {
            runSearch();
            if(!found.isEmpty()) summary->setText(summary->text()+" · preview updated; press Replace all to apply it");
            return;
        }
        if(!found.isEmpty() && replaceAll) replaceAll(found,covered);
    });
    connect(tree,&QTreeWidget::itemClicked,this,[this](QTreeWidgetItem *item,int) {
        if(!item->parent()) setFileRow(item,!item->isExpanded());       // the ▾/▸ row folds its matches
    });
    connect(tree,&QTreeWidget::itemActivated,this,[this](QTreeWidgetItem *item,int) {
        if(!item->parent() || !activatedAt) return;
        activatedAt(item->parent()->data(0,Qt::UserRole).toString(),item->data(0,Qt::UserRole).toInt(),item->data(0,Qt::UserRole+1).toInt());
    });
    applyTheme(true);
}

void SearchPanel::applyTheme(bool isDark)
{
    dark=isDark;
    const PopupPalette p=popupPalette(dark);
    setStyleSheet(fieldStyleSheet("ideSearch",dark,false)+
                  QString("#ideSearchResults { background: %1; border: none; font-size: 12.5px; }").arg(p.panel.name()));
    fill();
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

QString SearchPanel::inputsKey() const
{
    const SearchOptions o=options();
    return QStringList{query->text(),replacement->text(),filter->text(),
                       QString("%1%2%3%4%5%6%7").arg(o.regex).arg(o.caseSensitive).arg(o.wholeWord).arg(o.declarations)
                           .arg(o.elements).arg(o.read).arg(o.comments)}.join(QChar(0x1f));
}

void SearchPanel::runSearch()
{
    found.clear(); covered=SearchManifest();
    foundKey=inputsKey();
    QString error;
    const QString with=replacement->text();
    if(!query->text().isEmpty() && files) found=search(files(filter->text(),&covered),query->text(),options(),&with,&error);
    if(!error.isEmpty()) { tree->clear(); summary->setText("Bad pattern: "+error); summary->setToolTip(summary->text()); return; }
    fill();
}

void SearchPanel::setFileRow(QTreeWidgetItem *file,bool expanded)
{
    const PopupPalette p=popupPalette(dark);
    file->setExpanded(expanded);
    file->setData(0,HtmlRole,QString("<span style='color:%1;font-weight:600'>%2 %3</span> <span style='color:%4'>%5</span>")
                                 .arg(p.white.name(),expanded?QStringLiteral("&#9662;"):QStringLiteral("&#9656;"),
                                      QFileInfo(file->data(0,Qt::UserRole).toString()).fileName().toHtmlEscaped(),
                                      p.faint.name()).arg(file->data(0,Qt::UserRole+2).toInt()));
}

void SearchPanel::fill()
{
    tree->clear();
    const PopupPalette p=popupPalette(dark);
    int total=0;
    const bool replacing=!replacement->text().isEmpty();
    for(const auto &f:found) {
        auto file=new QTreeWidgetItem(tree,{QFileInfo(f.path).fileName()+u' '+QString::number(f.matches.size())});
        file->setData(0,Qt::UserRole,f.path); file->setData(0,Qt::UserRole+2,int(f.matches.size())); file->setToolTip(0,f.path);
        for(const auto &m:f.matches) {
            // Leading space trimmed once, so the column stays as written after it.
            const QString line=m.lineText;
            int lead=0; while(lead<m.column && line[lead].isSpace()) ++lead;
            const QString before=line.mid(lead,m.column-lead), tail=line.mid(m.column+m.length);
            QString html=QString("<span style='color:%1'>%2</span>&nbsp;&nbsp;").arg(p.dim.name())
                             .arg(QString::number(m.line+1).rightJustified(3,u' ').replace(u' ',QStringLiteral("&nbsp;")));
            html+=before.toHtmlEscaped();
            if(replacing)
                html+=QString("<span style='background:%1;color:%2;text-decoration:line-through'>%3</span>"
                              "<span style='background:%4;color:%5'>%6</span>")
                          .arg(p.oldBack.name(),p.oldText.name(),m.matched.toHtmlEscaped(),p.newBack.name(),p.newText.name(),
                               m.replacement.toHtmlEscaped());
            else html+=QString("<span style='background:%1;color:%2'>%3</span>").arg(p.toggleOnBack.name(),p.white.name(),m.matched.toHtmlEscaped());
            html+=tail.toHtmlEscaped();
            const QString plain=QString("%1  %2").arg(m.line+1).arg(before+m.matched+(replacing?QString::fromUtf8(" → ")+m.replacement:QString())+tail);
            auto row=new QTreeWidgetItem(file,{plain});
            row->setData(0,HtmlRole,html); row->setToolTip(0,plain);
            row->setData(0,Qt::UserRole,m.line); row->setData(0,Qt::UserRole+1,m.column);
        }
        setFileRow(file,true);
        total+=int(f.matches.size());
    }
    QString text=query->text().isEmpty()?QString():QString("%1 in %2 files").arg(total).arg(found.size());
    // FIX-095: a search that did not cover every file says so; Replace all refuses it.
    if(!query->text().isEmpty() && !covered.complete)
        text+=" · partial search: "+(covered.skipped.size()==1?covered.skipped.first():QString("%1 files or limits not searched").arg(covered.skipped.size()));
    summary->setText(text);
    summary->setToolTip(covered.complete?text:text+"\n"+covered.skipped.join("\n"));
}

}
