// Editor workspace Task 20 (D-238): see findbar.h. Matches come from the same
// searchText the project search uses, with every scope on; indicator 21
// highlights them.
#include "theme.h"
#include "ide/findbar.h"
#include "ide/feeditor.h"
#include "ide/popupstyle.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace Ide {
namespace {
using SB=QsciScintillaBase;
constexpr int MatchIndicator=26; // 21-23 diagnostics, 24-25 Assist

QToolButton *toggle(const QString &text,const QString &tip,const QString &name)
{
    auto b=new QToolButton; b->setText(text); b->setToolTip(tip); b->setCheckable(true); b->setFocusPolicy(Qt::NoFocus); b->setCursor(Qt::PointingHandCursor);
    b->setObjectName(name);
    Theme::setRole(b,"segment");
    return b;
}
// UTF-16 offsets of `text` to UTF-8 byte positions, for sorted offsets.
QVector<long> bytePositions(const QString &text,const QVector<qsizetype> &offsets)
{
    QVector<long> out; out.reserve(offsets.size());
    long bytes=0; qsizetype from=0;
    for(qsizetype o:offsets) { bytes+=long(QStringView(text).mid(from,o-from).toUtf8().size()); from=o; out.append(bytes); }
    return out;
}
}

FindBar::FindBar(QWidget *parent) : QWidget(parent)
{
    setObjectName("ideFindBar");
    auto rows=new QVBoxLayout(this); rows->setContentsMargins(10,6,10,6); rows->setSpacing(6);
    setAttribute(Qt::WA_StyledBackground,true);
    auto top=new QHBoxLayout; top->setSpacing(4);
    findText=new QLineEdit; findText->setObjectName("ideFindText"); findText->setPlaceholderText("Find");
    caseButton=toggle("Aa","Match case","ideFindCase");
    wordButton=toggle("ab","Whole word","ideFindWord");
    regexButton=toggle(".*","Regular expression","ideFindRegex");
    selectionButton=toggle("in selection","Find in the selected text only","ideFindSelection");
    highlightButton=toggle("highlight","Highlight every match","ideFindHighlight"); highlightButton->setChecked(true);
    count=new QLabel; count->setObjectName("ideFindCount"); count->setMinimumWidth(80);
    // D-253: Lucide icons, not glyphs; quiet help buttons with accessible names.
    auto prev=new QToolButton; prev->setToolTip("Previous match (Shift+F3)"); prev->setAccessibleName("Previous match"); prev->setObjectName("ideFindPrevious");
    auto nextButton=new QToolButton; nextButton->setToolTip("Next match (F3)"); nextButton->setAccessibleName("Next match"); nextButton->setObjectName("ideFindNext");
    auto closeButton=new QToolButton; closeButton->setToolTip("Close (Esc)"); closeButton->setAccessibleName("Close find"); closeButton->setObjectName("ideFindClose");
    Theme::setRole(prev,"help","chevron-up"); Theme::setRole(nextButton,"help","chevron-down"); Theme::setRole(closeButton,"help","x");
    top->addWidget(findText,1);
    for(auto *w:{caseButton,wordButton,regexButton,selectionButton,highlightButton}) top->addWidget(w);
    top->addWidget(count); top->addWidget(prev); top->addWidget(nextButton); top->addWidget(closeButton);
    replaceRow=new QWidget; auto bottom=new QHBoxLayout(replaceRow); bottom->setContentsMargins(0,0,0,0); bottom->setSpacing(4);
    replaceText=new QLineEdit; replaceText->setObjectName("ideReplaceText"); replaceText->setPlaceholderText("Replace");
    auto one=new QToolButton; one->setText("Replace"); one->setObjectName("ideReplaceOne"); 
    auto every=new QToolButton; every->setText("Replace all"); every->setObjectName("ideReplaceAll"); 
    Theme::setRole(one,"command","replace"); Theme::setRole(every,"command","replace-all");
    bottom->addWidget(replaceText,1); bottom->addWidget(one); bottom->addWidget(every); bottom->addStretch();
    rows->addLayout(top); rows->addWidget(replaceRow);
    connect(findText,&QLineEdit::textChanged,this,[this] { refresh(); select(0); });
    connect(replaceText,&QLineEdit::textChanged,this,[this] { refresh(); });
    connect(selectionButton,&QToolButton::toggled,this,[this](bool on) { if(on) takeRange(); else dropRange(); refresh(); });
    for(auto *b:{caseButton,wordButton,regexButton,highlightButton})
        connect(b,&QToolButton::toggled,this,[this] { refresh(); });
    connect(prev,&QToolButton::clicked,this,[this] { next(-1); });
    connect(nextButton,&QToolButton::clicked,this,[this] { next(1); });
    connect(closeButton,&QToolButton::clicked,this,[this] { dismiss(); });
    connect(one,&QToolButton::clicked,this,[this] { replaceOne(); });
    connect(every,&QToolButton::clicked,this,[this] { replaceAll(); });
    findText->installEventFilter(this); replaceText->installEventFilter(this);
    refreshTimer=new QTimer(this); refreshTimer->setSingleShot(true); refreshTimer->setInterval(100);
    connect(refreshTimer,&QTimer::timeout,this,[this] { if(!isHidden()) refresh(); });
    applyTheme(true);
    hide();
}

SearchOptions FindBar::options() const
{
    SearchOptions o;
    o.caseSensitive=caseButton->isChecked(); o.wholeWord=wordButton->isChecked(); o.regex=regexButton->isChecked();
    return o;
}

void FindBar::applyTheme(bool dark)
{
    const PopupPalette p=popupPalette(dark);
    // D-253: the buttons take the app's role rules; only the fields and the bar are local.
    setStyleSheet(fieldStyleSheet("ideFindBar",dark,false)+
                  QString("#ideFindBar { border-bottom: 1px solid %1; }"
                          "#ideFindBar #ideFindCount { color: %2; font-size: 12px; }")
                      .arg(p.line.name(),p.dim.name()));
}

void FindBar::setOptions(const SearchOptions &o,bool inSelection,bool highlightAll)
{
    caseButton->setChecked(o.caseSensitive); wordButton->setChecked(o.wholeWord); regexButton->setChecked(o.regex);
    selectionButton->setChecked(inSelection); highlightButton->setChecked(highlightAll);
    refresh();
}

void FindBar::setEditor(FeEditor *e)
{
    if(editor==e) return;
    if(editor) { editor->SendScintilla(SB::SCI_SETINDICATORCURRENT,(unsigned long)MatchIndicator);
                 editor->SendScintilla(SB::SCI_INDICATORCLEARRANGE,0UL,editor->SendScintilla(SB::SCI_GETLENGTH)); }
    disconnect(textConnection);
    editor=e; found.clear(); currentMatch=-1;   // FIX-236: another document's offsets
    if(editor) {
        editor->SendScintilla(SB::SCI_INDICSETSTYLE,(unsigned long)MatchIndicator,long(SB::INDIC_ROUNDBOX));
        editor->SendScintilla(SB::SCI_INDICSETFORE,(unsigned long)MatchIndicator,QColor("#e2b340"));
        editor->SendScintilla(SB::SCI_INDICSETALPHA,(unsigned long)MatchIndicator,70L);
        editor->SendScintilla(SB::SCI_INDICSETOUTLINEALPHA,(unsigned long)MatchIndicator,150L);
        // FIX-237: Qt refuses UniqueConnection for a lambda, so the old connection is dropped above.
        textConnection=connect(editor,&QsciScintilla::textChanged,this,[this] {
            if(replacing) return;
            // The offsets are out of date at once; an action searches again. One
            // delayed search follows a run of edits (typing, Rename, Format).
            found.clear(); currentMatch=-1;
            if(!isHidden()) refreshTimer->start();
        });
    }
}

void FindBar::takeRange()
{
    dropRange();
    if(!editor) return;
    rangeEditor=editor;
    rangeBegin=editor->SendScintilla(SB::SCI_GETSELECTIONSTART); rangeEnd=editor->SendScintilla(SB::SCI_GETSELECTIONEND);
    rangeConnection=connect(editor,&QsciScintillaBase::SCN_MODIFIED,this,[this](int at,int type,const char *,int length,int,int,int,int,int,int) {
        if(type&SB::SC_MOD_INSERTTEXT) {
            // Text put at an edge is outside, unless this bar put it there.
            if(replacing?at<rangeBegin:at<=rangeBegin) rangeBegin+=length;
            if(replacing?at<=rangeEnd:at<rangeEnd) rangeEnd+=length;
            rangeEnd=qMax(rangeBegin,rangeEnd);
        } else if(type&SB::SC_MOD_DELETETEXT) {
            auto moved=[&](long p) { return p<=at?p:qMax(long(at),p-length); };
            rangeBegin=moved(rangeBegin); rangeEnd=moved(rangeEnd);
        }
    });
}

void FindBar::dropRange()
{
    disconnect(rangeConnection);
    rangeEditor=nullptr; rangeBegin=rangeEnd=-1;
}

bool FindBar::apply(const QVector<TextEdit> &edits)
{
    replacing=true;
    const bool ok=editor->applyTextEdits(edits);
    replacing=false;
    return ok;
}

void FindBar::open(FeEditor *e,bool replace)
{
    setEditor(e);
    replaceRow->setVisible(replace);
    const QString selected=editor && editor->hasSelectedText()?editor->selectedText():QString();
    const bool block=selected.contains(u'\n');
    // FIX-234: a multi-line selection becomes the "in selection" range. Otherwise
    // only a bar that is already open keeps the range it has in this editor.
    if(block || isHidden() || !hasRange()) {
        const QSignalBlocker quiet(selectionButton);
        dropRange(); selectionButton->setChecked(block);
        if(block) takeRange();
    }
    if(!selected.isEmpty() && !block) {
        // Without the field's signal, which would move the selection to the first match.
        const QSignalBlocker quiet(findText);
        findText->setText(selected);
    }
    show();
    findText->setFocus(); findText->selectAll();
    refresh();
}

void FindBar::dismiss()
{
    hide();
    { const QSignalBlocker quiet(selectionButton); selectionButton->setChecked(false); }   // F3 has no hidden limit
    dropRange(); found.clear(); currentMatch=-1;
    if(editor) {
        editor->SendScintilla(SB::SCI_SETINDICATORCURRENT,(unsigned long)MatchIndicator);
        editor->SendScintilla(SB::SCI_INDICATORCLEARRANGE,0UL,editor->SendScintilla(SB::SCI_GETLENGTH));
        editor->setFocus();
    }
}

void FindBar::refresh()
{
    refreshTimer->stop(); found.clear(); currentMatch=-1;
    if(!editor) { count->clear(); return; }
    QString error;
    const QString replacement=replaceText->text();
    found=searchText(editor->text(),editor->styler()->isScript(),findText->text(),options(),&replacement,&error);
    const QByteArray bytes=editor->text().toUtf8();
    auto utf16=[&](long at) { return QString::fromUtf8(bytes.left(at)).size(); };
    const bool limited=selectionButton->isChecked(), refused=limited && !hasRange();
    if(refused) found.clear();
    else if(limited) {
        const qsizetype from=utf16(rangeBegin), to=utf16(rangeEnd);
        QVector<SearchMatch> inside;
        for(const auto &m:found) if(m.begin>=from && m.begin+m.length<=to) inside.append(m);
        found=inside;
    }
    // FIX-238: the match that is selected in the editor is the current one.
    const qsizetype begin=utf16(editor->SendScintilla(SB::SCI_GETSELECTIONSTART)), end=utf16(editor->SendScintilla(SB::SCI_GETSELECTIONEND));
    for(int i=0;i<found.size();++i) if(found[i].begin==begin && found[i].begin+found[i].length==end) { currentMatch=i; break; }
    if(!isHidden()) paintMatches();
    if(!error.isEmpty()) count->setText("Bad pattern");
    else if(findText->text().isEmpty()) count->clear();
    else if(refused) count->setText("Nothing selected");
    else if(currentMatch>=0) count->setText(QString("%1 of %2").arg(currentMatch+1).arg(found.size()));
    else count->setText(found.isEmpty()?QStringLiteral("No results"):QString("%1 found").arg(found.size()));
}

void FindBar::paintMatches()
{
    if(!editor) return;
    editor->SendScintilla(SB::SCI_SETINDICATORCURRENT,(unsigned long)MatchIndicator);
    editor->SendScintilla(SB::SCI_INDICATORCLEARRANGE,0UL,editor->SendScintilla(SB::SCI_GETLENGTH));
    if(!highlightButton->isChecked() || found.isEmpty()) return;
    QVector<qsizetype> offsets; for(const auto &m:found) { offsets<<m.begin<<m.begin+m.length; }
    const auto at=bytePositions(editor->text(),offsets);
    for(int i=0;i<found.size();++i)
        editor->SendScintilla(SB::SCI_INDICATORFILLRANGE,(unsigned long)at[2*i],at[2*i+1]-at[2*i]);
}

void FindBar::select(int index)
{
    if(!editor || index<0 || index>=found.size()) return;
    currentMatch=index;
    const auto at=bytePositions(editor->text(),{found[index].begin,found[index].begin+found[index].length});
    editor->SendScintilla(SB::SCI_SETSEL,(unsigned long)at[0],at[1]);
    editor->SendScintilla(SB::SCI_SCROLLCARET);
    count->setText(QString("%1 of %2").arg(index+1).arg(found.size()));
}

bool FindBar::next(int direction)
{
    if(!editor) return false;
    if(found.isEmpty()) refresh();
    if(found.isEmpty()) return false;
    // From the caret: the first match after it (or before it, going back).
    const long caret=editor->SendScintilla(SB::SCI_GETSELECTIONSTART);
    const long end=editor->SendScintilla(SB::SCI_GETSELECTIONEND);
    const QString all=editor->text();
    const qsizetype from=QString::fromUtf8(all.toUtf8().left(int(direction>0?end:caret))).size();
    int pick=-1;
    if(direction>0) { for(int i=0;i<found.size();++i) if(found[i].begin>=from) { pick=i; break; } if(pick<0) pick=0; }
    else { for(int i=int(found.size())-1;i>=0;--i) if(found[i].begin<from) { pick=i; break; } if(pick<0) pick=int(found.size())-1; }
    select(pick);
    return true;
}

bool FindBar::replaceOne()
{
    if(!editor) return false;
    refresh();                                 // the selection may have moved since
    if(currentMatch<0) return next(1);
    const SearchMatch m=found[currentMatch];
    if(!apply({{m.begin,m.begin+m.length,m.replacement}})) return false;
    const int at=currentMatch;
    refresh();
    // The next match after the replacement, so Replace walks the file.
    for(int i=0;i<found.size();++i) if(found[i].begin>=m.begin+m.replacement.size()) { select(i); return true; }
    if(!found.isEmpty()) select(qMin(at,int(found.size())-1));
    return true;
}

int FindBar::replaceAll()
{
    if(!editor) return 0;
    refresh();
    const int n=int(found.size());
    if(n && !apply(replaceEdits(found))) return 0;
    refresh();
    count->setText(QString("%1 replaced").arg(n));
    return n;
}

bool FindBar::eventFilter(QObject *watched,QEvent *event)
{
    if(event->type()==QEvent::KeyPress) {
        const auto *k=static_cast<QKeyEvent *>(event);
        if(k->key()==Qt::Key_Escape) { dismiss(); return true; }
        if(k->key()==Qt::Key_F3) { next(k->modifiers()&Qt::ShiftModifier?-1:1); return true; }
        if(k->key()==Qt::Key_Return || k->key()==Qt::Key_Enter) {
            if(watched==replaceText) { if(k->modifiers()&Qt::ControlModifier) replaceAll(); else replaceOne(); }
            else next(k->modifiers()&Qt::ShiftModifier?-1:1);
            return true;
        }
    }
    return QWidget::eventFilter(watched,event);
}

}
