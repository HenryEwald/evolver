// Editor workspace (D-238, IDE-3a): see felexer.h. The rules are the measured
// datafile lexer rules recorded in gui/authoring/coverage.csv (lex.comments,
// lex.lines, lex.numbers, lex.strings): // and /* */ comments, a backslash
// ending a line's code splices the next line (not inside //), keywords ignore
// case, a colon after a keyword is whitespace to the lexer, and a line in an
// element section without a leading integer continues the element above.
#include "ide/felexer.h"
#include "ide/fekeywords.h"

#include <QHash>
#include <QSet>

namespace Ide {
namespace {

struct CatalogRow { const char *name; const char *table; };
const CatalogRow catalogRows[] = {
#include "authoring/keywordcatalog.inc"
};
const char *const datafileRows[] = {
#include "authoring/datafilekeywords.inc"
};

const QHash<QString,QVector<KeywordTable>> &tables()
{
    static const QHash<QString,QVector<KeywordTable>> map=[] {
        QHash<QString,QVector<KeywordTable>> m;
        const QHash<QString,KeywordTable> names{
            {"command_keywords",KeywordTable::Command},{"togglenames",KeywordTable::Toggle},
            {"colornames",KeywordTable::Color},{"internal_variables",KeywordTable::Internal},
            {"mathfunc_keywords",KeywordTable::MathFunction},
            {"mathfunc2_keywords",KeywordTable::MathFunction2},
            {"const_expr_keywords",KeywordTable::Constant}};
        for(const auto &row:catalogRows)
            m[QString::fromLatin1(row.name)].append(names.value(QString::fromLatin1(row.table)));
        for(const char *name:datafileRows) m[QString::fromLatin1(name)].append(KeywordTable::Datafile);
        return m;
    }();
    return map;
}

bool isIdentStart(QChar c) { return c.isLetter() || c==u'_'; }
bool isIdentChar(QChar c) { return c.isLetterOrNumber() || c==u'_'; }
bool isDigit(QChar c) { return c>=u'0' && c<=u'9'; }

// Length of a number at text[i] (0 if none): decimal, real with an e/E/d/D
// exponent, hex 0x..., binary ...b (src/datafile.lex, lex.numbers).
int numberLength(QStringView t,int i)
{
    const int n=int(t.size());
    auto identAfter=[&](int j) { return j<n && isIdentChar(t[j]); };
    if(i+1<n && t[i]==u'0' && (t[i+1]==u'x' || t[i+1]==u'X')) {
        int j=i+2; while(j<n && (isDigit(t[j]) || (t[j].toLower()>=u'a' && t[j].toLower()<=u'f'))) ++j;
        if(j>i+2 && !identAfter(j)) return j-i;
    }
    int j=i; while(j<n && (t[j]==u'0' || t[j]==u'1')) ++j;
    if(j>i && j<n && (t[j]==u'b' || t[j]==u'B') && !identAfter(j+1)) return j+1-i;
    j=i; bool digits=false;
    while(j<n && isDigit(t[j])) { ++j; digits=true; }
    if(j<n && t[j]==u'.') { ++j; while(j<n && isDigit(t[j])) { ++j; digits=true; } }
    if(!digits) return 0;
    if(j<n && (t[j]==u'e' || t[j]==u'E' || t[j]==u'd' || t[j]==u'D')) {
        int k=j+1; if(k<n && (t[k]==u'+' || t[k]==u'-')) ++k;
        if(k<n && isDigit(t[k])) { while(k<n && isDigit(t[k])) ++k; j=k; }
    }
    return j-i;
}

bool isInteger(QStringView word)
{
    if(word.isEmpty()) return false;
    for(QChar c:word) if(!isDigit(c)) return false;
    return true;
}

}

bool inTable(KeywordTable table,QStringView lowerWord)
{
    const auto it=tables().constFind(lowerWord.toString());
    return it!=tables().constEnd() && it->contains(table);
}

QStringList tableWords(KeywordTable table)
{
    QStringList out;
    for(auto it=tables().cbegin();it!=tables().cend();++it) if(it->contains(table)) out<<it.key();
    out.sort();
    return out;
}

int LineState::pack() const
{
    return int(quint32(region)&7u) | (inBlockComment?8:0) | (spliced?16:0) |
           int((quint32(qMin<int>(braceDepth,4095))&4095u)<<5) |
           int((quint32(qMin<int>(parenDepth,4095))&4095u)<<17);
}

LineState LineState::unpack(int packed)
{
    LineState s; const quint32 p=quint32(packed);
    s.region=Region(p&7u); s.inBlockComment=p&8u; s.spliced=p&16u;
    s.braceDepth=quint16((p>>5)&4095u); s.parenDepth=quint16((p>>17)&4095u);
    return s;
}

LineState FeLexer::initialState() const
{
    LineState s; s.region=script?Region::Script:Region::Header; return s;
}

bool FeLexer::isSectionWord(QStringView word,Region *region)
{
    static const QHash<QString,Region> words{{"vertices",Region::Vertices},{"edges",Region::Edges},
        {"faces",Region::Faces},{"facets",Region::Faces},{"bodies",Region::Bodies},{"read",Region::Read}};
    const auto it=words.constFind(word.toString().toLower());
    if(it==words.constEnd()) return false;
    if(region) *region=*it;
    return true;
}

LexedLine FeLexer::lexLine(QStringView t,const LineState &begin) const
{
    LexedLine out; LineState s=begin; s.spliced=false;
    const int n=int(t.size());
    auto add=[&](int b,int len,Tok kind) { if(len>0) out.tokens.append({b,len,kind}); };
    int i=0;
    bool firstToken=true;      // no non-space token yet on this line
    bool macroName=false;      // the word after #define
    while(i<n) {
        if(s.inBlockComment) {
            const int close=int(t.indexOf(u"*/",i));
            if(close<0) { add(i,n-i,Tok::Comment); i=n; break; }
            add(i,close+2-i,Tok::Comment); i=close+2; s.inBlockComment=false; continue;
        }
        const QChar c=t[i];
        if(c.isSpace()) { int j=i; while(j<n && t[j].isSpace()) ++j; add(i,j-i,Tok::Space); i=j; continue; }
        if(c==u'/' && i+1<n && t[i+1]==u'/') { add(i,n-i,Tok::Comment); i=n; break; }
        if(c==u'/' && i+1<n && t[i+1]==u'*') { s.inBlockComment=true; const int b=i; i+=2;
            const int close=int(t.indexOf(u"*/",i));
            if(close<0) { add(b,n-b,Tok::Comment); i=n; break; }
            add(b,close+2-b,Tok::Comment); i=close+2; s.inBlockComment=false; firstToken=false; continue; }
        if(c==u'"') {
            int j=i+1; bool closed=false;
            while(j<n) { if(t[j]==u'\\' && j+1<n) { j+=2; continue; } if(t[j]==u'"') { ++j; closed=true; break; } ++j; }
            add(i,j-i,closed?Tok::String:Tok::Invalid); i=j; firstToken=false; continue;
        }
        if(c==u'\\') {
            // A code backslash followed only by spaces or a // comment splices.
            int j=i+1; while(j<n && t[j].isSpace()) ++j;
            const bool ends=j==n || (j+1<n && t[j]==u'/' && t[j+1]==u'/');
            add(i,1,ends?Tok::Continuation:Tok::Invalid); if(ends) s.spliced=true;
            ++i; firstToken=false; continue;
        }
        if(c==u'#' && i+1<n && isIdentStart(t[i+1])) {
            int j=i+1; while(j<n && isIdentChar(t[j])) ++j;
            const auto word=t.mid(i+1,j-i-1).toString().toLower();
            add(i,j-i,Tok::Macro); macroName=word==u"define"; i=j; firstToken=false; continue;
        }
        if(isDigit(c) || (c==u'.' && i+1<n && isDigit(t[i+1]))) {
            const int len=numberLength(t,i);
            if(len>0) {
                if(firstToken && !begin.spliced && isElementRegion(s.region) && isInteger(t.mid(i,len))) {
                    out.rowStart=true; out.label=t.mid(i,len).toString().toInt();
                }
                add(i,len,Tok::Number); i+=len; firstToken=false; continue;
            }
        }
        if(isIdentStart(c)) {
            int j=i; while(j<n && isIdentChar(t[j])) ++j;
            const auto word=t.mid(i,j-i); const auto lower=word.toString().toLower();
            Tok kind=Tok::Identifier; Region next;
            if(macroName) { kind=Tok::Macro; macroName=false; }
            else if(!script && firstToken && !begin.spliced && s.region!=Region::Read && s.braceDepth==0 &&
                    isSectionWord(word,&next)) {
                kind=Tok::SectionWord; s.region=next; out.sectionLine=true;
            } else if(inTable(KeywordTable::MathFunction,lower) || inTable(KeywordTable::MathFunction2,lower)) {
                kind=Tok::MathFunction;
            } else if(s.region==Region::Read || s.region==Region::Script) {
                if(inTable(KeywordTable::Command,lower) || inTable(KeywordTable::Toggle,lower)) kind=Tok::Command;
                else if(inTable(KeywordTable::Internal,lower) || inTable(KeywordTable::Color,lower) ||
                        inTable(KeywordTable::Constant,lower)) kind=Tok::Keyword;
            } else if(isElementRegion(s.region)) {
                // Task 5: an attribute is a keyword of the section's context
                // (contexts.csv); other datafile keywords stay plain keywords.
                const Context attr=s.region==Region::Vertices?Context::VertexAttr:
                                   s.region==Region::Edges?Context::EdgeAttr:
                                   s.region==Region::Faces?Context::FaceAttr:Context::BodyAttr;
                if(lookup(lower,attr)) kind=Tok::Attribute;
                else if(inTable(KeywordTable::Datafile,lower)) kind=Tok::Keyword;
                else if(inTable(KeywordTable::Color,lower) || inTable(KeywordTable::Constant,lower)) kind=Tok::Keyword;
            } else {
                if(inTable(KeywordTable::Datafile,lower) || inTable(KeywordTable::Color,lower) ||
                   inTable(KeywordTable::Constant,lower)) kind=Tok::Keyword;
            }
            add(i,j-i,kind); i=j; firstToken=false; continue;
        }
        if(c==u'{' || c==u'}' || c==u'(' || c==u')' || c==u'[' || c==u']') {
            if(c==u'{') ++s.braceDepth; else if(c==u'}') { if(s.braceDepth) --s.braceDepth; }
            else if(c==u'(' || c==u'[') ++s.parenDepth; else if(s.parenDepth) --s.parenDepth;
            add(i,1,Tok::Bracket); ++i; firstToken=false; continue;
        }
        add(i,1,Tok::Operator); ++i; firstToken=false;
    }
    out.end=s;
    return out;
}

}
