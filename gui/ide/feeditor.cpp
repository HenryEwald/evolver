// Editor workspace (D-238): see feeditor.h. Keys follow plan section 5.2;
// QScintilla's own defaults that clash (Ctrl+D duplicate, Ctrl+L cut line,
// Ctrl+T transpose, Ctrl+Shift+L delete line) are intercepted here first.
#include "ide/feeditor.h"
#include "ide/mathfield.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QHash>
#include <QMenu>
#include <QImage>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QHelpEvent>
#include <QPainter>
#include <QToolTip>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace Ide {
namespace {
using SB=QsciScintillaBase;

QFont editorFont()
{
    const auto families=QFontDatabase::families();
    QFont f(families.contains("Cascadia Mono")?QStringLiteral("Cascadia Mono"):QStringLiteral("Consolas"));
    f.setStyleHint(QFont::Monospace); f.setFixedPitch(true); f.setPointSizeF(10);
    return f;
}

QString leadingSpace(const QString &text)
{
    int i=0; while(i<text.size() && (text[i]==u' ' || text[i]==u'\t')) ++i;
    return text.left(i);
}

bool opensBlockHeader(const LexedLine &l,const QString &text,Region region)
{
    if(region!=Region::Header) return false;
    for(const auto &t:l.tokens) {
        if(t.kind==Tok::Space) continue;
        if(t.kind!=Tok::Keyword) return false;
        const auto w=text.mid(t.begin,t.length).toLower();
        return w==u"constraint" || w==u"boundary" || w==u"quantity" || w==u"method_instance";
    }
    return false;
}

QChar closerFor(QChar c)
{
    return c==u'('?u')':c==u'['?u']':c==u'{'?u'}':c==u'"'?u'"':QChar();
}
}

FeEditor::FeEditor(bool script,QWidget *parent) : QsciScintilla(parent)
{
    setObjectName("ideEditor");
    setUtf8(true); setEolMode(EolUnix);
    lexerObject=new FeStyler(script,this);
    setLexer(lexerObject);
    // D-261: an edit invalidates the styler's line-state checkpoints from its
    // first changed line. Connected first, so later SCN_MODIFIED handlers
    // already read states of the new text.
    connect(this,&QsciScintillaBase::SCN_MODIFIED,this,[this](int position,int type,const char *,int,int,int,int,int,int,int) {
        if(type & (SB::SC_MOD_INSERTTEXT|SB::SC_MOD_DELETETEXT))
            lexerObject->textChangedFrom(int(SendScintilla(SB::SCI_LINEFROMPOSITION,(unsigned long)position)));
    });
    setIndentationsUseTabs(false); setIndentationWidth(4); setTabWidth(4); setAutoIndent(false);
    setBraceMatching(SloppyBraceMatch); setCaretLineVisible(true);
    // Multi-cursor (Task 3): typing into every caret, paste into each, and
    // virtual space for column selections.
    SendScintilla(SB::SCI_SETMULTIPLESELECTION,1UL);
    SendScintilla(SB::SCI_SETADDITIONALSELECTIONTYPING,1UL);
    SendScintilla(SB::SCI_SETMULTIPASTE,1UL /* SC_MULTIPASTE_EACH */);
    SendScintilla(SB::SCI_SETVIRTUALSPACEOPTIONS,1UL /* SCVS_RECTANGULARSELECTION */);
    SendScintilla(SB::SCI_SETMOUSEDWELLTIME,450UL);
    // Margins (plan 5.3): change bar, symbols, line numbers, folding.
    setMarginType(MarginChange,QsciScintilla::SymbolMargin); setMarginWidth(MarginChange,3);
    setMarginMarkerMask(MarginChange,(1<<ChangeModified)|(1<<ChangeAdded));
    markerDefine(QsciScintilla::FullRectangle,ChangeModified);
    markerDefine(QsciScintilla::FullRectangle,ChangeAdded);
    setMarginType(MarginSymbol,QsciScintilla::SymbolMargin); setMarginWidth(MarginSymbol,16);
    setMarginMarkerMask(MarginSymbol,~((1<<ChangeModified)|(1<<ChangeAdded)) & 0x01FFFFFF);
    setMarginSensitivity(MarginSymbol,true);
    // Task 18: bookmarks (plan 5.3), Scintilla's own bookmark shape.
    SendScintilla(SB::SCI_MARKERDEFINE,(unsigned long)BookmarkMark,long(SB::SC_MARK_BOOKMARK));
    setMarginType(MarginNumber,QsciScintilla::NumberMargin); setMarginWidth(MarginNumber,QStringLiteral("00000"));
    setMarginMarkerMask(MarginNumber,0);
    setFolding(BoxedTreeFoldStyle,MarginFold);
    // A folded section shows its summary, not QScintilla's white line below it.
    SendScintilla(SB::SCI_SETFOLDFLAGS,0UL);
    // Mockup gutter: a dim chevron on each fold header, no boxes or tree lines.
    for(int m=SB::SC_MARKNUM_FOLDEREND;m<=SB::SC_MARKNUM_FOLDEROPEN;++m) {
        const bool open=m==SB::SC_MARKNUM_FOLDEROPEN || m==SB::SC_MARKNUM_FOLDEROPENMID;
        const bool closed=m==SB::SC_MARKNUM_FOLDER || m==SB::SC_MARKNUM_FOLDEREND;
        SendScintilla(SB::SCI_MARKERDEFINE,(unsigned long)m,
                      long(open?SB::SC_MARK_ARROWDOWN:closed?SB::SC_MARK_ARROW:SB::SC_MARK_EMPTY));
    }
    connect(this,&QsciScintilla::marginClicked,this,[this](int margin,int line,Qt::KeyboardModifiers mods) {
        if(margin==MarginSymbol && symbolMarginClicked) symbolMarginClicked(line,mods);
    });
    changeTimer.setSingleShot(true); changeTimer.setInterval(300);
    connect(&changeTimer,&QTimer::timeout,this,[this] { updateChangeBar(); });
    connect(this,&QsciScintilla::textChanged,this,[this] { if(!secondary) changeTimer.start(); });
    // D-242: the math cache and its annotation lines follow edits after a pause;
    // a caret move turns its line raw and the line it left rendered again.
    mathTimer.setSingleShot(true); mathTimer.setInterval(150);
    connect(&mathTimer,&QTimer::timeout,this,[this] { refreshMath(); });
    connect(this,&QsciScintilla::cursorPositionChanged,this,[this](int,int) {
        if(math!=MathMode::Off) viewport()->update();
        queueMathSync();
    });
    // Task 14: snippet tab stops follow every edit; indicator 20 draws them.
    connect(this,&QsciScintillaBase::SCN_MODIFIED,this,[this](int position,int type,const char *,int length,int,int,int,int,int,int) {
        trackModification(position,type,length);
    });
    SendScintilla(SB::SCI_INDICSETSTYLE,20UL,long(SB::INDIC_ROUNDBOX));
    SendScintilla(SB::SCI_INDICSETALPHA,20UL,60L);
    SendScintilla(SB::SCI_INDICSETOUTLINEALPHA,20UL,160L);
    SendScintilla(SB::SCI_INDICSETSTYLE,(unsigned long)DiagnosticIndicator,long(SB::INDIC_SQUIGGLE));
    SendScintilla(SB::SCI_INDICSETSTYLE,(unsigned long)DiagnosticIndicator+1,long(SB::INDIC_SQUIGGLE));
    SendScintilla(SB::SCI_INDICSETSTYLE,(unsigned long)DiagnosticIndicator+2,long(SB::INDIC_DOTS));
    applyTheme(Theme::current());
}

void FeEditor::applyTheme(Theme::Scheme s)
{
    scheme=s;
    const auto &p=syntaxPalette(s);
    const QFont font=editorFont();
    lexerObject->applyPalette(p,font);
    setFont(font); setMarginsFont(font);
    setPaper(p.background); setColor(p.text);
    setCaretForegroundColor(p.text); setCaretLineBackgroundColor(p.currentLine);
    setSelectionBackgroundColor(p.selection); setSelectionForegroundColor(p.text);
    setMarginsBackgroundColor(p.gutter); setMarginsForegroundColor(p.gutterText);
    setFoldMarginColors(p.foldMargin,p.foldMargin);
    SendScintilla(SB::SCI_INDICSETFORE,20UL,p.changeModified);
    // QScintilla's marker colour setters skip markers it did not allocate, so
    // the fold markers are coloured through Scintilla directly.
    for(int m=SB::SC_MARKNUM_FOLDEREND;m<=SB::SC_MARKNUM_FOLDEROPEN;++m) {
        SendScintilla(SB::SCI_MARKERSETFORE,(unsigned long)m,p.foldMarker);
        SendScintilla(SB::SCI_MARKERSETBACK,(unsigned long)m,p.foldMarker);
    }
    setMatchedBraceBackgroundColor(p.braceMatch); setMatchedBraceForegroundColor(p.text);
    setUnmatchedBraceBackgroundColor(p.braceBad); setUnmatchedBraceForegroundColor(p.text);
    setMarkerBackgroundColor(p.changeModified,ChangeModified); setMarkerForegroundColor(p.changeModified,ChangeModified);
    setMarkerBackgroundColor(p.changeAdded,ChangeAdded); setMarkerForegroundColor(p.changeAdded,ChangeAdded);
    SendScintilla(SB::SCI_MARKERSETFORE,(unsigned long)BookmarkMark,p.changeModified);
    SendScintilla(SB::SCI_MARKERSETBACK,(unsigned long)BookmarkMark,p.changeModified);
    // Additional carets and selections in the same colours as the main one.
    auto colour=[](const QColor &c) { return (unsigned long)(c.red()|(c.green()<<8)|(c.blue()<<16)); };
    SendScintilla(SB::SCI_SETADDITIONALCARETFORE,colour(p.text));
    SendScintilla(SB::SCI_SETADDITIONALSELBACK,colour(p.selection));
    // Task 24 (plan 5.7): wavy red, wavy amber and dotted blue problem
    // indicators, and the mockup's ✖ ⚠ ⓘ in the marker column.
    for(int s=0;s<3;++s) {
        SendScintilla(SB::SCI_INDICSETFORE,(unsigned long)(DiagnosticIndicator+s),colour(severityColour(scheme,s)));
        QImage mark(14,14,QImage::Format_ARGB32_Premultiplied); mark.fill(Qt::transparent);
        QPainter painter(&mark); painter.setRenderHint(QPainter::TextAntialiasing);
        QFont f=painter.font(); f.setPixelSize(12); f.setBold(s==0); painter.setFont(f);
        painter.setPen(severityColour(scheme,s));
        painter.drawText(mark.rect(),Qt::AlignCenter,QString::fromUtf8(s==0?"✖":s==1?"⚠":"ⓘ"));
        painter.end();
        markerDefine(mark,ErrorMark+s);
    }
    // Task 27 (card J, legend 10): a green ▶ on each runnable procedure line.
    // Task 28: a red ● breakpoint, hollow when its procedure was redefined.
    {
        const QColor ok=scheme==Theme::Scheme::Dark?QColor("#62c07a"):QColor("#2e8b47");
        const QColor bad=scheme==Theme::Scheme::Dark?QColor("#f0605a"):QColor("#c62828");
        auto draw=[&](int marker,const std::function<void(QPainter &)> &paint) {
            QImage mark(14,14,QImage::Format_ARGB32_Premultiplied); mark.fill(Qt::transparent);
            QPainter painter(&mark); painter.setRenderHint(QPainter::Antialiasing); paint(painter); painter.end();
            markerDefine(mark,marker);
        };
        draw(RunMark,[&](QPainter &p) {
            QPolygonF play; play<<QPointF(4,3)<<QPointF(11,7)<<QPointF(4,11);
            p.setPen(Qt::NoPen); p.setBrush(ok); p.drawPolygon(play); });
        draw(BreakpointMark,[&](QPainter &p) { p.setPen(Qt::NoPen); p.setBrush(bad); p.drawEllipse(QRectF(2.5,2.5,9,9)); });
        draw(BreakpointInactiveMark,[&](QPainter &p) { p.setPen(QPen(bad,1.5)); p.setBrush(Qt::NoBrush); p.drawEllipse(QRectF(3,3,8,8)); });
    }
    recolor();
    // Layouts depend on the font: rebuild them for the new theme.
    if(field) field->close();
    mathLines.clear();
    if(math!=MathMode::Off) refreshMath();
    viewport()->update();
}

void FeEditor::setDiagnostics(const QVector<DiagnosticMark> &marks)
{
    for(int s=0;s<3;++s) {
        SendScintilla(SB::SCI_SETINDICATORCURRENT,(unsigned long)(DiagnosticIndicator+s));
        SendScintilla(SB::SCI_INDICATORCLEARRANGE,0UL,long(length()));
        SendScintilla(SB::SCI_MARKERDELETEALL,long(ErrorMark+s));
    }
    QHash<int,int> worst;
    const int count=lines();
    for(const auto &m:marks) {
        const int s=qBound(0,m.severity,2);
        if(m.range.line<0 || m.range.line>=count) continue;
        const int endLine=qBound(m.range.line,m.range.endLine,count-1);
        const long b=bytePos(m.range.line,m.range.column);
        long e=bytePos(endLine,m.range.endColumn);
        if(e<=b) e=qMin(long(length()),b+1);
        if(e>b && m.squiggle) {
            SendScintilla(SB::SCI_SETINDICATORCURRENT,(unsigned long)(DiagnosticIndicator+s));
            SendScintilla(SB::SCI_INDICATORFILLRANGE,(unsigned long)b,e-b);
        }
        worst[m.range.line]=qMin(worst.value(m.range.line,s),s);
    }
    for(auto it=worst.cbegin();it!=worst.cend();++it)
        SendScintilla(SB::SCI_MARKERADD,(unsigned long)it.key(),long(ErrorMark+it.value()));
}

QString FeEditor::lineText(int line) const
{
    QString t=text(line);
    while(t.endsWith(u'\n') || t.endsWith(u'\r')) t.chop(1);
    return t;
}

long FeEditor::bytePos(int line,int column) const
{
    const long start=const_cast<FeEditor *>(this)->SendScintilla(SB::SCI_POSITIONFROMLINE,long(line));
    return start+lineText(line).left(column).toUtf8().size();
}

void FeEditor::replaceLine(int line,const QString &replacement)
{
    const long start=SendScintilla(SB::SCI_POSITIONFROMLINE,long(line));
    const long end=SendScintilla(SB::SCI_GETLINEENDPOSITION,long(line));
    const QByteArray bytes=replacement.toUtf8();
    SendScintilla(SB::SCI_SETTARGETSTART,start); SendScintilla(SB::SCI_SETTARGETEND,end);
    SendScintilla(SB::SCI_REPLACETARGET,uintptr_t(bytes.size()),bytes.constData());
}

int FeEditor::caretLine() const
{
    int line=0,index=0; getCursorPosition(&line,&index); return line;
}

int FeEditor::selectionCount() const
{
    return int(const_cast<FeEditor *>(this)->SendScintilla(SB::SCI_GETSELECTIONS));
}

// Task 27: ▶ marks follow edits like bookmarks; the workspace resets them
// from each index.
void FeEditor::setRunLines(const QVector<int> &lines)
{
    SendScintilla(SB::SCI_MARKERDELETEALL,long(RunMark));
    for(int line:lines) if(line>=0 && line<this->lines()) SendScintilla(SB::SCI_MARKERADD,(unsigned long)line,long(RunMark));
}

bool FeEditor::hasRunMark(int line) const
{
    return const_cast<FeEditor *>(this)->markersAtLine(line) & (1u<<RunMark);
}

// Task 28: breakpoint markers from the published list; a hollow one names
// a procedure redefined since the breakpoint was set (protocol 21ax).
void FeEditor::setBreakpoints(const QVector<QPair<int,bool>> &marks)
{
    // The session refresh calls this ten times a second. Leave the markers
    // (and the margin) alone when they already show these marks, wherever
    // edits have moved them.
    {
        QVector<QPair<int,bool>> want;
        for(const auto &m:marks) if(m.first>=0 && m.first<lines()) want.append(m);
        std::sort(want.begin(),want.end());
        want.erase(std::unique(want.begin(),want.end(),[](const auto &a,const auto &b) { return a.first==b.first; }),want.end());
        QVector<QPair<int,bool>> have;
        const unsigned mask=(1u<<BreakpointMark)|(1u<<BreakpointInactiveMark);
        for(int line=markerFindNext(0,mask);line>=0;line=markerFindNext(line+1,mask))
            have.append({line,bool(markersAtLine(line)&(1u<<BreakpointMark))});
        bool tipsMatch=markerTips.size()==want.size();
        for(const auto &m:want) if(!tipsMatch || !markerTips.contains(m.first)) { tipsMatch=false; break; }
        if(have==want && tipsMatch) return;
    }
    SendScintilla(SB::SCI_MARKERDELETEALL,long(BreakpointMark));
    SendScintilla(SB::SCI_MARKERDELETEALL,long(BreakpointInactiveMark));
    markerTips.clear();
    for(const auto &m:marks) {
        if(m.first<0 || m.first>=lines()) continue;
        SendScintilla(SB::SCI_MARKERADD,(unsigned long)m.first,long(m.second?BreakpointMark:BreakpointInactiveMark));
        markerTips.insert(m.first,m.second?QStringLiteral("breakpoint"):QStringLiteral("breakpoint inactive: procedure redefined"));
    }
}

bool FeEditor::hasBreakpoint(int line) const
{
    return const_cast<FeEditor *>(this)->markersAtLine(line) & ((1u<<BreakpointMark)|(1u<<BreakpointInactiveMark));
}

bool FeEditor::hasBookmark(int line) const
{
    return const_cast<FeEditor *>(this)->markersAtLine(line) & (1u<<BookmarkMark);
}

void FeEditor::setBookmark(int line,bool on)
{
    if(on==hasBookmark(line)) return;
    // Through Scintilla: QScintilla's markerAdd refuses markers it did not allocate.
    SendScintilla(on?SB::SCI_MARKERADD:SB::SCI_MARKERDELETE,(unsigned long)line,long(BookmarkMark));
}

bool FeEditor::applyTextEdits(QVector<TextEdit> edits)
{
    const QString all=text();
    bool ok=false; applyEdits(all,edits,&ok);           // validates order and overlap
    if(!ok) return false;
    if(edits.isEmpty()) return true;
    std::sort(edits.begin(),edits.end(),[](const TextEdit &a,const TextEdit &b) { return a.begin<b.begin; });
    // UTF-16 offsets to Scintilla's UTF-8 byte positions, in one pass.
    QVector<QPair<long,long>> at; at.reserve(edits.size());
    long bytes=0; qsizetype from=0;
    auto advance=[&](qsizetype to) { bytes+=long(QStringView(all).mid(from,to-from).toUtf8().size()); from=to; return bytes; };
    for(const auto &e:edits) { const long b=advance(e.begin); const long en=advance(e.end); at.append({b,en}); }
    beginUndoAction();
    for(int i=int(edits.size())-1;i>=0;--i) {
        const QByteArray r=edits[i].replacement.toUtf8();
        SendScintilla(SB::SCI_SETTARGETSTART,(unsigned long)at[i].first); SendScintilla(SB::SCI_SETTARGETEND,(unsigned long)at[i].second);
        SendScintilla(SB::SCI_REPLACETARGET,uintptr_t(r.size()),r.constData());
    }
    endUndoAction();
    return true;
}

QVector<int> FeEditor::bookmarkLines() const
{
    QVector<int> out;
    auto *self=const_cast<FeEditor *>(this);
    for(int line=self->markerFindNext(0,1u<<BookmarkMark);line>=0;line=self->markerFindNext(line+1,1u<<BookmarkMark))
        out.append(line);
    return out;
}

QVector<QPair<long,long>> FeEditor::selections() const
{
    auto *self=const_cast<FeEditor *>(this);
    QVector<QPair<long,long>> out;
    const int n=selectionCount();
    for(int i=0;i<n;++i) out.append({self->SendScintilla(SB::SCI_GETSELECTIONNCARET,(unsigned long)i),
                                     self->SendScintilla(SB::SCI_GETSELECTIONNANCHOR,(unsigned long)i)});
    return out;
}

void FeEditor::setSavedText(const QString &saved)
{
    savedLines=saved.split(u'\n');
    updateChangeBar();
}

void FeEditor::updateChangeBar()
{
    markerDeleteAll(ChangeModified); markerDeleteAll(ChangeAdded);
    const QStringList now=text().split(u'\n');
    const int n=int(now.size()), m=int(savedLines.size());
    int prefix=0; while(prefix<n && prefix<m && now[prefix]==savedLines[prefix]) ++prefix;
    int suffix=0; while(suffix<n-prefix && suffix<m-prefix && now[n-1-suffix]==savedLines[m-1-suffix]) ++suffix;
    const int changedNow=n-prefix-suffix, changedOld=m-prefix-suffix;
    for(int i=0;i<changedNow;++i) markerAdd(prefix+i,i<changedOld?ChangeModified:ChangeAdded);
    if(changedNow==0 && changedOld>0 && prefix<n) markerAdd(prefix,ChangeModified);   // a deletion
}

void FeEditor::setHints(const QVector<InlayHint> &hints)
{
    // The session refresh sets the hints ten times a second; repaint only on a change.
    if(hints==inlay) return;
    inlay=hints; viewport()->update();
}

void FeEditor::toggleLineComment()
{
    int lineFrom=0,indexFrom=0,lineTo=0,indexTo=0;
    getSelection(&lineFrom,&indexFrom,&lineTo,&indexTo);
    if(lineFrom<0) { lineFrom=lineTo=caretLine(); indexTo=1; }
    if(lineTo>lineFrom && indexTo==0) --lineTo;
    bool all=true; int indent=INT_MAX;
    for(int l=lineFrom;l<=lineTo;++l) {
        const QString t=lineText(l); if(t.trimmed().isEmpty()) continue;
        all=all && t.trimmed().startsWith(u"//");
        indent=qMin(indent,int(leadingSpace(t).size()));
    }
    if(indent==INT_MAX) return;
    beginUndoAction();
    for(int l=lineFrom;l<=lineTo;++l) {
        QString t=lineText(l); if(t.trimmed().isEmpty()) continue;
        if(all) {
            const int at=int(t.indexOf(u"//"));
            t.remove(at,t.mid(at,3)==u"// "?3:2);
        } else t.insert(indent,u"// ");
        replaceLine(l,t);
    }
    endUndoAction();
}

void FeEditor::toggleBlockComment()
{
    if(!hasSelectedText()) {
        const int l=caretLine(); setSelection(l,0,l,int(lineText(l).size()));
    }
    const QString sel=selectedText();
    if(sel.startsWith(u"/*") && sel.endsWith(u"*/") && sel.size()>=4) {
        QString inner=sel.mid(2,sel.size()-4);
        if(inner.startsWith(u' ')) inner.remove(0,1);
        if(inner.endsWith(u' ')) inner.chop(1);
        replaceSelectedText(inner);
    } else replaceSelectedText("/* "+sel+" */");
}

void FeEditor::addNextOccurrence()
{
    const long caret=SendScintilla(SB::SCI_GETCURRENTPOS), anchor=SendScintilla(SB::SCI_GETANCHOR);
    if(caret==anchor && selectionCount()==1) {
        const long b=SendScintilla(SB::SCI_WORDSTARTPOSITION,(unsigned long)caret,1L);
        const long e=SendScintilla(SB::SCI_WORDENDPOSITION,(unsigned long)caret,1L);
        if(e>b) SendScintilla(SB::SCI_SETSELECTION,(unsigned long)e,b);
        return;
    }
    SendScintilla(SB::SCI_TARGETWHOLEDOCUMENT);
    SendScintilla(SB::SCI_SETSEARCHFLAGS,(unsigned long)SB::SCFIND_MATCHCASE);
    SendScintilla(SB::SCI_MULTIPLESELECTADDNEXT);
}

void FeEditor::selectAllOccurrences()
{
    const long caret=SendScintilla(SB::SCI_GETCURRENTPOS), anchor=SendScintilla(SB::SCI_GETANCHOR);
    if(caret==anchor) addNextOccurrence();
    SendScintilla(SB::SCI_TARGETWHOLEDOCUMENT);
    SendScintilla(SB::SCI_SETSEARCHFLAGS,(unsigned long)SB::SCFIND_MATCHCASE);
    SendScintilla(SB::SCI_MULTIPLESELECTADDEACH);
}

void FeEditor::addCaretVertical(int direction)
{
    const long main=SendScintilla(SB::SCI_GETMAINSELECTION);
    const long caret=SendScintilla(SB::SCI_GETSELECTIONNCARET,(unsigned long)main);
    int line=0,index=0; lineIndexFromPosition(int(caret),&line,&index);
    const int target=line+direction;
    if(target<0 || target>=lines()) return;
    const int column=qMin(index,int(lineText(target).size()));
    const long pos=positionFromLineIndex(target,column);
    SendScintilla(SB::SCI_ADDSELECTION,(unsigned long)pos,pos);
    SendScintilla(SB::SCI_SETMAINSELECTION,(unsigned long)(selectionCount()-1));
}

void FeEditor::foldAtCaret(bool fold)
{
    int line=caretLine();
    if(!(SendScintilla(SB::SCI_GETFOLDLEVEL,long(line))&SB::SC_FOLDLEVELHEADERFLAG))
        line=int(SendScintilla(SB::SCI_GETFOLDPARENT,long(line)));
    if(line>=0) SendScintilla(SB::SCI_FOLDLINE,(unsigned long)line,fold?0L:1L);
}

void FeEditor::foldAllSections(bool fold)
{
    SendScintilla(SB::SCI_FOLDALL,(unsigned long)(fold?0:1));
}

bool FeEditor::newlineIndent()
{
    if(selectionCount()!=1) return false;
    int line=0,index=0; getCursorPosition(&line,&index);
    const QString full=lineText(line), before=full.left(index), after=full.mid(index);
    const QString indent=leadingSpace(full);
    QString code=before; const int comment=int(code.indexOf(u"//")); if(comment>=0) code.truncate(comment);
    const bool brace=code.trimmed().endsWith(u'{');
    const auto lexed=lexerObject->lexedLine(line);
    const bool block=opensBlockHeader(lexed,full,lexerObject->stateBefore(line).region) && after.trimmed().isEmpty();
    const QString deeper=indent+((brace||block)?QStringLiteral("    "):QString());
    beginUndoAction();
    if(brace && after.trimmed().startsWith(u'}')) {
        replaceSelectedText("\n"+deeper+"\n"+indent);
        setCursorPosition(line+1,int(deeper.size()));
    } else replaceSelectedText("\n"+deeper);
    endUndoAction();
    return true;
}

bool FeEditor::autoPair(QKeyEvent *e)
{
    if(selectionCount()!=1 || e->text().size()!=1) return false;
    const QChar c=e->text()[0];
    int line=0,index=0; getCursorPosition(&line,&index);
    const QString full=lineText(line);
    const QChar next=index<full.size()?full[index]:QChar(), prev=index>0?full[index-1]:QChar();
    // Type over a closer that auto-close inserted.
    if((c==u')' || c==u']' || c==u'}' || c==u'"') && next==c && !hasSelectedText()) {
        setCursorPosition(line,index+1); return true;
    }
    const QChar closer=closerFor(c);
    if(!closer.isNull()) {
        if(hasSelectedText()) { replaceSelectedText(QString(c)+selectedText()+closer); return true; }
        const bool roomy=next.isNull() || next.isSpace() || next==u')' || next==u']' || next==u'}' || next==u';' || next==u',';
        if(c==u'"' && (prev.isLetterOrNumber() || prev==u'"')) return false;
        if(!roomy) return false;
        replaceSelectedText(QString(c)+closer); setCursorPosition(line,index+1); return true;
    }
    if(c==u'*' && prev==u'/' && (next.isNull() || next.isSpace()) && !hasSelectedText()) {
        replaceSelectedText(QStringLiteral("*  */")); setCursorPosition(line,index+2); return true;
    }
    return false;
}

// Task 28: the marker column says what a breakpoint marker means. Tool
// tips arrive at the viewport, which also holds the margins.
bool FeEditor::viewportEvent(QEvent *e)
{
    if(e->type()==QEvent::ToolTip) {
        const auto *h=static_cast<QHelpEvent *>(e);
        const int left=marginWidth(MarginChange), right=left+marginWidth(MarginSymbol);
        if(h->pos().x()>=left && h->pos().x()<right) {
            const int height=qMax(1,int(SendScintilla(SB::SCI_TEXTHEIGHT,0UL)));
            const long visible=SendScintilla(SB::SCI_GETFIRSTVISIBLELINE)+h->pos().y()/height;
            const int line=int(SendScintilla(SB::SCI_DOCLINEFROMVISIBLE,(unsigned long)visible));
            const QString tip=markerTips.value(line);
            if(!tip.isEmpty()) { QToolTip::showText(h->globalPos(),tip,this); return true; }
        }
    }
    return QsciScintilla::viewportEvent(e);
}

bool FeEditor::event(QEvent *e)
{
    if(e->type()==QEvent::ShortcutOverride) {
        const auto *k=static_cast<QKeyEvent *>(e);
        const auto m=k->modifiers()&(Qt::ControlModifier|Qt::ShiftModifier|Qt::AltModifier);
        const int key=k->key();
        const Qt::KeyboardModifiers C=Qt::ControlModifier, S=Qt::ShiftModifier, A=Qt::AltModifier, CS=C|S;
        const bool owned=
            (m==C && (key==Qt::Key_P || key==Qt::Key_T || key==Qt::Key_G || key==Qt::Key_F || key==Qt::Key_H ||
                      key==Qt::Key_F2 || key==Qt::Key_Space || key==Qt::Key_Slash || key==Qt::Key_D)) ||
            (m==CS && (key==Qt::Key_O || key==Qt::Key_F || key==Qt::Key_H || key==Qt::Key_L || key==Qt::Key_Space)) ||
            (m==A && (key==Qt::Key_Left || key==Qt::Key_Right || key==Qt::Key_F12)) ||
            ((m==Qt::NoModifier || m==S) && (key==Qt::Key_F12 || key==Qt::Key_F3)) ||
            (m==Qt::NoModifier && (key==Qt::Key_F1 || key==Qt::Key_F2 || key==Qt::Key_F5 || key==Qt::Key_F9)) ||
            // Task 27: F5 Apply is the Explore Run key elsewhere; Ctrl+F5 and Ctrl+Enter run.
            (m==C && (key==Qt::Key_F5 || key==Qt::Key_Return || key==Qt::Key_Enter));
        if(owned) { e->accept(); return true; }
    }
    return QsciScintilla::event(e);
}

void FeEditor::keyPressEvent(QKeyEvent *e)
{
    const auto mods=e->modifiers()&(Qt::ControlModifier|Qt::ShiftModifier|Qt::AltModifier);
    const int key=e->key();
    // The second key of a Ctrl+K chord comes before the workspace keys:
    // Ctrl+K Ctrl+F formats the selection, it does not open Find. A bare
    // modifier press (Ctrl pressed again) keeps the chord open.
    const bool modifierOnly=key==Qt::Key_Control || key==Qt::Key_Shift || key==Qt::Key_Alt || key==Qt::Key_Meta;
    if(chordK && !modifierOnly) {
        chordK=false;
        if(mods==Qt::ControlModifier && key==Qt::Key_0) { foldAllSections(true); return; }
        if(mods==Qt::ControlModifier && key==Qt::Key_J) { foldAllSections(false); return; }
        if(mods==Qt::ControlModifier && key==Qt::Key_F) { if(formatRequested) formatRequested(true); return; }   // Task 25
    }
    if(keyFilter && keyFilter(e)) return;
    // D-242 Task 7: the math field types first, only while it is shown over its span.
    if(field && field->isOpen() && field->isVisible() && field->handleKey(e)) return;
    if(snippetActive()) {
        if(key==Qt::Key_Tab && mods==Qt::NoModifier) { nextStop(1); return; }
        if(key==Qt::Key_Backtab || (key==Qt::Key_Tab && mods==Qt::ShiftModifier)) { nextStop(-1); return; }
        if(key==Qt::Key_Escape) { endSnippet(); return; }
    }
    if(mods==Qt::ControlModifier && key==Qt::Key_K) { chordK=true; return; }
    if(mods==Qt::ControlModifier && key==Qt::Key_Slash) { toggleLineComment(); return; }
    if(mods==(Qt::ShiftModifier|Qt::AltModifier) && key==Qt::Key_A) { toggleBlockComment(); return; }
    if(mods==Qt::ControlModifier && key==Qt::Key_D) { addNextOccurrence(); return; }
    if(mods==(Qt::ControlModifier|Qt::ShiftModifier) && key==Qt::Key_L) { selectAllOccurrences(); return; }
    if(mods==(Qt::ControlModifier|Qt::AltModifier) && (key==Qt::Key_Up || key==Qt::Key_Down)) {
        addCaretVertical(key==Qt::Key_Up?-1:1); return;
    }
    if(mods==(Qt::ControlModifier|Qt::ShiftModifier) && (key==Qt::Key_Backslash || key==Qt::Key_Bar)) {
        moveToMatchingBrace(); return;
    }
    if(mods==(Qt::ControlModifier|Qt::ShiftModifier) && (key==Qt::Key_BracketLeft || key==Qt::Key_BraceLeft)) {
        foldAtCaret(true); return;
    }
    if(mods==(Qt::ControlModifier|Qt::ShiftModifier) && (key==Qt::Key_BracketRight || key==Qt::Key_BraceRight)) {
        foldAtCaret(false); return;
    }
    if(mods==Qt::ControlModifier && (key==Qt::Key_L || key==Qt::Key_T)) return;   // QScintilla line cut/transpose
    if(key==Qt::Key_Escape && selectionCount()>1) {
        const long main=SendScintilla(SB::SCI_GETMAINSELECTION);
        const long caret=SendScintilla(SB::SCI_GETSELECTIONNCARET,(unsigned long)main);
        SendScintilla(SB::SCI_SETSELECTION,(unsigned long)caret,caret);
        return;
    }
    if(mods==Qt::NoModifier && (key==Qt::Key_Return || key==Qt::Key_Enter) && newlineIndent()) return;
    if(mods==Qt::NoModifier && key==Qt::Key_Backspace && selectionCount()==1 && !hasSelectedText()) {
        int line=0,index=0; getCursorPosition(&line,&index);
        const QString full=lineText(line);
        if(index>0 && index<full.size() && !closerFor(full[index-1]).isNull() && closerFor(full[index-1])==full[index]) {
            beginUndoAction(); setSelection(line,index-1,line,index+1); removeSelectedText(); endUndoAction();
            return;
        }
    }
    if(e->text()==u"}" && selectionCount()==1 && !hasSelectedText()) {
        int line=0,index=0; getCursorPosition(&line,&index);
        const QString before=lineText(line).left(index);
        if(before.trimmed().isEmpty() && before.endsWith(QStringLiteral("    "))) {
            beginUndoAction(); setSelection(line,index-4,line,index); replaceSelectedText(QStringLiteral("}")); endUndoAction();
            return;
        }
    }
    if(autoPair(e)) return;
    QsciScintilla::keyPressEvent(e);
}

void FeEditor::mousePressEvent(QMouseEvent *e)
{
    const QPoint at=e->position().toPoint();
    // D-242 Preview: a click on a rendered piece puts the caret at the source
    // column under it, which turns that line raw (the next paint skips it).
    // Edit (Task 7): a click on a rendered span opens the field at the caret
    // stop under it, through the layout's hit test, not Scintilla's.
    if(math!=MathMode::Off && e->button()==Qt::LeftButton && e->modifiers()==Qt::NoModifier) {
        for(const auto &h:mathHits) {
            if(!h.rect.contains(e->position())) continue;
            int column=h.column;
            const auto it=mathLines.constFind(h.line);
            if(it==mathLines.constEnd()) break;
            if(math==MathMode::Edit && h.span>=0 && field && selectionCount()==1 && !hasSelectedText()) {
                const MathLayout &l=it->layouts[h.span]; const MathTree &t=it->trees[h.span];
                const int k=l.stopAt(e->position()-h.origin);
                const MathCaret c=k>=0 ? MathCaret{mathPath(t,l.stops[k].node),l.stops[k].offset} : caretFromColumn(t,0);
                fieldSuppressLine=-1; fieldSkipLine=-1;
                field->close();
                field->open(h.line,it->spans[h.span].begin,it->spans[h.span].end,t,c);
                setFocus(Qt::MouseFocusReason);
                e->accept();
                return;
            }
            if(h.span>=0) {
                const int c=it->layouts[h.span].sourceColumnAt(e->position()-h.origin,it->trees[h.span]);
                column=it->spans[h.span].begin+qMax(0,c);
            } else {
                const QFontMetricsF fm(h.font);
                qreal x=h.rect.left();
                for(int i=0;i<h.text.size();++i) {
                    const qreal w=h.text[i]==u'\t'?fm.horizontalAdvance(QString(tabWidth(),u' ')):fm.horizontalAdvance(h.text[i]);
                    if(e->position().x()<x+w/2) break;
                    x+=w; ++column;
                }
            }
            SendScintilla(SB::SCI_GOTOPOS,(unsigned long)bytePos(h.line,qBound(0,column,int(it->text.size()))));
            setFocus(Qt::MouseFocusReason);
            viewport()->update();
            e->accept();
            return;
        }
    }
    if(e->button()==Qt::LeftButton && (e->modifiers()&Qt::ControlModifier) && !(e->modifiers()&Qt::AltModifier)) {
        const long pos=SendScintilla(SB::SCI_POSITIONFROMPOINTCLOSE,(unsigned long)at.x(),long(at.y()));
        if(pos>=0 && definitionRequested) {
            int line=0,index=0; lineIndexFromPosition(int(pos),&line,&index);
            setCursorPosition(line,index); definitionRequested(line,index); return;
        }
    }
    altClick=e->button()==Qt::LeftButton && (e->modifiers()&Qt::AltModifier) && !(e->modifiers()&Qt::ControlModifier);
    if(altClick) { altPress=at; altSnapshot=selections(); }
    QsciScintilla::mousePressEvent(e);
}

void FeEditor::mouseReleaseEvent(QMouseEvent *e)
{
    QsciScintilla::mouseReleaseEvent(e);
    if(!altClick) return;
    altClick=false;
    const QPoint at=e->position().toPoint();
    if((at-altPress).manhattanLength()>3) return;      // a drag: keep the rectangular selection
    const long pos=SendScintilla(SB::SCI_POSITIONFROMPOINT,(unsigned long)at.x(),long(at.y()));
    if(altSnapshot.isEmpty()) return;
    SendScintilla(SB::SCI_SETSELECTION,(unsigned long)altSnapshot[0].first,altSnapshot[0].second);
    for(int i=1;i<altSnapshot.size();++i)
        SendScintilla(SB::SCI_ADDSELECTION,(unsigned long)altSnapshot[i].first,altSnapshot[i].second);
    SendScintilla(SB::SCI_ADDSELECTION,(unsigned long)pos,pos);
}

std::function<void(FeEditor *,QMenu *,const QPoint &)> FeEditor::contextMenuHook;

// D-242 Task 8: QScintilla's menu (qsciscintilla.cpp contextMenuEvent) plus
// "Copy as LaTeX" in Preview and Edit when the menu is for a span: the open
// field, a rendered span under the pointer (the caret stays, so the line stays
// rendered) or the caret in a raw span. It copies MathTree::latex() only.
void FeEditor::contextMenuEvent(QContextMenuEvent *e)
{
    const QPoint at=e->pos();
    QString latex; bool onSpan=false;
    if(math!=MathMode::Off) {
        if(field && field->isOpen() && field->isVisible() && field->geometry().contains(at)) {
            latex=MathTree::parse(QStringView(lineText(field->line())).mid(field->spanBegin(),field->spanEnd()-field->spanBegin())).latex();
            onSpan=true;
        } else {
            for(const auto &h:mathHits) {
                if(h.span<0 || !h.rect.contains(at)) continue;
                const auto it=mathLines.constFind(h.line);
                if(it!=mathLines.constEnd() && h.span<it->trees.size()) { latex=it->trees[h.span].latex(); onSpan=true; }
                break;
            }
        }
    }
    if(!onSpan && !contextMenuNeeded(at.x(),at.y())) return;
    if(!onSpan && math!=MathMode::Off && selectionCount()==1) {
        MathSpan span; MathTree tree;
        if(mathSpanAt(caretLine(),caretColumn(),&span,&tree)) latex=tree.latex();
    }
    QMenu *menu=createStandardContextMenu();
    if(!menu) return;
    if(!latex.isEmpty()) {
        menu->addSeparator();
        menu->addAction(QStringLiteral("Copy as LaTeX"),menu,[latex] { QGuiApplication::clipboard()->setText(latex); });
    }
    if(contextMenuHook) contextMenuHook(this,menu,at);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->popup(e->globalPos());
}

void FeEditor::paintEvent(QPaintEvent *e)
{
    QsciScintilla::paintEvent(e);
    QHash<int,qreal> tails;
    if(math!=MathMode::Off) { QPainter overlay(viewport()); tails=paintMath(overlay); }
    else mathHits.clear();
    if(inlay.isEmpty()) return;
    const auto &p=syntaxPalette(scheme);
    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing);
    QFont font=QApplication::font(); font.setPointSizeF(qMax(7.5,font.pointSizeF()-0.5));
    painter.setFont(font);
    const QFontMetrics fm(font);
    const long first=SendScintilla(SB::SCI_GETFIRSTVISIBLELINE), shown=SendScintilla(SB::SCI_LINESONSCREEN);
    const int height=int(SendScintilla(SB::SCI_TEXTHEIGHT,0UL));
    for(const auto &h:inlay) {
        if(h.line<0 || h.line>=lines() || !SendScintilla(SB::SCI_GETLINEVISIBLE,long(h.line))) continue;
        // A fold summary shows only while its section is folded (legend 7).
        if(h.kind==InlayHint::Kind::Fold && SendScintilla(SB::SCI_GETFOLDEXPANDED,long(h.line))) continue;
        const long display=SendScintilla(SB::SCI_VISIBLEFROMDOCLINE,long(h.line));
        if(display<first || display>first+shown) continue;
        const long end=SendScintilla(SB::SCI_GETLINEENDPOSITION,long(h.line));
        // A rendered line's hint follows its painted tail (D-242).
        const auto tail=tails.constFind(h.line);
        const int x=(tail!=tails.constEnd()?int(std::ceil(*tail)):int(SendScintilla(SB::SCI_POINTXFROMPOSITION,0UL,end)))+10;
        const int y=int(SendScintilla(SB::SCI_POINTYFROMPOSITION,0UL,end));
        // A chip with its own rim, so it never blends into the current-line band.
        const bool live=h.kind==InlayHint::Kind::Live, error=h.kind==InlayHint::Kind::Error;
        const QColor fg=live?p.liveHintText:error?p.errorHintText:p.hintText;
        const QColor bg=live?p.liveHintBackground:error?p.errorHintBackground:p.hintBackground;
        const QColor rim=live?p.liveHintBorder:error?p.errorHintBorder:p.hintBorder;
        const QRectF box(x+0.5,y+1.5,fm.horizontalAdvance(h.text)+10,height-3);
        QPainterPath path; path.addRoundedRect(box,3,3);
        painter.fillPath(path,bg);
        painter.setPen(QPen(rim,1)); painter.drawPath(path);
        painter.setPen(fg); painter.drawText(box,Qt::AlignCenter,h.text);
    }
}

void FeEditor::setMathMode(MathMode mode)
{
    if(mode==math) return;
    math=mode;
    if(field && mode!=MathMode::Edit) field->close();
    if(!field && mode==MathMode::Edit) field=new MathField(this);
    if(mode==MathMode::Off) {
        // Off leaves no overlay and no reserved line behind.
        mathTimer.stop(); mathLines.clear(); mathHits.clear(); mathLineCount=0;
        SendScintilla(SB::SCI_ANNOTATIONCLEARALL);
    } else {
        SendScintilla(SB::SCI_ANNOTATIONSETVISIBLE,(unsigned long)SB::ANNOTATION_STANDARD);
        refreshMath();
    }
    viewport()->update();
    queueMathSync();
}

void FeEditor::refreshMathDocument()
{
    if(field) field->close();
    mathLines.clear(); mathHits.clear(); mathLineCount=0;
    if(math!=MathMode::Off) refreshMath();
    viewport()->update();
    queueMathSync();
}

void FeEditor::queueMathSync()
{
    if(mathSyncQueued || math!=MathMode::Edit) return;
    mathSyncQueued=true;
    // The context object drops the call if the editor is deleted first.
    QTimer::singleShot(0,this,[this] { mathSyncQueued=false; syncMathField(); });
}

// Task 7: the field opens when the caret is inside a span (its edges
// included), unless Esc closed it on this line or the field was just left
// at this column; a caret leaving the span closes it.
void FeEditor::syncMathField()
{
    if(math!=MathMode::Edit || !field || fieldBusy) return;
    const int line=caretLine(), column=caretColumn();
    if(fieldSuppressLine>=0 && line!=fieldSuppressLine) fieldSuppressLine=-1;
    if(fieldSkipLine>=0 && (line!=fieldSkipLine || column!=fieldSkipColumn)) fieldSkipLine=-1;
    if(field->isOpen()) {
        if(line==field->line() && column>=field->spanBegin() && column<=field->spanEnd()) {
            field->caretMovedTo(column-field->spanBegin());
            return;
        }
        field->close();
    }
    if(fieldSuppressLine==line || fieldSkipLine==line || selectionCount()!=1 || hasSelectedText()) return;
    MathSpan span; MathTree tree;
    if(!mathSpanAt(line,column,&span,&tree)) return;
    // The line's layout must be cached now, or paintMath could not place the field.
    const auto cached=mathLines.constFind(line);
    if(cached==mathLines.constEnd() || cached->text!=lineText(line)) refreshMath();
    field->open(line,span.begin,span.end,tree,caretFromColumn(tree,column-span.begin));
}

bool FeEditor::mathSpanAt(int line,int column,MathSpan *span,MathTree *tree)
{
    if(line<0 || line>=lines()) return false;
    SendScintilla(SB::SCI_COLOURISE,0UL,long(SendScintilla(SB::SCI_GETLINEENDPOSITION,long(line))));
    const QString text=lineText(line);
    for(const MathSpan &s:mathSpans(text,lexerObject->lexedLine(line),lexerObject->stateBefore(line),line)) {
        if(column<s.begin || column>s.end) continue;
        MathTree t=MathTree::parse(QStringView(text).mid(s.begin,s.end-s.begin));
        if(!t.ok()) continue;
        *span=s; *tree=t;
        return true;
    }
    return false;
}

int FeEditor::caretColumn() const
{
    auto *self=const_cast<FeEditor *>(this);
    const long pos=self->SendScintilla(SB::SCI_GETCURRENTPOS);
    const int line=int(self->SendScintilla(SB::SCI_LINEFROMPOSITION,(unsigned long)pos));
    const long start=self->SendScintilla(SB::SCI_POSITIONFROMLINE,long(line));
    return int(QString::fromUtf8(lineText(line).toUtf8().left(int(pos-start))).size());
}

void FeEditor::setCaretColumn(int line,int column)
{
    const bool was=fieldBusy;
    fieldBusy=true;
    SendScintilla(SB::SCI_GOTOPOS,(unsigned long)bytePos(line,qBound(0,column,int(lineText(line).size()))));
    fieldBusy=was;
}

qsizetype FeEditor::lineOffset(int line) const
{
    const long start=const_cast<FeEditor *>(this)->SendScintilla(SB::SCI_POSITIONFROMLINE,long(line));
    return text(0,int(start)).size();
}

// D-242: spans, trees and layouts of every line, reusing a cached line while
// its text and start state are unchanged. A layout taller than the text line
// reserves blank annotation lines in the editor background; they are set only
// when the count changes, and never while painting.
void FeEditor::refreshMath()
{
    if(math==MathMode::Off) return;
    SendScintilla(SB::SCI_COLOURISE,0UL,-1L);       // line states for the whole document
    const QFont base=lexerObject->font(int(Style::Default));
    const qreal textHeight=qreal(SendScintilla(SB::SCI_TEXTHEIGHT,0UL));
    const qreal textAscent=QFontMetricsF(base).ascent();
    const int n=lines();
    if(n!=mathLineCount) { mathLines.clear(); mathLineCount=n; }
    for(int line=0;line<n;++line) {
        const QString text=lineText(line);
        const LineState begin=lexerObject->stateBefore(line);
        auto it=mathLines.find(line);
        if(it==mathLines.end() || it->text!=text || !(it->begin==begin)) {
            LineMath m; m.text=text; m.begin=begin;
            m.ascent=textAscent; m.descent=textHeight-textAscent;
            for(const MathSpan &s:mathSpans(text,lexerObject->lexedLine(line),begin,line)) {
                MathTree tree=MathTree::parse(QStringView(text).mid(s.begin,s.end-s.begin));
                if(!tree.ok()) continue;
                MathLayout layout=MathLayout::build(tree,base);
                m.ascent=qMax(m.ascent,layout.ascent); m.descent=qMax(m.descent,layout.descent);
                m.spans.append(s); m.trees.append(std::move(tree)); m.layouts.append(std::move(layout));
            }
            const qreal over=m.ascent+m.descent-textHeight;
            m.reserve=over>0.5?int(std::ceil((over-0.5)/textHeight)):0;
            it=mathLines.insert(line,m);
        }
        const int want=it->reserve;
        if(int(SendScintilla(SB::SCI_ANNOTATIONGETLINES,(unsigned long)line))==want) continue;
        if(want==0) SendScintilla(SB::SCI_ANNOTATIONSETTEXT,uintptr_t(line),static_cast<const char *>(nullptr));
        else {
            QByteArray blank(" ");
            for(int k=1;k<want;++k) blank+="\n ";
            SendScintilla(SB::SCI_ANNOTATIONSETTEXT,uintptr_t(line),blank.constData());
            SendScintilla(SB::SCI_ANNOTATIONSETSTYLE,(unsigned long)line,long(Style::Default));
        }
    }
    viewport()->update();
}

// Paints every visible rendered line but the caret line: the line background
// from the first span to the right edge, each span's layout, and the text
// between and after the spans in its own style colours, on one baseline.
QHash<int,qreal> FeEditor::paintMath(QPainter &painter)
{
    QHash<int,qreal> tails;
    mathHits.clear();
    if(mathLines.isEmpty()) return tails;
    const auto &p=syntaxPalette(scheme);
    painter.setRenderHint(QPainter::Antialiasing); painter.setRenderHint(QPainter::TextAntialiasing);
    long left=SendScintilla(SB::SCI_GETMARGINLEFT);
    for(unsigned long m=0;m<5;++m) left+=SendScintilla(SB::SCI_GETMARGINWIDTHN,m);
    painter.setClipRect(QRectF(left,0,viewport()->width()-left,viewport()->height()));
    const long first=SendScintilla(SB::SCI_GETFIRSTVISIBLELINE), shown=SendScintilla(SB::SCI_LINESONSCREEN);
    const qreal height=qreal(SendScintilla(SB::SCI_TEXTHEIGHT,0UL));
    const qreal right=viewport()->width();
    const int caret=caretLine();
    const auto sel=selections();
    // Edit mode: the field's line is painted too, with the field over its span.
    const int fieldAt=field && field->isOpen() ? field->line() : -1;
    bool placed=false;
    for(auto it=mathLines.constBegin();it!=mathLines.constEnd();++it) {
        const int line=it.key(); const LineMath &m=it.value();
        if(m.spans.isEmpty() || (line==caret && line!=fieldAt) || line>=lines() || !SendScintilla(SB::SCI_GETLINEVISIBLE,long(line))) continue;
        const long display=SendScintilla(SB::SCI_VISIBLEFROMDOCLINE,long(line));
        if(display<first || display>first+shown || lineText(line)!=m.text) continue;
        const long start=SendScintilla(SB::SCI_POSITIONFROMLINE,long(line));
        QVector<long> at(m.text.size()+1,start);    // byte position of each UTF-16 column
        for(int c=0;c<m.text.size();++c) {
            const QChar q=m.text[c];      // UTF-8 length; a surrogate pair counts 4 at its first half
            at[c+1]=at[c]+(q.unicode()<0x80?1:q.unicode()<0x800?2:q.isHighSurrogate()?4:q.isLowSurrogate()?0:3);
        }
        const qreal x0=qreal(SendScintilla(SB::SCI_POINTXFROMPOSITION,0UL,at[m.spans[0].begin]));
        const qreal y=qreal(SendScintilla(SB::SCI_POINTYFROMPOSITION,0UL,start));
        // The line's background: the selection colour when a selection touches the painted part.
        QColor background=line==caret ? p.currentLine : p.background;
        for(const auto &s:sel) {
            const long a=qMin(s.first,s.second), b=qMax(s.first,s.second);
            if(b>a && a<at.last() && b>at[m.spans[0].begin]) { background=p.selection; break; }
        }
        painter.fillRect(QRectF(x0,y,right-x0,height*(1+m.reserve)),background);
        const qreal baseline=y+m.ascent;
        qreal x=x0;
        auto drawText=[&](int from,int to) {
            int c=from;
            while(c<to) {
                const int style=int(SendScintilla(SB::SCI_GETSTYLEAT,(unsigned long)at[c]));
                int e=c+1;
                while(e<to && int(SendScintilla(SB::SCI_GETSTYLEAT,(unsigned long)at[e]))==style) ++e;
                const QString run=m.text.mid(c,e-c);
                QString visible=run; visible.replace(u'\t',QString(tabWidth(),u' '));
                const QFont font=lexerObject->font(style);
                const qreal w=QFontMetricsF(font).horizontalAdvance(visible);
                painter.setFont(font); painter.setPen(lexerObject->color(style));
                painter.drawText(QPointF(x,baseline),visible);
                mathHits.append({line,-1,c,QRectF(x,y,w,height*(1+m.reserve)),QPointF(x,baseline),run,font});
                x+=w; c=e;
            }
        };
        int column=m.spans[0].begin;
        for(int i=0;i<m.spans.size();++i) {
            const MathSpan &s=m.spans[i]; const MathLayout &l=m.layouts[i];
            drawText(column,s.begin);
            if(line==fieldAt && s.begin==field->spanBegin()) {
                field->place(QPointF(x,baseline),y,y+qMax(height*(1+m.reserve),m.ascent+l.descent));
                placed=true;
                x+=field->fieldWidth(); column=s.end;
                continue;
            }
            const QPointF origin(x,baseline);
            l.paint(painter,origin,p.mathInk,p.mathFaint);
            mathHits.append({line,i,s.begin,QRectF(x,y,l.width,qMax(height*(1+m.reserve),m.ascent+l.descent)),origin,{},{}});
            x+=l.width; column=s.end;
        }
        drawText(column,int(m.text.size()));
        tails.insert(line,x);
    }
    if(fieldAt>=0 && !placed) field->hide();     // its line is scrolled away or not rendered yet
    return tails;
}


// Task 14: one replacement per caret, the word around each caret as the main
// caret's [caret-before, caret+after), applied from the end as one undo step.
void FeEditor::replaceAtCarets(int before,int after,const QString &text)
{
    const QByteArray bytes=text.toUtf8();
    QVector<QPair<long,long>> edits;
    const long n=SendScintilla(SB::SCI_GETSELECTIONS);
    for(long i=0;i<n;++i) {
        const long caret=SendScintilla(SB::SCI_GETSELECTIONNCARET,(unsigned long)i);
        long b=caret, e=caret;
        for(int k=0;k<before;++k) b=SendScintilla(SB::SCI_POSITIONBEFORE,(unsigned long)b);
        for(int k=0;k<after;++k) e=SendScintilla(SB::SCI_POSITIONAFTER,(unsigned long)e);
        edits.append({b,e});
    }
    std::sort(edits.begin(),edits.end());
    for(int i=int(edits.size())-1;i>0;--i) if(edits[i].first<edits[i-1].second) edits.removeAt(i);
    beginUndoAction();
    for(int i=int(edits.size())-1;i>=0;--i) {
        SendScintilla(SB::SCI_SETTARGETSTART,edits[i].first); SendScintilla(SB::SCI_SETTARGETEND,edits[i].second);
        SendScintilla(SB::SCI_REPLACETARGET,uintptr_t(bytes.size()),bytes.constData());
    }
    endUndoAction();
    long shift=0; bool first=true;
    for(const auto &e:edits) {
        const long caret=e.first+shift+bytes.size();
        shift+=bytes.size()-(e.second-e.first);
        if(first) SendScintilla(SB::SCI_SETSELECTION,(unsigned long)caret,caret);
        else SendScintilla(SB::SCI_ADDSELECTION,(unsigned long)caret,caret);
        first=false;
    }
}

void FeEditor::insertSnippet(const Expansion &e,int line,int beginColumn,int endColumn)
{
    endSnippet();
    const long b=bytePos(line,beginColumn), end=bytePos(line,endColumn);
    // New lines take the newline of the line they are typed on (IDE-8 keeps
    // each line's own newline; a snippet never mixes them in).
    const QString own=text(line);
    const QString eol=own.endsWith(QStringLiteral("\r\n"))?QStringLiteral("\r\n"):own.endsWith(u'\n')?QStringLiteral("\n"):
                      eolMode()==EolWindows?QStringLiteral("\r\n"):QStringLiteral("\n");
    auto native=[&](const QString &t) { QString n=t; if(eol!=u"\n") n.replace(u'\n',eol); return n; };
    const QByteArray bytes=native(e.text).toUtf8();
    beginUndoAction();
    SendScintilla(SB::SCI_SETTARGETSTART,b); SendScintilla(SB::SCI_SETTARGETEND,end);
    SendScintilla(SB::SCI_REPLACETARGET,uintptr_t(bytes.size()),bytes.constData());
    endUndoAction();
    auto at=[&](int offset) { return b+long(native(e.text.left(offset)).toUtf8().size()); };
    for(const auto &s:e.stops) live.append({at(s.begin),at(s.end),s.number,s.repetition,s.mirror});
    walk=walkOrder(e); walkAt=-1;
    nextStop(1);
}

void FeEditor::endSnippet()
{
    live.clear(); walk.clear(); walkAt=-1;
    SendScintilla(SB::SCI_SETINDICATORCURRENT,20UL);
    SendScintilla(SB::SCI_INDICATORCLEARRANGE,0UL,long(length()));
}

void FeEditor::nextStop(int direction)
{
    if(live.isEmpty() || walk.isEmpty()) return;
    walkAt=qBound(0,walkAt+direction,int(walk.size())-1);
    const auto s=live[walk[walkAt]];
    SendScintilla(SB::SCI_SETSELECTION,(unsigned long)s.end,s.begin);
    SendScintilla(SB::SCI_SCROLLCARET);
    if(s.number==0) endSnippet();
    else paintStops();
}

QString FeEditor::currentStopText() const
{
    if(walkAt<0 || walkAt>=walk.size()) return {};
    const auto &s=live[walk[walkAt]];
    return QString::fromUtf8(bytes(int(s.begin),int(s.end)).left(int(s.end-s.begin)));
}

// Stops follow the text: an insertion inside (or at the edges of) the stop
// being typed widens it; any other stop shifts when the text lands before it.
void FeEditor::trackModification(int position,int type,int length)
{
    const bool insert=type & SB::SC_MOD_INSERTTEXT, remove=type & SB::SC_MOD_DELETETEXT;
    // Task 7: a change the field did not make closes it; the caret reopens it on the new text.
    if(field && field->isOpen() && !fieldBusy && (insert || remove) && length>0) field->close();
    // D-242: drop the math cache of the touched lines; a change in the line
    // count renumbers every later line, so the whole cache goes.
    if(math!=MathMode::Off && (insert || remove) && length>0) {
        if(lines()!=mathLineCount) mathLines.clear();
        else {
            const int a=int(SendScintilla(SB::SCI_LINEFROMPOSITION,(unsigned long)position));
            const int b=int(SendScintilla(SB::SCI_LINEFROMPOSITION,(unsigned long)(insert?position+length:position)));
            for(int l=a;l<=b;++l) mathLines.remove(l);
        }
        mathTimer.start();
    }
    if(live.isEmpty() || length<=0) return;
    if(!insert && !remove) return;
    const int active=walkAt>=0 && walkAt<walk.size()?walk[walkAt]:-1;
    for(int i=0;i<live.size();++i) {
        auto &s=live[i];
        const bool typed=mirroring?i==mirrorTarget:i==active;
        if(insert) {
            if(typed && position>=s.begin && position<=s.end) s.end+=length;
            else if(position<=s.begin) { s.begin+=length; s.end+=length; }
            else if(position<s.end) s.end+=length;
        } else {
            auto map=[&](long x) { return x<=position?x:(x>=position+length?x-length:long(position)); };
            s.begin=map(s.begin); s.end=map(s.end);
        }
    }
    if(!mirroring && active>=0) QTimer::singleShot(0,this,[this] { syncMirrors(); paintStops(); });
}

void FeEditor::syncMirrors()
{
    if(walkAt<0 || walkAt>=walk.size()) return;
    const auto o=live[walk[walkAt]];
    const QByteArray text=bytes(int(o.begin),int(o.end)).left(int(o.end-o.begin));
    QVector<int> mirrors;
    for(int i=0;i<live.size();++i)
        if(live[i].mirror && live[i].number==o.number && live[i].repetition==o.repetition) mirrors.append(i);
    std::sort(mirrors.begin(),mirrors.end(),[this](int a,int b) { return live[a].begin>live[b].begin; });
    for(int i:mirrors) {
        const auto m=live[i];
        if(bytes(int(m.begin),int(m.end)).left(int(m.end-m.begin))==text) continue;
        mirroring=true; mirrorTarget=i;
        SendScintilla(SB::SCI_SETTARGETSTART,m.begin); SendScintilla(SB::SCI_SETTARGETEND,m.end);
        SendScintilla(SB::SCI_REPLACETARGET,uintptr_t(text.size()),text.constData());
        mirroring=false; mirrorTarget=-1;
    }
}

void FeEditor::paintStops()
{
    SendScintilla(SB::SCI_SETINDICATORCURRENT,20UL);
    SendScintilla(SB::SCI_INDICATORCLEARRANGE,0UL,long(length()));
    for(const auto &s:live) if(s.number!=0 && s.end>s.begin)
        SendScintilla(SB::SCI_INDICATORFILLRANGE,(unsigned long)s.begin,s.end-s.begin);
}

}
