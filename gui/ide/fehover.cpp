// Editor workspace (D-238): see fehover.h.
#include "ide/fehover.h"
#include "ide/fekeywords.h"
#include "ide/felexer.h"
#include "ide/fetopology.h"
#include "authoring/methodcatalog.h"

#include <QMap>
#include <QRegularExpression>

namespace Ide {
namespace {

QString stripLine(QString t)
{
    if(t.endsWith(u'\r')) t.chop(1);
    const int comment=int(t.indexOf(u"//")); if(comment>=0) t.truncate(comment);
    return t;
}

QString firstWord(const QString &t)
{
    static const QRegularExpression word(QStringLiteral("^\\s*([A-Za-z_]\\w*)"));
    const auto m=word.match(t);
    return m.hasMatch()?m.captured(1).toLower():QString();
}

bool isHeaderWord(const QString &w)
{
    return w==u"constraint" || w==u"boundary" || w==u"quantity" || w==u"method_instance";
}

// `name:` part words on a line (not `:=`).
QStringList partsOn(const QString &t)
{
    static const QRegularExpression part(QStringLiteral("\\b([A-Za-z_]\\w*)\\s*:(?!=)"));
    QStringList out;
    for(auto it=part.globalMatch(t);it.hasNext();) out<<it.next().captured(1).toLower();
    return out;
}

bool belongs(const QString &t)
{
    if(t.trimmed().isEmpty()) return false;
    return !partsOn(t).isEmpty() || t[0].isSpace();
}

}

BlockShape blockShape(const FeIndex &ix,const QString &text,int line)
{
    BlockShape shape;
    const QStringList lines=text.split(u'\n');
    if(line<0 || line>=lines.size()) return shape;
    int firstSection=int(lines.size());
    for(const auto &s:ix.symbols) if(s.kind==SymbolKind::Section) { firstSection=s.definition.line; break; }
    if(line>=firstSection) return shape;
    // Up to the header line; the caret's own line may still be empty.
    int head=-1;
    for(int i=line;i>=0;--i) {
        const QString t=stripLine(lines[i]);
        if(isHeaderWord(firstWord(t))) { head=i; break; }
        if(i==line && t.trimmed().isEmpty()) continue;
        if(!belongs(t)) break;
    }
    if(head<0) return shape;
    int end=head;
    QStringList present;
    present<<partsOn(stripLine(lines[head]));
    for(int i=head+1;i<firstSection && i<lines.size();++i) {
        const QString t=stripLine(lines[i]);
        if(!(belongs(t) || (i==line && t.trimmed().isEmpty()))) break;
        if(isHeaderWord(firstWord(t))) break;
        present<<partsOn(t); end=i;
    }
    shape.valid=true; shape.headerLine=head; shape.endLine=end;
    const int dim=ix.shape.spaceDimension;
    const QString header=stripLine(lines[head]).simplified();
    const QStringList words=header.split(u' ',Qt::SkipEmptyParts);
    const QString kind=words.value(0).toLower();
    auto add=[&](const QString &name) { shape.parts.append({name,present.contains(name)}); };
    if(kind==u"constraint") {
        shape.title=header.section(u' ',0,1);
        const bool function=present.contains(QStringLiteral("function"));
        shape.parts.append({function?QStringLiteral("function"):QStringLiteral("formula"),
                            present.contains(QStringLiteral("formula")) || function});
        // doc/constrnt.htm: in the string model each integrand is a single
        // component evaluated on vertices (fe/slidestr.fe has c1 only).
        const int components=ix.shape.representation==u"string"?1:dim;
        if(present.contains(QStringLiteral("energy"))) for(int i=1;i<=components;++i) add(QString("e%1").arg(i));
        if(present.contains(QStringLiteral("content"))) for(int i=1;i<=components;++i) add(QString("c%1").arg(i));
        shape.help=components==1 && dim!=1?
            QStringLiteral("Needs formula: (the level set). In the string model, optional energy: and content: "
                           "have a single component, e1 and c1."):
            QString("Needs formula: (the level set). Optional energy: and content: need one component per "
                    "dimension (%1 here), e1..e%1 and c1..c%1.").arg(dim);
    } else if(kind==u"boundary") {
        int k=1;
        for(int i=0;i+1<words.size();++i) if(words[i].toLower()==u"parameters") k=words[i+1].toInt();
        shape.title=QString("boundary %1 parameters %2").arg(words.value(1)).arg(k);
        for(int i=1;i<=dim;++i) add(QString("x%1").arg(i));
        shape.help=QString("Needs one xi line per space dimension (%1 here). Parameters are p1%2p%3 (k = %3). "
                           "Optional energy: and content: need one component per dimension.")
                       .arg(dim).arg(QChar(0x2026)).arg(k);
    } else {
        shape.title=words.mid(0,2).join(u' ');
        QString method;
        for(int i=0;i+1<words.size();++i) if(words[i].toLower()==u"method") method=words[i+1];
        const auto *m=method.isEmpty()?nullptr:Authoring::findMethod(method);
        shape.parts.append({QStringLiteral("method"),m!=nullptr});
        if(m) {
            if(m->scalarIntegrand()) add(QStringLiteral("scalar_integrand"));
            if(m->vectorIntegrand()) { add(QStringLiteral("vector_integrand")); for(int i=1;i<=Authoring::vectorComponents(dim);++i) add(QString("q%1").arg(i)); }
            if(m->formIntegrand()) { add(QStringLiteral("form_integrand")); for(int i=1;i<=Authoring::formComponents(dim);++i) add(QString("q%1").arg(i)); }
            shape.help=m->integrandSummary(dim);
        } else shape.help=method.isEmpty()?QStringLiteral("Name a method from the catalog after method."):
                                             "No method named "+method+" in the engine's table.";
    }
    return shape;
}


// --- Task 16: hover records (plan 5.5) -------------------------------------

namespace {

const QChar arrowChar(0x2192), minusChar(0x2212);

QString signedLabel(int ref,bool plus=false)
{
    return ref<0?QString(minusChar)+QString::number(-ref):(plus?QStringLiteral("+"):QString())+QString::number(ref);
}

QString kindWord(SymbolKind k)
{
    switch(k) {
    case SymbolKind::Parameter: return QStringLiteral("parameter");
    case SymbolKind::Macro: return QStringLiteral("macro");
    case SymbolKind::Constraint: return QStringLiteral("constraint");
    case SymbolKind::Boundary: return QStringLiteral("boundary");
    case SymbolKind::Quantity: return QStringLiteral("quantity");
    case SymbolKind::MethodInstance: return QStringLiteral("method instance");
    case SymbolKind::ExtraAttribute: return QStringLiteral("extra attribute");
    case SymbolKind::Procedure: return QStringLiteral("procedure");
    case SymbolKind::Function: return QStringLiteral("function");
    case SymbolKind::Variable: return QStringLiteral("variable");
    case SymbolKind::Vertex: return QStringLiteral("vertex");
    case SymbolKind::Edge: return QStringLiteral("edge");
    case SymbolKind::Face: return QStringLiteral("face");
    case SymbolKind::Body: return QStringLiteral("body");
    default: return {};
    }
}

int rowOfSymbol(const FeIndex &ix,int symbol)
{
    for(int r=0;r<ix.rows.size();++r) if(ix.rows[r].symbol==symbol) return r;
    return -1;
}

int rowAtLine(const FeIndex &ix,int line)
{
    for(int r=0;r<ix.rows.size();++r) {
        const auto &d=ix.symbols[ix.rows[r].symbol].definition;
        if(line>=d.line && line<=d.endLine) return r;
    }
    return -1;
}

// Position of reference `ref` among the element references of its row.
int refPosition(const FeIndex &ix,int row,int ref)
{
    const auto &d=ix.symbols[ix.rows[row].symbol].definition;
    int k=0;
    for(int r=0;r<ix.references.size();++r) {
        const auto &x=ix.references[r];
        if(x.role==u"use" || x.range.line<d.line || x.range.line>d.endLine) continue;
        if(r==ref) return k;
        ++k;
    }
    return -1;
}

bool edgeEnds(const FeIndex &ix,int signedEdge,int *start,int *end)
{
    const auto v=verticesOfEdge(ix,ix.findElement(SymbolKind::Edge,qAbs(signedEdge)));
    if(v.size()!=2) return false;
    *start=signedEdge<0?v[1]:v[0]; *end=signedEdge<0?v[0]:v[1];
    return true;
}

QString lineText(int line) { return QString("line %1").arg(line+1); }

QString attributesText(const ElementRow &row)
{
    QStringList a=row.attributes; a.removeDuplicates();
    return a.isEmpty()?QStringLiteral("none"):a.join(u' ');
}

QString topicExcerpt(const Topic &t,int cap=320)
{
    QString text=t.text;
    if(text.startsWith(t.title,Qt::CaseInsensitive)) text=text.mid(t.title.size()).trimmed();
    return text.size()>cap?text.left(cap-1)+QChar(0x2026):text;
}

const QStringList elementFooter{QStringLiteral("Go to definition|F12"),QStringLiteral("Find references|Shift+F12"),
                                QStringLiteral("Show in viewport|Alt+V")};

}

QString keywordAt(const QString &text,bool script,int line,int column)
{
    const QStringList lines=text.split(u'\n');
    if(line<0 || line>=lines.size()) return {};
    auto strip=[](QString t) { if(t.endsWith(u'\r')) t.chop(1); return t; };
    FeLexer lexer(script); LineState state=lexer.initialState();
    for(int i=0;i<line;++i) state=lexer.lexLine(strip(lines[i]),state).end;
    const QString t=strip(lines[line]);
    for(const auto &tok:lexer.lexLine(t,state).tokens) {
        if(column<tok.begin || column>tok.begin+tok.length) continue;
        if(tok.kind==Tok::Keyword || tok.kind==Tok::Attribute || tok.kind==Tok::Command || tok.kind==Tok::SectionWord ||
           tok.kind==Tok::MathFunction || tok.kind==Tok::Identifier)
            return t.mid(tok.begin,tok.length).toLower();
    }
    return {};
}

HoverRecord hoverAt(const FeIndex &ix,const QString &text,int line,int column,const ManualIndex *manual,
                    bool inSync,const QString &sessionValue)
{
    HoverRecord h;
    int ref=-1, sym=-1;
    for(int r=0;r<ix.references.size();++r)
        if(ix.references[r].symbol>=0 && rangeContains(ix.references[r].range,line,column)) { ref=r; sym=ix.references[r].symbol; break; }
    if(sym<0) for(int s=0;s<ix.symbols.size();++s)
        if(ix.symbols[s].kind!=SymbolKind::Section && rangeContains(ix.symbols[s].selection,line,column)) { sym=s; break; }
    auto session=[&] { if(inSync && !sessionValue.isEmpty()) h.rows.append({QStringLiteral("Session"),sessionValue}); };

    if(sym>=0) {
        const Symbol &s=ix.symbols[sym];
        h.valid=true; h.range=ref>=0?ix.references[ref].range:s.selection;
        const int row=rowOfSymbol(ix,sym);
        if(row>=0) {
            h.kind=QStringLiteral("element"); h.footerActions=elementFooter;
            const auto &er=ix.rows[row];
            const bool reversed=ref>=0 && ix.references[ref].negative;
            h.title=kindWord(er.type)+u' '+s.name;
            h.subtitle=lineText(s.selection.line)+(ref<0?QString():reversed?QStringLiteral(" · used reversed here"):QStringLiteral(" · used here"));
            if(er.type==SymbolKind::Edge) {
                const auto v=verticesOfEdge(ix,row);
                if(v.size()==2) h.title+=QString("  %1 %2 %3").arg(v[0]).arg(arrowChar).arg(v[1]);
                // The use under the caret, in its face's loop.
                const int face=ref>=0?rowAtLine(ix,ix.references[ref].range.line):-1;
                if(face>=0 && ix.rows[face].type==SymbolKind::Face) {
                    const auto &refs=ix.rows[face].refs;
                    const int k=refPosition(ix,face,ref);
                    int a=0,b=0;
                    if(k>=0 && k<refs.size() && edgeEnds(ix,refs[k],&a,&b)) {
                        QString value=QString("%1 runs vertex %2 %3 vertex %4").arg(signedLabel(refs[k])).arg(a).arg(arrowChar).arg(b);
                        int state=1;
                        const int next=(k+1)%refs.size(), prev=(k+int(refs.size())-1)%refs.size();
                        int na=0,nb=0,pa=0,pb=0;
                        if(edgeEnds(ix,refs[prev],&pa,&pb) && pb!=a) {
                            value+=QString(", but the edge before it, %1, ends at vertex %2").arg(signedLabel(refs[prev])).arg(pb); state=-1;
                        } else if(edgeEnds(ix,refs[next],&na,&nb)) {
                            if(na!=b) { value+=QString(" but edge %1 starts at vertex %2").arg(signedLabel(refs[next])).arg(na); state=-1; }
                            else if(next==0) value+=QString(" and closes the loop at vertex %1").arg(b);
                            else value+=QString(" and meets edge %1").arg(signedLabel(refs[next]));
                        }
                        h.rows.append({"In face "+QString::number(ix.rows[face].label),value,state});
                    }
                }
                QStringList also;
                for(int r:ix.referencesTo(sym)) {
                    if(r==ref || ix.references[r].role!=u"edge") continue;
                    const int f=rowAtLine(ix,ix.references[r].range.line); if(f<0) continue;
                    const int sign=ix.references[r].negative?-1:1;
                    int a=0,b=0; edgeEnds(ix,sign*er.label,&a,&b);
                    also<<QString("face %1 as %2 (%3 %4 %5)").arg(ix.rows[f].label).arg(signedLabel(sign*er.label,true))
                              .arg(a).arg(arrowChar).arg(b);
                }
                if(!also.isEmpty()) h.rows.append({ref>=0?QStringLiteral("Also used"):QStringLiteral("Used"),also.join(QStringLiteral("; "))});
            } else if(er.type==SymbolKind::Vertex) {
                h.rows.append({QStringLiteral("Row"),s.detail});
                QStringList edges;
                for(int r:ix.referencesTo(sym)) {
                    const int e=rowAtLine(ix,ix.references[r].range.line);
                    if(e>=0 && ix.rows[e].type==SymbolKind::Edge) edges<<QString("edge %1 (%2)").arg(ix.rows[e].label).arg(ix.references[r].role);
                }
                h.rows.append({QStringLiteral("Edges"),edges.isEmpty()?QStringLiteral("none"):edges.join(QStringLiteral(", "))});
            } else if(er.type==SymbolKind::Face) {
                const auto loop=faceLoop(ix,row);
                h.title+=QStringLiteral("  ")+chainText(loop.vertices);
                h.rows.append({QStringLiteral("Loop"),loop.closed?QStringLiteral("closed"):loop.why,loop.closed?1:-1});
                QStringList bodies;
                for(int r:ix.referencesTo(sym)) {
                    const int b=rowAtLine(ix,ix.references[r].range.line);
                    if(b>=0 && ix.rows[b].type==SymbolKind::Body)
                        bodies<<QString("body %1 as %2").arg(ix.rows[b].label).arg(signedLabel((ix.references[r].negative?-1:1)*er.label,true));
                }
                if(!bodies.isEmpty()) h.rows.append({QStringLiteral("In bodies"),bodies.join(QStringLiteral("; "))});
            } else if(er.type==SymbolKind::Body) {
                QString why; const bool closed=bodyCloses(ix,row,&why);
                h.rows.append({QStringLiteral("Faces"),QString::number(er.refs.size())});
                h.rows.append({QStringLiteral("Closure"),closed?QStringLiteral("every edge is used once in each direction"):why,closed?1:-1});
            }
            h.rows.append({QStringLiteral("Attributes"),attributesText(er)});
            session();
            return h;
        }
        h.kind=s.kind==SymbolKind::Macro?QStringLiteral("macro"):QStringLiteral("symbol");
        h.title=s.kind==SymbolKind::Constraint || s.kind==SymbolKind::Boundary?kindWord(s.kind)+u' '+s.name:s.name;
        h.subtitle=kindWord(s.kind)+QStringLiteral(" · ")+lineText(s.definition.line);
        h.footerActions={QStringLiteral("Go to definition|F12"),QStringLiteral("Find references|Shift+F12")};
        if(s.kind==SymbolKind::Macro) {
            // The expansion text only: nothing is computed (IDE-2).
            h.rows.append({QStringLiteral("Expands to"),s.value});
            return h;
        }
        if(s.kind==SymbolKind::Parameter) h.rows.append({QStringLiteral("Declared"),"= "+s.value});
        else if(s.kind==SymbolKind::Constraint || s.kind==SymbolKind::Boundary) {
            if(!s.value.isEmpty()) h.rows.append({QStringLiteral("Formula"),s.value});
            if(!s.detail.isEmpty()) h.rows.append({QStringLiteral("Comment"),s.detail});
            QMap<QString,int> users;
            for(int r:ix.referencesTo(sym)) {
                const int e=rowAtLine(ix,ix.references[r].range.line);
                if(e>=0) ++users[kindWord(ix.rows[e].type)];
            }
            QStringList u; for(auto it=users.cbegin();it!=users.cend();++it) u<<QString("%1 %2").arg(it.value()).arg(it.key());
            h.rows.append({QStringLiteral("Used by"),u.isEmpty()?QStringLiteral("nothing"):u.join(QStringLiteral(", "))});
        } else if(s.kind==SymbolKind::Quantity || s.kind==SymbolKind::MethodInstance) {
            h.rows.append({QStringLiteral("Declared"),s.value});
        } else {
            if(!s.detail.isEmpty()) h.rows.append({s.kind==SymbolKind::Variable?QStringLiteral("Value"):QStringLiteral("Comment"),s.detail});
            h.rows.append({QStringLiteral("Uses"),QString::number(ix.referencesTo(sym).size())});
        }
        session();
        return h;
    }

    // Keywords and methods: the manual and the method catalog.
    const QString word=keywordAt(text,ix.script,line,column);
    if(word.isEmpty()) return h;
    if(const auto *m=Authoring::findMethod(word)) {
        h.valid=true; h.kind=QStringLiteral("method"); h.title=m->name;
        h.subtitle=QStringLiteral("quantity method · ")+m->element;
        h.rows.append({QStringLiteral("Gradient"),m->gradient?QStringLiteral("yes"):QStringLiteral("no"),m->gradient?1:-1});
        h.rows.append({QStringLiteral("Hessian"),m->hessian?QStringLiteral("yes"):QStringLiteral("no: hessian and saddle cannot use it"),m->hessian?1:2});
        const QString needs=m->integrandSummary(ix.shape.spaceDimension);
        if(!needs.isEmpty()) h.rows.append({QStringLiteral("Needs"),needs});
        if(manual) if(const Topic *t=manual->find(word)) { h.manualAnchor=t->file+u'#'+t->anchor; }
        return h;
    }
    const Topic *t=manual?manual->find(word):nullptr;
    if(!t) return h;
    h.valid=true; h.kind=QStringLiteral("keyword");
    h.title=word;
    for(Context c:{Context::Read,Context::Header,Context::VertexAttr,Context::EdgeAttr,Context::FaceAttr,Context::BodyAttr,
                   Context::ConstraintBlock,Context::BoundaryBlock,Context::QuantityDecl,Context::MethodInstanceDecl})
        if(const auto k=lookup(word,c)) { h.subtitle=k->kind==u"attr"?QStringLiteral("attribute"):k->kind==u"part"?QStringLiteral("block part"):
                                                       k->kind==u"command"?QStringLiteral("command"):QStringLiteral("keyword"); break; }
    if(h.subtitle.isEmpty()) h.subtitle=QStringLiteral("manual");
    h.rows.append({QString(),topicExcerpt(*t)});
    // A requirement the manual states, checked against this file (card I).
    if(word==u"hessian" || word==u"saddle" || word==u"hessian_seek" || word==u"solve" || word==u"ritz" || word==u"eigenprobe") {
        static const QRegularExpression method(QStringLiteral("\\bmethod\\s+(\\w+)"),QRegularExpression::CaseInsensitiveOption);
        for(const auto &s:ix.symbols) {
            if(s.kind!=SymbolKind::Quantity && s.kind!=SymbolKind::MethodInstance) continue;
            const auto mm=method.match(s.value);
            const auto *m=mm.hasMatch()?Authoring::findMethod(mm.captured(1)):nullptr;
            if(m && !m->hessian)
                h.rows.append({QString(),QString("%1 %2 uses %3, which has no Hessian.").arg(kindWord(s.kind),s.name,m->name),2});
        }
    }
    h.manualAnchor=t->file+u'#'+t->anchor;
    h.footerActions={QString("Open %1 in Help|F1").arg(h.manualAnchor)};
    h.range=Range{line,column,line,column};
    return h;
}

}
