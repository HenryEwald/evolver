// Editor workspace (D-238): see felint.h. The rules and their codes:
//   IDE-L01 error    unknown word where the datafile expects a keyword
//                    (src/datafile.lex tables, contexts.csv; nearest spelling);
//                    warning in an element row, where the engine only warns
//                    (WARNING 2110) and loads the file
//   IDE-L02 error    undefined constraint or boundary reference; warning for
//                    an undefined quantity in an element row (WARNING 2115)
//   IDE-L03 error    undefined element reference (src/lexinit.c read_edges,
//                    read_faces, read_bodies look labels up)
//   IDE-L04 error    duplicate element label
//   IDE-L05 error    broken face loop (card D: "flip sign", "reverse loop")
//   IDE-L06 info     body faces do not close (normal on a constraint wall)
//   IDE-L07 info     edge used by no face
//   IDE-L08 info     skipped labels (the engine renumbers without -i)
//   IDE-L09 warning  declaration block shape incomplete (structure help)
//   IDE-L10 warning  hessian in read while a quantity's method has none
//   IDE-L11 warning  #define after read (the lexer expands macros only in
//                    the header, a recorded pitfall; the engine warns, 2853)
//   IDE-L12 warning  single-letter or keyword-clashing name
#include "ide/felint.h"
#include "ide/felexer.h"
#include "ide/fekeywords.h"
#include "ide/fetopology.h"
#include "ide/fehover.h"
#include "ide/ferename.h"
#include "authoring/methodcatalog.h"

#include <QHash>
#include <QSet>
#include <QStringList>

#include <algorithm>

namespace Ide {
namespace {

const QChar minus(0x2212);

struct Line { QString text; LineState begin; LexedLine lex; };
struct Word { QString text, lower; Tok kind; int begin, end; };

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

bool inAnyTable(const QString &lower)
{
    for(KeywordTable t:{KeywordTable::Datafile,KeywordTable::Command,KeywordTable::Toggle,KeywordTable::Color,
                        KeywordTable::Internal,KeywordTable::MathFunction,KeywordTable::MathFunction2,KeywordTable::Constant})
        if(inTable(t,lower)) return true;
    return false;
}

QString kindWord(SymbolKind k)
{
    switch(k) {
    case SymbolKind::Vertex: return QStringLiteral("vertex");
    case SymbolKind::Edge: return QStringLiteral("edge");
    case SymbolKind::Face: return QStringLiteral("face");
    case SymbolKind::Body: return QStringLiteral("body");
    default: return {};
    }
}

QString capital(QString s) { if(!s.isEmpty()) s[0]=s[0].toUpper(); return s; }

QString signedText(int ref) { return ref<0?QString(minus)+QString::number(-ref):QString::number(ref); }

// "6", "6, 8", "6-9" (en dash), "6-9, 12".
QString labelRuns(const QVector<int> &labels)
{
    QStringList parts;
    for(int i=0;i<labels.size();) {
        int j=i; while(j+1<labels.size() && labels[j+1]==labels[j]+1) ++j;
        parts<<(j==i?QString::number(labels[i]):QString("%1%2%3").arg(labels[i]).arg(QChar(0x2013)).arg(labels[j]));
        i=j+1;
    }
    return parts.join(QStringLiteral(", "));
}

}

QVector<LintIssue> lint(const QString &text,const FeIndex &ix)
{
    QVector<LintIssue> out;
    const QStringList raw=text.split(u'\n');
    QVector<Line> lines(raw.size());
    QVector<qsizetype> start(raw.size()+1,0);
    {
        FeLexer lexer(ix.script); LineState state=lexer.initialState();
        for(int i=0;i<raw.size();++i) {
            start[i+1]=start[i]+raw[i].size()+1;
            Line &l=lines[i]; l.text=raw[i]; if(l.text.endsWith(u'\r')) l.text.chop(1);
            l.begin=state; l.lex=lexer.lexLine(l.text,state); state=l.lex.end;
        }
    }
    auto offset=[&](int line,int column) { return start[line]+column; };
    auto issue=[&](int severity,const char *code,const QString &message,Range r) -> LintIssue & {
        out.append({severity,QString::fromLatin1(code),message,r,{}}); return out.last(); };
    auto rowRange=[&](int row) {
        const int line=ix.rows[row].line;
        const auto &sel=ix.symbols[ix.rows[row].symbol].selection;
        return Range{line,sel.column,line,sel.endColumn};
    };
    const bool hasIncludes=!ix.includes.isEmpty();

    // Names the file defines: identifiers ignore case, macros do not.
    QSet<QString> named, macros;
    for(const auto &s:ix.symbols) {
        if(s.kind==SymbolKind::Macro) macros.insert(s.name);
        else if(s.kind!=SymbolKind::Section && s.kind!=SymbolKind::Vertex && s.kind!=SymbolKind::Edge &&
                s.kind!=SymbolKind::Face && s.kind!=SymbolKind::Body) named.insert(s.name.toLower());
    }
    // The datafile lexer takes #define anywhere before read, and constraints
    // and boundaries may have names (`constraint tankout`, fe/vanetank-zero-thickness.fe).
    for(const auto &l:lines) {
        if(l.begin.region==Region::Read || l.begin.region==Region::Script) continue;
        const auto w=wordsOf(l);
        if(w.size()>=2 && w[0].kind==Tok::Macro && w[0].lower==u"#define") macros.insert(w[1].text);
        if(l.begin.region==Region::Header && w.size()>=2 && (w[0].lower==u"constraint" || w[0].lower==u"boundary") &&
           w[1].kind==Tok::Identifier) named.insert(w[1].lower);
    }
    auto known=[&](const QString &word) { return macros.contains(word) || named.contains(word.toLower()) || inAnyTable(word.toLower()); };

    // IDE-L01, IDE-L02 (quantity), IDE-L11: word by word.
    for(int i=0;i<lines.size();++i) {
        const Line &l=lines[i];
        const auto w=wordsOf(l);
        if(w.isEmpty() || l.lex.sectionLine) continue;
        const Region region=l.begin.region;
        if(region==Region::Read || region==Region::Script) {
            if(!ix.script && w[0].kind==Tok::Macro && w[0].lower==u"#define")
                issue(LintWarning,"IDE-L11","#define works only in the datafile header, not after read. Use a variable "
                      "(name := value) here.",Range{i,w[0].begin,i,w[0].end});
            continue;
        }
        if(FeLexer::isElementRegion(region)) {
            const Context ctx=region==Region::Vertices?Context::VertexAttr:region==Region::Edges?Context::EdgeAttr:
                              region==Region::Faces?Context::FaceAttr:Context::BodyAttr;
            for(int k=0;k<w.size();++k) {
                if(w[k].kind!=Tok::Identifier || known(w[k].text)) continue;
                const Range r{i,w[k].begin,i,w[k].end};
                if(k>0 && w[k-1].lower==u"quantity") {
                    if(!hasIncludes) issue(LintWarning,"IDE-L02",QString("Undefined quantity %1.").arg(w[k].text),r);
                    continue;
                }
                // A name in a `constraints a, b` or `boundary b` list.
                int j=k-1;
                while(j>0 && (w[j].text==u"," || w[j].kind==Tok::Identifier || w[j].kind==Tok::Number) &&
                      w[j].lower!=u"constraint" && w[j].lower!=u"constraints" && w[j].lower!=u"boundary") --j;
                if(j>=0 && (w[j].lower==u"constraint" || w[j].lower==u"constraints" || w[j].lower==u"boundary")) {
                    if(!hasIncludes) issue(LintError,"IDE-L02",QString("Undefined %1 %2.")
                        .arg(w[j].lower==u"boundary"?"boundary":"constraint",w[k].text),r);
                    continue;
                }
                const QStringList near=suggestions(w[k].text,ctx);
                QString message=QString("Unknown %1 attribute %2.").arg(kindWord(
                    region==Region::Vertices?SymbolKind::Vertex:region==Region::Edges?SymbolKind::Edge:
                    region==Region::Faces?SymbolKind::Face:SymbolKind::Body),w[k].text);
                if(!near.isEmpty()) message+=QString(" Closest datafile keyword: %1.").arg(near[0]);
                auto &is=issue(LintWarning,"IDE-L01",message,r);
                for(const auto &s:near.mid(0,3))
                    is.fixes.append({QString("Replace with %1").arg(s),{TextEdit{offset(i,w[k].begin),offset(i,w[k].end),s}}});
            }
            continue;
        }
        // Header: the first word of a statement. Block parts (`e1:`), spliced
        // and parenthesised continuations and lines after an operator are not
        // statements.
        if(region!=Region::Header || l.begin.spliced || l.begin.parenDepth>0 || l.begin.inBlockComment) continue;
        if(w[0].kind!=Tok::Identifier || known(w[0].text)) continue;
        if(w.size()>=2 && w[1].text==u":") continue;
        int prev=i-1; while(prev>=0 && wordsOf(lines[prev]).isEmpty()) --prev;
        if(prev>=0) {
            const auto pw=wordsOf(lines[prev]);
            if(pw.last().kind==Tok::Operator) continue;
        }
        const QStringList near=suggestions(w[0].text,Context::Header);
        QString message=QString("Unknown datafile keyword %1.").arg(w[0].text);
        if(!near.isEmpty()) message+=QString(" Closest datafile keyword: %1.").arg(near[0]);
        auto &is=issue(LintError,"IDE-L01",message,Range{i,w[0].begin,i,w[0].end});
        for(const auto &s:near.mid(0,3))
            is.fixes.append({QString("Replace with %1").arg(s),{TextEdit{offset(i,w[0].begin),offset(i,w[0].end),s}}});
    }
    if(ix.script) {
        std::stable_sort(out.begin(),out.end(),[](const LintIssue &a,const LintIssue &b) {
            return a.range.line!=b.range.line?a.range.line<b.range.line:a.range.column<b.range.column; });
        return out;
    }

    // IDE-L02 (constraint, boundary) and IDE-L03: references that resolve to
    // nothing. A file with #include may define them elsewhere.
    if(!hasIncludes) for(const auto &ref:ix.references) {
        if(ref.symbol>=0) continue;
        const QString name=text.mid(offset(ref.range.line,ref.range.column),ref.range.endColumn-ref.range.column);
        if(ref.role==u"use") {
            // Unresolved named uses are not recorded; numbered uses are constraint or boundary numbers.
            const auto w=wordsOf(lines[ref.range.line]);
            QString what=QStringLiteral("constraint");
            for(const auto &x:w) {
                if(x.begin>=ref.range.column) break;
                if(x.lower==u"boundary") what=QStringLiteral("boundary");
                else if(x.lower==u"constraint" || x.lower==u"constraints") what=QStringLiteral("constraint");
            }
            issue(LintError,"IDE-L02",QString("Undefined %1 %2.").arg(what,name),ref.range);
            continue;
        }
        const QString target=ref.role==u"tail" || ref.role==u"head" || ref.role==u"vertex"?QStringLiteral("vertex"):ref.role;
        int owner=-1;
        for(int r=0;r<ix.rows.size();++r) {
            const auto &def=ix.symbols[ix.rows[r].symbol].definition;
            if(ref.range.line>=def.line && ref.range.line<=def.endLine) { owner=r; break; }
        }
        QString label=name; if(label.startsWith(u'-') || label.startsWith(u'+')) label=label.mid(1);
        const QString message=owner<0?QString("%1 %2 is not defined in this file.").arg(capital(target),label):
            QString("%1 %2 uses %3 %4, which is not defined in this file.")
                .arg(capital(kindWord(ix.rows[owner].type))).arg(ix.rows[owner].label).arg(target,label);
        issue(LintError,"IDE-L03",message,ref.range);
    }

    // IDE-L04 duplicate labels and IDE-L08 skipped labels, per element type.
    for(SymbolKind type:{SymbolKind::Vertex,SymbolKind::Edge,SymbolKind::Face,SymbolKind::Body}) {
        QHash<int,int> first; QVector<int> labels; int firstRow=-1;
        for(int r=0;r<ix.rows.size();++r) {
            if(ix.rows[r].type!=type) continue;
            if(firstRow<0) firstRow=r;
            const int label=ix.rows[r].label;
            if(first.contains(label)) {
                issue(LintError,"IDE-L04",QString("%1 %2 is defined twice; the first is on line %3.")
                      .arg(capital(kindWord(type))).arg(label).arg(ix.rows[first[label]].line+1),rowRange(r));
                continue;
            }
            first.insert(label,r); labels<<label;
        }
        if(labels.isEmpty()) continue;
        std::sort(labels.begin(),labels.end());
        QVector<int> missing; int after=-1;
        for(int k=1;k<labels.size();++k) for(int m=labels[k-1]+1;m<labels[k];++m) { missing<<m; if(after<0) after=labels[k]; }
        if(missing.isEmpty() && labels[0]==1) continue;
        if(labels[0]>1) { QVector<int> low; for(int m=1;m<labels[0];++m) low<<m; missing=low+missing; if(after<0) after=labels[0]; }
        const QString noun=capital(kindWord(type));
        const QString plural=type==SymbolKind::Body?QStringLiteral("bodies"):kindWord(type)==u"vertex"?QStringLiteral("vertices"):kindWord(type)+u's';
        auto &is=issue(LintInfo,"IDE-L08",QString("%1 labels skip %2. The engine renumbers %3 on load unless it runs with -i.")
                       .arg(noun,labelRuns(missing),plural),rowRange(first.value(after,firstRow)));
        const auto plan=renumberSection(text,ix,type);
        if(plan.refusal.isEmpty() && !plan.edits.isEmpty()) is.fixes.append({QString("Renumber %1%2").arg(plural).arg(QChar(0x2026)),plan.edits});
    }

    // IDE-L05 broken face loops (card D), IDE-L07 edges used by no face.
    // Only soap film faces are closed edge loops; a string model's face and
    // body may be open where a constraint closes them (fe/slidestr.fe).
    const bool loops=ix.shape.representation==u"soapfilm";
    QSet<int> usedEdges; bool anyFace=false;
    for(int r=0;r<ix.rows.size();++r) {
        if(ix.rows[r].type!=SymbolKind::Face) continue;
        anyFace=true;
        for(int e:ix.rows[r].refs) usedEdges.insert(qAbs(e));
        if(!loops) continue;
        const auto loop=faceLoop(ix,r);
        if(loop.closed || loop.breakIndex<0) continue;
        const auto &refs=ix.rows[r].refs;
        bool defined=true;
        for(int e:refs) if(ix.findElement(SymbolKind::Edge,qAbs(e))<0) defined=false;
        if(!defined) continue;    // IDE-L03 reports it
        // The vertex where the loop breaks: the end of the edge before the break.
        const int prev=refs[(loop.breakIndex+refs.size()-1)%refs.size()];
        const auto pv=verticesOfEdge(ix,ix.findElement(SymbolKind::Edge,qAbs(prev)));
        const int at=pv.size()==2?(prev<0?pv[0]:pv[1]):0;
        // The reference token of the break.
        Range r0=rowRange(r);
        int seen=0;
        const auto &def=ix.symbols[ix.rows[r].symbol].definition;
        for(const auto &ref:ix.references) {
            if(ref.role==u"use" || ref.range.line<def.line || ref.range.line>def.endLine) continue;
            if(seen++==loop.breakIndex) { r0=ref.range; break; }
        }
        auto &is=issue(LintError,"IDE-L05",QString("Face %1 loop breaks at vertex %2. %3").arg(ix.rows[r].label).arg(at).arg(loop.why),r0);
        FeIndex probe=ix; probe.rows[r].refs[loop.breakIndex]=-refs[loop.breakIndex];
        if(faceLoop(probe,r).closed)
            is.fixes.append({QString("Change %1 to %2").arg(signedText(refs[loop.breakIndex]),signedText(-refs[loop.breakIndex])),
                             flipSignFix(text,ix,r,loop.breakIndex)});
        const auto reverse=reverseLoopFix(text,ix,r);
        if(!reverse.isEmpty()) is.fixes.append({QStringLiteral("Reverse the whole loop"),reverse});
    }
    if(anyFace && ix.shape.representation==u"soapfilm")
        for(int r=0;r<ix.rows.size();++r)
            if(ix.rows[r].type==SymbolKind::Edge && !usedEdges.contains(ix.rows[r].label))
                issue(LintInfo,"IDE-L07",QString("Edge %1 is used by no face.").arg(ix.rows[r].label),rowRange(r));

    // IDE-L06 bodies that do not close.
    if(loops) for(int r=0;r<ix.rows.size();++r) {
        if(ix.rows[r].type!=SymbolKind::Body) continue;
        bool defined=true;
        for(int f:ix.rows[r].refs) if(ix.findElement(SymbolKind::Face,qAbs(f))<0) defined=false;
        QString why;
        if(!defined || ix.rows[r].refs.isEmpty() || bodyCloses(ix,r,&why)) continue;
        issue(LintInfo,"IDE-L06",QString("Body %1 faces do not close. %2 That is normal where constraint content "
              "integrals stand in for the missing faces.").arg(ix.rows[r].label).arg(why),rowRange(r));
    }

    // IDE-L09 incomplete declaration blocks.
    for(const auto &s:ix.symbols) {
        if(s.kind!=SymbolKind::Constraint && s.kind!=SymbolKind::Boundary && s.kind!=SymbolKind::Quantity &&
           s.kind!=SymbolKind::MethodInstance) continue;
        const auto shape=blockShape(ix,text,s.definition.line);
        if(!shape.valid || shape.headerLine!=s.definition.line) continue;
        QStringList missing;
        const bool method=s.kind==SymbolKind::Quantity || s.kind==SymbolKind::MethodInstance;
        bool hasMethod=false;
        for(const auto &p:shape.parts) {
            if(p.name==u"method") { hasMethod=p.present; continue; }
            if(!p.present) missing<<p.name;
        }
        // A quantity without `method` is a compound (function:) or lists its
        // instances; only a named method has a shape to check.
        if(method && !hasMethod) continue;
        if(missing.isEmpty()) continue;
        issue(LintWarning,"IDE-L09",QString("%1 is missing %2. %3").arg(shape.title,missing.join(QStringLiteral(", ")),shape.help),s.selection);
    }

    // IDE-L10 hessian while a quantity's method has no Hessian.
    QStringList noHessian;
    for(const auto &s:ix.symbols) {
        if(s.kind!=SymbolKind::Quantity && s.kind!=SymbolKind::MethodInstance) continue;
        const QStringList words=s.value.simplified().split(u' ',Qt::SkipEmptyParts);
        for(int k=0;k+1<words.size();++k) if(words[k].compare(QStringLiteral("method"),Qt::CaseInsensitive)==0) {
            const auto *m=Authoring::findMethod(words[k+1]);
            if(m && !m->hessian) noHessian<<QString("%1 (%2)").arg(s.name,m->name);
        }
    }
    if(!noHessian.isEmpty()) for(int i=0;i<lines.size();++i) {
        const Region region=lines[i].begin.region;
        if(region!=Region::Read) continue;
        for(const auto &x:wordsOf(lines[i])) if(x.kind==Tok::Command && (x.lower==u"hessian" || x.lower==u"hessian_seek" || x.lower==u"solve"))
            issue(LintWarning,"IDE-L10",QString("%1 needs a Hessian from every energy, but %2 %3 none.")
                  .arg(x.text,noHessian.join(QStringLiteral(", ")),noHessian.size()==1?"has":"have"),Range{i,x.begin,i,x.end});
    }

    // IDE-L12 names that are a single letter or an Evolver keyword.
    for(const auto &s:ix.symbols) {
        if(s.kind!=SymbolKind::Parameter && s.kind!=SymbolKind::Quantity && s.kind!=SymbolKind::MethodInstance &&
           s.kind!=SymbolKind::Procedure && s.kind!=SymbolKind::Function && s.kind!=SymbolKind::Variable &&
           s.kind!=SymbolKind::ExtraAttribute) continue;
        // `target_tolerance := 1e-7` sets an internal variable: only a new
        // single-letter variable is a clash.
        if(s.kind==SymbolKind::Variable && s.name.size()>1) continue;
        const QString why=nameRefusal(s.name);
        if(!why.isEmpty()) issue(LintWarning,"IDE-L12",capital(why)+u'.',s.selection);
    }

    std::stable_sort(out.begin(),out.end(),[](const LintIssue &a,const LintIssue &b) {
        return a.range.line!=b.range.line?a.range.line<b.range.line:a.range.column<b.range.column; });
    return out;
}

}
