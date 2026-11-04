// Editor workspace (D-238, IDE-3b): see feindex.h. The section scan follows
// the datafile rules of plan section 4 (src/datafile.lex, src/lexinit.c and
// the importer rules lex.* in gui/authoring/coverage.csv); definition ranges
// of declarations come from the importer's SourceLinks when it has a valid
// document.
#include "ide/feindex.h"
#include "ide/felexer.h"
#include "authoring/sourceimport.h"

#include <QHash>

#include <algorithm>

namespace Ide {
namespace {

struct Line { QString text; QByteArray utf8; LineState begin; LexedLine lex; };
struct Word { QString text; QString lower; Tok kind; int begin; int end; };

QVector<Word> wordsOf(const Line &l)
{
    QVector<Word> out;
    for(const auto &t:l.lex.tokens) {
        if(t.kind==Tok::Space || t.kind==Tok::Comment || t.kind==Tok::Continuation) continue;
        const QString s=l.text.mid(t.begin,t.length);
        out.append({s,s.toLower(),t.kind,t.begin,t.begin+t.length});
    }
    return out;
}

bool isInteger(const QString &s)
{
    if(s.isEmpty()) return false;
    for(QChar c:s) if(c<u'0' || c>u'9') return false;
    return true;
}

bool isWord(const Word &w)
{
    return w.kind==Tok::Identifier || w.kind==Tok::Keyword || w.kind==Tok::Attribute ||
           w.kind==Tok::Command || w.kind==Tok::MathFunction;
}

// `formula:`, `energy:`, `e1:`, `x2:`, `scalar_integrand:` (a declaration block part).
bool isPartLine(const QVector<Word> &w)
{
    return w.size()>=2 && isWord(w[0]) && w[1].text==u":" && w[1].begin==w[0].end &&
           (w.size()<3 || w[2].text!=u"=" || w[2].begin!=w[1].end);
}

// Text of the comments on a line, without the comment markers.
QString commentText(const Line &l)
{
    QStringList parts;
    for(const auto &t:l.lex.tokens) if(t.kind==Tok::Comment) {
        QString c=l.text.mid(t.begin,t.length).trimmed();
        if(c.startsWith(u"//")) c=c.mid(2);
        else { if(c.startsWith(u"/*")) c=c.mid(2); if(c.endsWith(u"*/")) c.chop(2); }
        c=c.trimmed(); if(!c.isEmpty()) parts<<c;
    }
    return parts.join(u' ');
}

// Code text of a line from column `from`, comments removed, spaces collapsed.
QString codeFrom(const Line &l,int from)
{
    QString out;
    for(const auto &t:l.lex.tokens) {
        if(t.begin+t.length<=from || t.kind==Tok::Comment || t.kind==Tok::Continuation) continue;
        if(t.kind==Tok::Space) { if(!out.isEmpty()) out+=u' '; continue; }
        out+=l.text.mid(qMax(t.begin,from),t.begin+t.length-qMax(t.begin,from));
    }
    return out.trimmed();
}

struct Pending { int reference; SymbolKind kind; QString name; int label; };

SymbolKind elementKind(Region r)
{
    return r==Region::Vertices?SymbolKind::Vertex:r==Region::Edges?SymbolKind::Edge:
           r==Region::Faces?SymbolKind::Face:SymbolKind::Body;
}

}

FeIndex FeIndex::build(const QString &text,const QString &path,bool script,quint64 revision)
{
    FeIndex ix; ix.revision=revision; ix.script=script;
    // Lines keep their \r for byte offsets; the lexer sees them without it.
    const QStringList raw=text.split(u'\n');
    QVector<Line> lines(raw.size());
    QVector<qsizetype> lineByte(raw.size()+1,0);
    {
        FeLexer lexer(script); LineState state=lexer.initialState();
        for(int i=0;i<raw.size();++i) {
            Line &l=lines[i];
            l.utf8=raw[i].toUtf8();
            lineByte[i+1]=lineByte[i]+l.utf8.size()+1;
            l.text=raw[i]; if(l.text.endsWith(u'\r')) l.text.chop(1);
            l.begin=state; l.lex=lexer.lexLine(l.text,state); state=l.lex.end;
        }
    }
    auto lineRange=[&](int line,int endLine) { return Range{line,0,endLine,int(lines[endLine].text.size())}; };
    auto wordRange=[](int line,const Word &w) { return Range{line,w.begin,line,w.end}; };
    auto addSymbol=[&](SymbolKind kind,const QString &name,Range def,Range sel,const QString &detail,int parent) {
        ix.symbols.append({kind,name,def,sel,detail,parent}); return int(ix.symbols.size())-1; };
    QVector<Pending> pending;
    auto addRef=[&](SymbolKind kind,const QString &name,int label,Range r,bool negative,const QString &role) {
        ix.references.append({-1,r,negative,role});
        pending.append({int(ix.references.size())-1,kind,name,label});
    };
    // A comment-only line directly above `line`, else the line's own comment.
    auto describe=[&](int line) {
        const QString own=commentText(lines[line]);
        if(!own.isEmpty()) return own;
        if(line>0 && wordsOf(lines[line-1]).isEmpty()) return commentText(lines[line-1]);
        return QString();
    };

    int section=-1, block=-1, lastRow=-1, openDef=-1;
    bool refsOpen=false;
    auto closeSection=[&](int before) {
        if(section<0) return;
        int end=qMax(ix.symbols[section].definition.line,before);
        while(end>ix.symbols[section].definition.line && wordsOf(lines[end]).isEmpty() &&
              commentText(lines[end]).isEmpty()) --end;
        ix.symbols[section].definition=lineRange(ix.symbols[section].definition.line,end);
    };
    // Element row references and attributes from word `k` on.
    auto scanRow=[&](int line,const QVector<Word> &w,int k,Region region) {
        ElementRow &row=ix.rows[lastRow];
        const bool simplex=ix.shape.representation==u"simplex";
        for(;refsOpen && k<w.size();++k) {
            if(region==Region::Vertices) { refsOpen=false; break; }
            if(region==Region::Edges && row.refs.size()>=2) { refsOpen=false; break; }
            bool negative=false; int at=k;
            if(region!=Region::Edges && (w[k].text==u"-" || w[k].text==u"+") && k+1<w.size() &&
               w[k+1].begin==w[k].end && isInteger(w[k+1].text)) { negative=w[k].text==u"-"; ++at; }
            if(w[at].kind!=Tok::Number || !isInteger(w[at].text)) { refsOpen=false; break; }
            const int label=w[at].text.toInt();
            row.refs.append(negative?-label:label);
            const SymbolKind target=region==Region::Edges?SymbolKind::Vertex:
                                    region==Region::Faces?(simplex?SymbolKind::Vertex:SymbolKind::Edge):SymbolKind::Face;
            const QString role=region==Region::Edges?(row.refs.size()==1?QStringLiteral("tail"):QStringLiteral("head")):
                               region==Region::Faces?(simplex?QStringLiteral("vertex"):QStringLiteral("edge")):QStringLiteral("face");
            addRef(target,{},label,Range{line,w[k].begin,line,w[at].end},negative,role);
            k=at;
        }
        for(;k<w.size();++k) {
            if(!isWord(w[k])) continue;
            row.attributes<<w[k].lower;
            const bool constraint=w[k].lower==u"constraint" || w[k].lower==u"constraints";
            if(!constraint && w[k].lower!=u"boundary") continue;
            int j=k+1;
            while(j<w.size() && (w[j].text==u"," || (w[j].kind==Tok::Number && isInteger(w[j].text)))) {
                if(w[j].kind==Tok::Number)
                    addRef(constraint?SymbolKind::Constraint:SymbolKind::Boundary,w[j].text,-1,wordRange(line,w[j]),false,"use");
                ++j;
                if(!constraint) break;
            }
            k=j-1;
        }
    };

    for(int i=0;i<lines.size();++i) {
        const Line &l=lines[i];
        const auto w=wordsOf(l);
        if(l.lex.sectionLine) {
            closeSection(i-1); block=-1; lastRow=-1; refsOpen=false;
            QString name=w[0].lower; if(name==u"facets") name=QStringLiteral("faces");
            section=addSymbol(SymbolKind::Section,name,lineRange(i,i),wordRange(i,w[0]),describe(i),-1);
            continue;
        }
        const Region region=l.begin.region;
        if(region==Region::Header) {
            if(w.isEmpty()) { if(commentText(l).isEmpty()) block=-1; continue; }
            const bool continues=block>=0 && (l.begin.spliced || l.begin.parenDepth>0 || isPartLine(w) ||
                                              (!l.text.isEmpty() && l.text[0].isSpace()));
            if(continues) { ix.symbols[block].definition=lineRange(ix.symbols[block].definition.line,i);
                if(isPartLine(w) && (w[0].lower==u"formula" || w[0].lower==u"function") && ix.symbols[block].value.isEmpty())
                    ix.symbols[block].value=codeFrom(l,w[1].end);
                continue; }
            block=-1;
            const QString &first=w[0].lower;
            if((first==u"parameter" || first==u"optimizing_parameter" || first==u"optimising_parameter") &&
               w.size()>=2 && isWord(w[1])) {
                int eq=-1; for(int k=2;k<w.size();++k) if(w[k].text==u"=") { eq=k; break; }
                addSymbol(SymbolKind::Parameter,w[1].text,lineRange(i,i),wordRange(i,w[1]),
                          eq>=0?codeFrom(l,w[eq].end):QString(),-1);
            } else if(w[0].kind==Tok::Macro && first==u"#define" && w.size()>=2) {
                addSymbol(SymbolKind::Macro,w[1].text,lineRange(i,i),wordRange(i,w[1]),codeFrom(l,w[1].end),-1);
            } else if((first==u"constraint" || first==u"boundary") && w.size()>=2 && isInteger(w[1].text)) {
                block=addSymbol(first==u"constraint"?SymbolKind::Constraint:SymbolKind::Boundary,w[1].text,
                                lineRange(i,i),Range{i,w[0].begin,i,w[1].end},describe(i),-1);
            } else if((first==u"quantity" || first==u"method_instance") && w.size()>=2 && isWord(w[1])) {
                block=addSymbol(first==u"quantity"?SymbolKind::Quantity:SymbolKind::MethodInstance,w[1].text,
                                lineRange(i,i),wordRange(i,w[1]),codeFrom(l,w[1].end),-1);
            } else if(first==u"define" && w.size()>=4 && w[2].lower==u"attribute" && isWord(w[3])) {
                addSymbol(SymbolKind::ExtraAttribute,w[3].text,lineRange(i,i),wordRange(i,w[3]),
                          w[1].lower+u' '+codeFrom(l,w[3].end),-1);
            } else if(first==u"space_dimension" && w.size()>=2 && isInteger(w[1].text)) {
                ix.shape.spaceDimension=w[1].text.toInt();
            } else if(first==u"string") { ix.shape.representation=QStringLiteral("string");
            } else if(first==u"soapfilm") { ix.shape.representation=QStringLiteral("soapfilm");
            } else if(first==u"simplex_representation") { ix.shape.representation=QStringLiteral("simplex");
            } else if(first==u"quadratic") { ix.shape.order=QStringLiteral("quadratic");
            } else if((first==u"lagrange" || first==u"lagrange_order") && w.size()>=2 && isInteger(w[1].text)) {
                ix.shape.order=QStringLiteral("lagrange"); ix.shape.lagrangeOrder=w[1].text.toInt();
            }
            continue;
        }
        if(FeLexer::isElementRegion(region)) {
            if(l.lex.rowStart) {
                const SymbolKind kind=elementKind(region);
                const int sym=addSymbol(kind,QString::number(l.lex.label),lineRange(i,i),wordRange(i,w[0]),
                                        codeFrom(l,w[0].end),section);
                ix.rows.append({kind,l.lex.label,i,sym,{},{}});
                lastRow=int(ix.rows.size())-1; refsOpen=true;
                scanRow(i,w,1,region);
            } else if(lastRow>=0 && !w.isEmpty()) {
                // A line without a leading label continues the element above (21c).
                auto &sym=ix.symbols[ix.rows[lastRow].symbol];
                sym.definition=lineRange(sym.definition.line,i);
                if(!l.begin.spliced) refsOpen=false;
                scanRow(i,w,0,region);
            }
            continue;
        }
        // Read section and .cmd scripts: top-level definitions.
        if(openDef<0 && l.begin.braceDepth==0 && !w.isEmpty() && !l.begin.spliced) {
            if(w.size()>=3 && isWord(w[0]) && w[1].text==u":" && w[2].text==u"=" && w[2].begin==w[1].end) {
                const bool proc=w.size()>=4 && w[3].text==u"{";
                const int s=addSymbol(proc?SymbolKind::Procedure:SymbolKind::Variable,w[0].text,lineRange(i,i),
                                      wordRange(i,w[0]),proc?describe(i):codeFrom(l,w[2].end),section);
                if(proc && l.lex.end.braceDepth>0) openDef=s;
            } else if(w[0].lower==u"procedure" && w.size()>=2 && isWord(w[1])) {
                const int s=addSymbol(SymbolKind::Procedure,w[1].text,lineRange(i,i),wordRange(i,w[1]),describe(i),section);
                if(l.lex.end.braceDepth>0 || codeFrom(l,0).endsWith(u')')) openDef=s;
            } else if(w[0].lower==u"function" && w.size()>=3 && isWord(w[2])) {
                const int s=addSymbol(SymbolKind::Function,w[2].text,lineRange(i,i),wordRange(i,w[2]),describe(i),section);
                if(l.lex.end.braceDepth>0 || codeFrom(l,0).endsWith(u')')) openDef=s;
            } else if(w[0].lower==u"define" && w.size()>=4 && w[2].lower==u"attribute" && isWord(w[3])) {
                addSymbol(SymbolKind::ExtraAttribute,w[3].text,lineRange(i,i),wordRange(i,w[3]),
                          w[1].lower+u' '+codeFrom(l,w[3].end),section);
            }
            continue;
        }
        if(openDef>=0) {
            ix.symbols[openDef].definition=lineRange(ix.symbols[openDef].definition.line,i);
            const bool closes=std::any_of(w.begin(),w.end(),[](const Word &x) { return x.text==u"}"; });
            if(l.lex.end.braceDepth==0 && (l.begin.braceDepth>0 || closes)) openDef=-1;
        }
    }
    closeSection(int(lines.size())-1);
    for(auto &s:ix.symbols)
        if(s.kind==SymbolKind::Parameter || s.kind==SymbolKind::Macro || s.kind==SymbolKind::Quantity ||
           s.kind==SymbolKind::MethodInstance || s.kind==SymbolKind::Variable) s.value=s.detail;

    // The importer: diagnostics, includes, the model shape and definition
    // ranges from its links (IDE-3b). A .cmd file is not a datafile.
    auto byteToPos=[&](qsizetype byte,int *line,int *column) {
        const auto it=std::upper_bound(lineByte.begin(),lineByte.end(),byte);
        const int ln=qBound(0,int(it-lineByte.begin())-1,int(lines.size())-1);
        *line=ln; *column=int(QString::fromUtf8(lines[ln].utf8.left(byte-lineByte[ln])).size());
        *column=qMin(*column,int(lines[ln].text.size()));
    };
    if(!script) {
        const auto doc=Authoring::SourceDocument::importRoot(text.toUtf8(),path);
        for(const auto &d:doc.diagnostics()) {
            const int ln=qBound(0,d.line-1,int(lines.size())-1);
            // The importer's column counts bytes from 1.
            const int col=qMin(int(lines[ln].text.size()),
                               int(QString::fromUtf8(lines[ln].utf8.left(qMax(0,d.column-1))).size()));
            int end=qMin(int(lines[ln].text.size()),col+1);
            for(const auto &t:lines[ln].lex.tokens) if(t.begin<=col && col<t.begin+t.length) end=t.begin+t.length;
            ix.diagnostics.append({d.severity==Authoring::Diagnostic::Error?0:1,d.code,d.message,Range{ln,col,ln,end}});
        }
        for(const auto &inc:doc.includes()) ix.includes.append({inc.spelling,inc.resolvedPath});
        if(doc.hasValidDocument()) {
            const auto &m=doc.document();
            ix.shape.representation=m.settings.representation;
            ix.shape.order=m.settings.order;
            ix.shape.lagrangeOrder=m.settings.order==u"lagrange"?m.settings.lagrangeOrder:1;
            ix.shape.spaceDimension=m.settings.spaceDimension;
            // The union of a declaration's links, adopted when it starts on the
            // line the scan found (links never move a definition elsewhere).
            auto adopt=[&](SymbolKind kind,const QString &name,const Authoring::AuthorId &id) {
                const int s=ix.findSymbol(kind,name); if(s<0) return;
                const auto links=doc.links(id); if(links.isEmpty()) return;
                qsizetype b=links[0].byteBegin, e=links[0].byteEnd;
                for(const auto &k:links) { b=qMin(b,k.byteBegin); e=qMax(e,k.byteEnd); }
                Range r; byteToPos(b,&r.line,&r.column); byteToPos(qMax(b,e-1),&r.endLine,&r.endColumn);
                if(r.line!=ix.symbols[s].definition.line) return;
                r.column=0; r.endColumn=int(lines[r.endLine].text.size());
                if(r.endLine>=ix.symbols[s].definition.endLine) ix.symbols[s].definition=r;
            };
            for(const auto &p:m.parameters) adopt(SymbolKind::Parameter,p.name,p.authorId);
            for(const auto &c:m.constraints) adopt(SymbolKind::Constraint,c.sourceLabel,c.authorId);
            for(const auto &c:m.boundaries) adopt(SymbolKind::Boundary,c.sourceLabel,c.authorId);
            for(const auto &q:m.quantities) adopt(SymbolKind::Quantity,q.name,q.authorId);
            for(const auto &q:m.methodInstances) adopt(SymbolKind::MethodInstance,q.name,q.authorId);
        }
    }

    // Resolve element and declaration references within the file.
    QHash<quint64,int> rowOf;
    auto rowKey=[](SymbolKind k,int label) { return (quint64(k)<<32)|quint32(label); };
    for(int r=0;r<ix.rows.size();++r) if(!rowOf.contains(rowKey(ix.rows[r].type,ix.rows[r].label)))
        rowOf.insert(rowKey(ix.rows[r].type,ix.rows[r].label),r);
    for(const auto &p:pending) {
        if(p.label>=0) { const int r=rowOf.value(rowKey(p.kind,p.label),-1); ix.references[p.reference].symbol=r<0?-1:ix.rows[r].symbol; }
        else ix.references[p.reference].symbol=ix.findSymbol(p.kind,p.name);
    }
    // Uses of named symbols: identifiers ignore case, macro names do not
    // (src/datafile.lex macro lookup is case-sensitive).
    QHash<QString,int> named, macros;
    for(int s=0;s<ix.symbols.size();++s) {
        const auto k=ix.symbols[s].kind;
        if(k==SymbolKind::Macro) { if(!macros.contains(ix.symbols[s].name)) macros.insert(ix.symbols[s].name,s); }
        else if(k==SymbolKind::Parameter || k==SymbolKind::Quantity || k==SymbolKind::MethodInstance ||
                k==SymbolKind::ExtraAttribute || k==SymbolKind::Procedure || k==SymbolKind::Function ||
                k==SymbolKind::Variable) {
            const QString key=ix.symbols[s].name.toLower();
            if(!named.contains(key)) named.insert(key,s);
        }
    }
    QHash<quint64,int> definedAt;    // line<<32|column of each symbol's name
    for(int s=0;s<ix.symbols.size();++s)
        definedAt.insert((quint64(ix.symbols[s].selection.line)<<32)|quint32(ix.symbols[s].selection.column),s);
    for(int i=0;i<lines.size();++i) for(const auto &t:lines[i].lex.tokens) {
        if(t.kind!=Tok::Identifier && t.kind!=Tok::Keyword && t.kind!=Tok::Command) continue;
        if(definedAt.contains((quint64(i)<<32)|quint32(t.begin))) continue;
        const QString word=lines[i].text.mid(t.begin,t.length);
        int s=macros.value(word,-1);
        if(s<0) s=named.value(word.toLower(),-1);
        if(s>=0) ix.references.append({s,Range{i,t.begin,i,t.begin+t.length},false,QStringLiteral("use")});
    }
    return ix;
}

int FeIndex::symbolAt(int line,int column) const
{
    for(const auto &r:references) if(r.symbol>=0 && rangeContains(r.range,line,column)) return r.symbol;
    for(int s=0;s<symbols.size();++s) if(rangeContains(symbols[s].selection,line,column)) return s;
    return -1;
}

QVector<int> FeIndex::referencesTo(int symbol) const
{
    QVector<int> out;
    for(int r=0;r<references.size();++r) if(references[r].symbol==symbol) out.append(r);
    return out;
}

int FeIndex::findElement(SymbolKind type,int label) const
{
    for(int r=0;r<rows.size();++r) if(rows[r].type==type && rows[r].label==label) return r;
    return -1;
}

int FeIndex::findSymbol(SymbolKind kind,const QString &name) const
{
    for(int s=0;s<symbols.size();++s) {
        if(symbols[s].kind!=kind) continue;
        if(kind==SymbolKind::Macro?symbols[s].name==name:symbols[s].name.compare(name,Qt::CaseInsensitive)==0) return s;
    }
    return -1;
}

}
