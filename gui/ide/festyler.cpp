// Editor workspace (D-238): see festyler.h.
#include "ide/festyler.h"

#include "refreshprobe.h"

#include <Qsci/qsciscintilla.h>

#include <algorithm>

namespace Ide {
namespace {
constexpr int sectionBit=1<<30;  // the line starts a section (LineState::pack uses bits 0-28)

// UTF-16 column -> UTF-8 byte offset within the line (identity for ASCII).
QVector<int> byteOffsets(const QString &text)
{
    QVector<int> off(text.size()+1); int bytes=0;
    for(int i=0;i<text.size();++i) {
        off[i]=bytes; const char16_t c=text[i].unicode();
        if(c<0x80) bytes+=1; else if(c<0x800) bytes+=2;
        else if(QChar::isHighSurrogate(c)) { bytes+=4; if(i+1<text.size()) { off[++i]=bytes; continue; } }
        else if(QChar::isLowSurrogate(c)) {} else bytes+=3;
    }
    off[text.size()]=bytes;
    return off;
}

QString stripEol(QString text)
{
    while(text.endsWith(u'\n') || text.endsWith(u'\r')) text.chop(1);
    return text;
}

bool isPartLine(const LexedLine &l,const QString &text)
{
    // `formula:`, `energy:`, `e1:`, `x2:`, `scalar_integrand:` ... (declaration block parts)
    int words=0;
    for(const auto &t:l.tokens) {
        if(t.kind==Tok::Space || t.kind==Tok::Comment) continue;
        if(words==0 && (t.kind==Tok::Identifier || t.kind==Tok::Keyword)) { ++words; continue; }
        return words==1 && t.kind==Tok::Operator && text.mid(t.begin,t.length)==u":";
    }
    return false;
}

bool isBlockHeader(const LexedLine &l,const QString &text)
{
    for(const auto &t:l.tokens) {
        if(t.kind==Tok::Space) continue;
        if(t.kind!=Tok::Keyword) return false;
        const auto w=text.mid(t.begin,t.length).toLower();
        return w==u"constraint" || w==u"boundary" || w==u"quantity" || w==u"method_instance";
    }
    return false;
}
}

FeStyler::FeStyler(bool script,QObject *parent) : QsciLexerCustom(parent), script(script), lexer(script) {}

QString FeStyler::description(int style) const
{
    static const char *names[]={"Default","Comment","Number","String","Identifier","Keyword","Section word",
        "Attribute","Command","Math function","Macro","Operator","Bracket","Continuation","Invalid",
        "Element label","Reference","Negative reference","Parameter","Macro use","Procedure"};
    return style>=0 && style<int(Style::Count)?QString::fromLatin1(names[style]):QString();
}

void FeStyler::applyPalette(const SyntaxPalette &p,const QFont &font)
{
    setDefaultFont(font); setDefaultColor(p.text); setDefaultPaper(p.background);
    for(int i=0;i<int(Style::Count);++i) {
        QFont f=font; f.setBold(p.bold[i]); f.setItalic(p.italic[i]);
        setFont(f,i); setColor(p.style[i],i); setPaper(p.background,i);
    }
}

// D-261: the checkpoints belong to one Scintilla document; a view that is
// given another document (the split view) starts again from line 0.
void FeStyler::syncDocument() const
{
    const long now=editor()?long(editor()->SendScintilla(QsciScintillaBase::SCI_GETDOCPOINTER)):0;
    if(now!=document) { document=now; valid=0; ends.clear(); }
}

void FeStyler::textChangedFrom(int line)
{
    syncDocument();
    if(line<valid) { valid=qMax(0,line); ends.resize(valid); }
}

void FeStyler::record(int line,const LexedLine &l) const
{
    const int packed=l.end.pack()|(l.sectionLine?sectionBit:0);
    if(line<valid) ends[line]=packed;
    else if(line==valid) { ends.append(packed); ++valid; }
}

void FeStyler::lexThrough(int line) const
{
    if(!editor()) return;
    line=qMin(line,editor()->lines()-1);
    if(line<valid) return;
    REFRESH_PROBE("FeStyler::lexThrough");
    RefreshProbe::add(valid==0?"FeStyler::lexThrough from line 0":"FeStyler::lexThrough from a checkpoint");
    RefreshProbe::add("FeStyler::lexThrough lines lexed",line+1-valid);
    LineState s=valid>0?LineState::unpack(ends[valid-1]&~sectionBit):lexer.initialState();
    ends.reserve(line+1);
    for(int i=valid;i<=line;++i) {
        const LexedLine l=lexer.lexLine(stripEol(editor()->text(i)),s);
        record(i,l);
        s=l.end;
    }
}

LineState FeStyler::stateBefore(int line) const
{
    if(line<=0 || !editor()) return lexer.initialState();
    syncDocument();
    lexThrough(line-1);
    return LineState::unpack(ends[line-1]&~sectionBit);
}

QVector<int> FeStyler::elementSectionLines() const
{
    QVector<int> out;
    if(!editor()) return out;
    syncDocument();
    lexThrough(editor()->lines()-1);
    for(int line=0;line<valid;++line)
        if((ends[line]&sectionBit) && FeLexer::isElementRegion(LineState::unpack(ends[line]&~sectionBit).region)) out<<line;
    return out;
}

int FeStyler::applySemantic(QHash<int,QVector<SemanticSpan>> spans)
{
    QVector<int> changed;
    for(auto it=semantic.cbegin();it!=semantic.cend();++it) if(spans.value(it.key())!=it.value()) changed<<it.key();
    for(auto it=spans.cbegin();it!=spans.cend();++it) if(!semantic.contains(it.key())) changed<<it.key();
    semantic=std::move(spans);
    auto *ed=editor();
    if(!ed || changed.isEmpty()) return 0;
    std::sort(changed.begin(),changed.end());
    // Lines before the end-styled mark are fully styled; a later line is
    // styled with the new spans when Scintilla first needs it.
    const long endStyled=long(ed->SendScintilla(QsciScintillaBase::SCI_GETENDSTYLED));
    const int styled=int(ed->SendScintilla(QsciScintillaBase::SCI_LINEFROMPOSITION,endStyled));
    int restyled=0;
    for(const int line:changed) {
        if(line<0 || line>=styled) continue;
        const QString text=stripEol(ed->text(line));
        styleLine(line,text,lexer.lexLine(text,stateBefore(line)),long(ed->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMLINE,line)));
        ++restyled;
    }
    // styleLine moved the mark to the last line it styled; put it back.
    if(restyled) ed->SendScintilla(QsciScintillaBase::SCI_STARTSTYLING,(unsigned long)endStyled);
    return restyled;
}

LexedLine FeStyler::lexedLine(int line) const
{
    if(!editor()) return {};
    return lexer.lexLine(stripEol(editor()->text(line)),stateBefore(line));
}

void FeStyler::styleLine(int lineNumber,const QString &text,const LexedLine &l,long lineStart)
{
    const auto off=byteOffsets(text);
    const auto spans=semantic.value(lineNumber);
    startStyling(int(lineStart));
    int at=0;     // UTF-16 column styled so far
    // Lexical element overlay: the label, then the leading signed references
    // of an edge, face or body row (the vertex row's numbers are coordinates).
    const Region region=l.end.region;
    const bool refs=l.rowStart && (region==Region::Edges || region==Region::Faces || region==Region::Bodies);
    int numbers=0; bool inRefs=refs; bool negative=false;
    for(int i=0;i<l.tokens.size();++i) {
        const auto &t=l.tokens[i];
        if(t.begin>at) setStyling(off[t.begin]-off[at],int(Style::Default));
        Style style=styleOf(t.kind);
        if(l.rowStart && t.kind==Tok::Number && numbers==0) { style=Style::ElementLabel; ++numbers; }
        else if(inRefs && t.kind!=Tok::Space) {
            if(t.kind==Tok::Operator && text.mid(t.begin,t.length)==u"-" && i+1<l.tokens.size() &&
               l.tokens[i+1].kind==Tok::Number) { style=Style::NegativeReference; negative=true; }
            else if(t.kind==Tok::Number && !text.mid(t.begin,t.length).contains(u'.') &&
                    (region!=Region::Edges || numbers<3)) {
                style=negative?Style::NegativeReference:Style::Reference; negative=false; ++numbers;
            } else inRefs=false;
        }
        // Semantic overlay (Task 12): only on the exact token it was built for.
        for(const auto &s:spans) if(s.column==t.begin && s.length==t.length) { style=s.style; break; }
        setStyling(off[t.begin+t.length]-off[t.begin],int(style));
        at=t.begin+t.length;
    }
    const long line=editor()->SendScintilla(QsciScintillaBase::SCI_LINEFROMPOSITION,lineStart);
    const long lineEnd=line+1<editor()->lines()?
        editor()->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMLINE,line+1):long(editor()->length());
    const long rest=lineEnd-(lineStart+off[at]);
    if(rest>0) setStyling(int(rest),int(Style::Default));
}

void FeStyler::styleText(int start,int end)
{
    REFRESH_PROBE("FeStyler::styleText");
    auto *ed=editor(); if(!ed) return;
    const int first=int(ed->SendScintilla(QsciScintillaBase::SCI_LINEFROMPOSITION,long(start)));
    const int last=int(ed->SendScintilla(QsciScintillaBase::SCI_LINEFROMPOSITION,long(end)));
    const int lines=ed->lines();
    LineState state=stateBefore(first);
    int prevLevel=first>0?int(ed->SendScintilla(QsciScintillaBase::SCI_GETFOLDLEVEL,first-1))&QsciScintillaBase::SC_FOLDLEVELNUMBERMASK:
                          QsciScintillaBase::SC_FOLDLEVELBASE;
    RefreshProbe::add("FeStyler::styleText lines",qMax(0,qMin(last,lines-1)-first+1));
    for(int line=first;line<lines && line<=last;++line) {
        const QString text=stripEol(ed->text(line));
        const auto l=lexer.lexLine(text,state);
        styleLine(line,text,l,ed->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMLINE,line));
        // Folding: sections and { } blocks; in the header, a constraint,
        // boundary, quantity or method_instance line owns its part lines.
        const int base=QsciScintillaBase::SC_FOLDLEVELBASE;
        int level=base; bool header=false;
        if(l.sectionLine) header=true;
        else if(state.region==Region::Header && !script) {
            if(isBlockHeader(l,text)) header=true;
            else if(isPartLine(l,text) || (!text.isEmpty() && text[0].isSpace() && prevLevel>base)) level=base+1;
        } else level=base+(script?0:1)+state.braceDepth;
        if(l.end.braceDepth>state.braceDepth) header=true;
        ed->SendScintilla(QsciScintillaBase::SCI_SETFOLDLEVEL,line,
                          long(level|(header?QsciScintillaBase::SC_FOLDLEVELHEADERFLAG:0)));
        prevLevel=header?level+1:level;
        record(line,l);
        state=l.end;
    }
}

}
