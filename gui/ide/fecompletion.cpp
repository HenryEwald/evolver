// Editor workspace (D-238): see fecompletion.h. Slots follow plan 5.4: the
// region, the row's token position and the previous word decide what the
// caret expects.
#include "ide/fecompletion.h"
#include "ide/fekeywords.h"
#include "ide/felexer.h"
#include "ide/fetopology.h"
#include "authoring/methodcatalog.h"

#include <QHash>
#include <QJsonObject>

#include <algorithm>

namespace Ide {
namespace {

bool identChar(QChar c) { return c.isLetterOrNumber() || c==u'_'; }
bool digits(const QString &s) { return !s.isEmpty() && std::all_of(s.begin(),s.end(),[](QChar c) { return c.isDigit(); }); }

struct Word { QString text, lower; Tok kind; int begin, end; };

QString elementName(Region r)
{
    return r==Region::Vertices?QStringLiteral("vertex"):r==Region::Edges?QStringLiteral("edge"):
           r==Region::Faces?QStringLiteral("face"):QStringLiteral("body");
}

const Symbol *blockAt(const FeIndex &ix,int line)
{
    for(const auto &s:ix.symbols) {
        if(s.kind!=SymbolKind::Constraint && s.kind!=SymbolKind::Boundary && s.kind!=SymbolKind::Quantity &&
           s.kind!=SymbolKind::MethodInstance) continue;
        if(line>=s.definition.line && line<=s.definition.endLine) return &s;
    }
    return nullptr;
}

}

CompletionContext detectContext(const QString &text,const FeIndex &ix,int line,int column)
{
    CompletionContext c{QString(),QString(),column,column,QString()};
    const QStringList lines=text.split(u'\n');
    if(line<0 || line>=lines.size()) return c;
    auto strip=[](QString t) { if(t.endsWith(u'\r')) t.chop(1); return t; };
    FeLexer lexer(ix.script); LineState state=lexer.initialState();
    for(int i=0;i<line;++i) state=lexer.lexLine(strip(lines[i]),state).end;
    const QString t=strip(lines[line]);
    column=qBound(0,column,int(t.size()));
    const auto lexed=lexer.lexLine(t,state);
    Region region=lexed.sectionLine?lexed.end.region:state.region;

    QVector<Word> words;
    for(const auto &tok:lexed.tokens) {
        if(tok.kind==Tok::Comment && column>tok.begin && column<=tok.begin+tok.length) {
            c.contextName=QStringLiteral("comment"); return c;
        }
        // Inside a string: a file name after read or #include.
        if((tok.kind==Tok::String || tok.kind==Tok::Invalid) && t[tok.begin]==u'"' && column>tok.begin &&
           (column<tok.begin+tok.length || (tok.kind==Tok::Invalid && column==tok.begin+tok.length))) {
            const QString before=words.isEmpty()?QString():words.last().lower;
            if(before==u"read" || before==u"#include") {
                c.expecting=QStringLiteral("file"); c.contextName=QStringLiteral("file");
                c.replaceBegin=tok.begin+1;
                c.replaceEnd=tok.kind==Tok::String?tok.begin+tok.length-1:tok.begin+tok.length;
                c.prefix=t.mid(tok.begin+1,column-tok.begin-1);
            }
            return c;
        }
        if(tok.kind==Tok::Space || tok.kind==Tok::Comment) continue;
        const QString s=t.mid(tok.begin,tok.length);
        words.append({s,s.toLower(),tok.kind,tok.begin,tok.begin+tok.length});
    }
    int b=column; while(b>0 && identChar(t[b-1])) --b;
    int e=column; while(e<t.size() && identChar(t[e])) ++e;
    c.prefix=t.mid(b,column-b); c.replaceBegin=b; c.replaceEnd=e;
    QVector<Word> before; for(const auto &w:words) if(w.end<=b) before.append(w);
    const QString prev=before.isEmpty()?QString():before.last().lower;
    if(lexed.sectionLine && before.isEmpty()) { c.contextName=QStringLiteral("section"); return c; }

    if(region==Region::Read || region==Region::Script) {
        c.contextName=region==Region::Read?QStringLiteral("read"):QStringLiteral("script");
        if(!digits(c.prefix)) c.expecting=QStringLiteral("command");
        return c;
    }
    if(region==Region::Header) {
        const QString first=before.isEmpty()?QString():before.first().lower;
        if(prev==u"method" && (first==u"quantity" || first==u"method_instance")) {
            c.contextName=first==u"quantity"?QStringLiteral("quantity_decl"):QStringLiteral("method_instance_decl");
            c.expecting=QStringLiteral("method"); return c;
        }
        if(first==u"quantity" && before.size()>=2) { c.contextName=QStringLiteral("quantity_decl"); c.expecting=QStringLiteral("keyword"); return c; }
        if(first==u"method_instance" && before.size()>=2) { c.contextName=QStringLiteral("method_instance_decl"); c.expecting=QStringLiteral("keyword"); return c; }
        if((first==u"constraint" || first==u"boundary") && before.size()>=2) {
            c.contextName=first==u"constraint"?QStringLiteral("constraint_block"):QStringLiteral("boundary_block");
            c.expecting=QStringLiteral("keyword"); return c;
        }
        if(const Symbol *block=blockAt(ix,line); block && line>block->definition.line && before.isEmpty()) {
            c.contextName=block->kind==SymbolKind::Constraint?QStringLiteral("constraint_block"):
                          block->kind==SymbolKind::Boundary?QStringLiteral("boundary_block"):
                          block->kind==SymbolKind::Quantity?QStringLiteral("quantity_decl"):QStringLiteral("method_instance_decl");
            c.expecting=QStringLiteral("keyword"); return c;
        }
        c.contextName=QStringLiteral("header");
        if(before.isEmpty() && !digits(c.prefix)) c.expecting=QStringLiteral("keyword");
        return c;
    }
    // Element sections.
    const QString element=elementName(region);
    c.contextName=element+QStringLiteral("_attr");
    if(lexed.rowStart && before.isEmpty()) return c;       // typing the label
    bool constraintList=false;
    for(int i=int(before.size())-1;i>=0;--i) {
        if(before[i].text==u"," || (before[i].kind==Tok::Number && digits(before[i].text))) continue;
        constraintList=(before[i].lower==u"constraint" || before[i].lower==u"constraints") && i<before.size()-1 &&
                       before.last().text==u",";
        break;
    }
    if(prev==u"constraint" || prev==u"constraints" || constraintList) { c.expecting=QStringLiteral("number:constraint"); return c; }
    if(prev==u"boundary") { c.expecting=QStringLiteral("number:boundary"); return c; }
    if(prev==u"quantity" || prev==u"method") { c.expecting=QStringLiteral("name:quantity"); return c; }
    if(lexed.rowStart && region!=Region::Vertices) {
        int refs=0; bool allRefs=true;
        for(int i=1;i<before.size();++i) {
            if(before[i].text==u"-" || before[i].text==u"+") continue;
            if(before[i].kind==Tok::Number && digits(before[i].text)) ++refs; else { allRefs=false; break; }
        }
        const bool numeric=c.prefix.isEmpty() || digits(c.prefix);
        if(allRefs && numeric && (region!=Region::Edges || refs<2)) {
            c.expecting=region==Region::Edges?QStringLiteral("ref:vertex"):
                        region==Region::Faces?(ix.shape.representation==u"simplex"?QStringLiteral("ref:vertex"):QStringLiteral("ref:edge")):
                        QStringLiteral("ref:face");
            return c;
        }
    }
    if(!digits(c.prefix)) c.expecting=QStringLiteral("attribute:")+element;
    return c;
}

QVector<CompletionItem> complete(const CompletionContext &c,const FeIndex &ix,const QJsonArray &engineSymbols,
                                 const QStringList &files)
{
    QVector<CompletionItem> items;
    QHash<QString,int> order;                 // curated contexts.csv order of rank 0 keywords
    QHash<QString,int> seen;                  // lower label -> item index
    const QString filter=c.prefix.toLower();
    auto matches=[&](QString label) {
        if(label.startsWith(u'-')) label=label.mid(1);
        return filter.isEmpty() || label.toLower().startsWith(filter);
    };
    auto add=[&](const QString &label,const QString &insert,const QString &tag,const QString &detail,
                 const QString &anchor,int rank) {
        if(!matches(label)) return;
        const QString key=label.toLower();
        if(seen.contains(key)) return;      // the lower rank was added first
        seen.insert(key,int(items.size()));
        items.append({label,insert,tag,detail,anchor,rank});
    };
    auto contextRows=[&](Context ctx,const QString &tagFor,const QString &detail) {
        int n=0;
        for(const auto &k:keywords(ctx)) {
            const bool part=k.kind==u"part";
            order.insert(k.keyword,n++);
            add(k.keyword,k.keyword+(part?QStringLiteral(":"):QString()),tagFor.isEmpty()?(k.kind==u"attr"?QStringLiteral("attr"):QStringLiteral("kw")):tagFor,
                detail,k.manualAnchor,0);
        }
    };
    const int dim=ix.shape.spaceDimension;
    const QString &x=c.expecting;
    if(x==u"keyword") {
        const auto ctx=contextFromName(c.contextName).value_or(Context::Header);
        contextRows(ctx,{},c.contextName==u"header"?QStringLiteral("datafile keyword"):QString(c.contextName).replace(u'_',u' '));
        if(ctx==Context::ConstraintBlock || ctx==Context::BoundaryBlock) {
            // e1..eN, c1..cN (constraint) and x1..xN (boundary) for this dimension.
            const QStringList letters=ctx==Context::ConstraintBlock?QStringList{"e","c"}:QStringList{"x"};
            for(const auto &l:letters) for(int i=1;i<=dim;++i)
                add(l+QString::number(i),l+QString::number(i)+u':',QStringLiteral("kw"),
                    QString("component %1 of %2").arg(i).arg(dim),QString(),0);
        }
        if(ctx==Context::Header) for(const auto &w:tableWords(KeywordTable::Datafile))
            add(w,w,QStringLiteral("kw"),QStringLiteral("datafile keyword"),QString(),3);
    } else if(x.startsWith(u"attribute:")) {
        const QString element=x.mid(10);
        const Context ctx=element==u"vertex"?Context::VertexAttr:element==u"edge"?Context::EdgeAttr:
                          element==u"face"?Context::FaceAttr:Context::BodyAttr;
        contextRows(ctx,QStringLiteral("attr"),element+QStringLiteral(" attribute"));
        for(const auto &s:ix.symbols) {
            if(s.kind!=SymbolKind::ExtraAttribute) continue;
            const QString of=s.detail.section(u' ',0,0);
            if(of==element || (element==u"face" && of==u"facet"))
                add(s.name,s.name,QStringLiteral("user"),"extra attribute ("+s.detail.section(u' ',1)+u')',QString(),1);
        }
    } else if(x==u"ref:vertex" || x==u"ref:edge" || x==u"ref:face") {
        const SymbolKind kind=x==u"ref:vertex"?SymbolKind::Vertex:x==u"ref:edge"?SymbolKind::Edge:SymbolKind::Face;
        const bool negatives=kind!=SymbolKind::Vertex;
        const QChar arrow(0x2192);
        for(int r=0;r<ix.rows.size();++r) {
            const auto &row=ix.rows[r];
            if(row.type!=kind) continue;
            QString detail, reverse;
            if(kind==SymbolKind::Vertex) detail=ix.symbols[row.symbol].detail;
            else if(kind==SymbolKind::Edge && row.refs.size()>=2) {
                detail=QString("%1%2%3").arg(row.refs[0]).arg(arrow).arg(row.refs[1]);
                reverse=QString("%1%2%3").arg(row.refs[1]).arg(arrow).arg(row.refs[0]);
            } else if(kind==SymbolKind::Face) {
                const auto loop=faceLoop(ix,r);
                detail=chainText(loop.vertices);
                auto back=loop.vertices; std::reverse(back.begin(),back.end());
                reverse=chainText(back);
            }
            const QString label=QString::number(row.label);
            add(label,label,QStringLiteral("element"),detail,QString(),1);
            if(negatives) add(u'-'+label,u'-'+label,QStringLiteral("element"),reverse,QString(),1);
        }
    } else if(x==u"number:constraint" || x==u"number:boundary") {
        const SymbolKind kind=x==u"number:constraint"?SymbolKind::Constraint:SymbolKind::Boundary;
        for(const auto &s:ix.symbols) if(s.kind==kind) {
            QString detail=s.detail;
            if(!s.value.isEmpty()) detail+=(detail.isEmpty()?QString():QStringLiteral(" "))+u'('+s.value+u')';
            add(s.name,s.name,kind==SymbolKind::Constraint?QStringLiteral("constraint"):QStringLiteral("boundary"),detail,QString(),1);
        }
    } else if(x==u"name:quantity") {
        for(const auto &s:ix.symbols) if(s.kind==SymbolKind::Quantity || s.kind==SymbolKind::MethodInstance)
            add(s.name,s.name,QStringLiteral("quantity"),s.value,QString(),1);
    } else if(x==u"method") {
        for(const auto &m:Authoring::methodCatalog()) {
            QString marks;
            if(m.gradient) marks+=QChar(0x2207);
            if(m.hessian) marks+=u'H';
            add(m.name,m.name,QStringLiteral("method"),m.element.toUpper()+(marks.isEmpty()?QString():u' '+marks),
                QString(),0);
        }
    } else if(x==u"command") {
        contextRows(Context::Read,QStringLiteral("kw"),QStringLiteral("command"));
        for(const auto &s:ix.symbols) {
            QString tag;
            switch(s.kind) {
            case SymbolKind::Procedure: case SymbolKind::Function: tag=QStringLiteral("proc"); break;
            case SymbolKind::Parameter: case SymbolKind::Variable: tag=QStringLiteral("param"); break;
            case SymbolKind::Quantity: case SymbolKind::MethodInstance: tag=QStringLiteral("quantity"); break;
            case SymbolKind::Macro: tag=QStringLiteral("macro"); break;
            case SymbolKind::ExtraAttribute: tag=QStringLiteral("attr"); break;
            default: break;
            }
            if(!tag.isEmpty()) add(s.name,s.name,tag,s.detail.isEmpty()?s.value:s.detail,QString(),1);
        }
        for(const auto &v:engineSymbols) {
            const auto o=v.toObject(); const QString kind=o.value("kind").toString();
            const QString tag=kind==u"procedure" || kind==u"function"?QStringLiteral("proc"):
                              kind==u"variable"?QStringLiteral("param"):kind==u"quantity" || kind==u"method_instance"?
                              QStringLiteral("quantity"):kind==u"constraint"?QStringLiteral("constraint"):
                              kind==u"boundary"?QStringLiteral("boundary"):QStringLiteral("user");
            add(o.value("name").toString(),o.value("name").toString(),tag,"session "+kind,QString(),2);
        }
        for(auto table:{KeywordTable::Command,KeywordTable::Toggle,KeywordTable::MathFunction,KeywordTable::MathFunction2,
                        KeywordTable::Internal})
            for(const auto &w:tableWords(table))
                add(w,w,QStringLiteral("kw"),table==KeywordTable::Toggle?QStringLiteral("toggle"):
                    table==KeywordTable::Internal?QStringLiteral("internal variable"):
                    table==KeywordTable::Command?QStringLiteral("command"):QStringLiteral("math function"),QString(),3);
    } else if(x==u"file") {
        for(const auto &f:files) add(f,f,QStringLiteral("file"),QString(),QString(),0);
    }
    // Rank, then the curated order of the context rows, then edit distance,
    // then the alphabet (plan 5.4).
    std::stable_sort(items.begin(),items.end(),[&](const CompletionItem &a,const CompletionItem &b) {
        if(a.rank!=b.rank) return a.rank<b.rank;
        if(a.rank==0) {
            const int oa=order.value(a.label.toLower(),1<<20), ob=order.value(b.label.toLower(),1<<20);
            if(oa!=ob) return oa<ob;
        }
        const int da=editDistance(c.prefix,a.label), db=editDistance(c.prefix,b.label);
        if(da!=db) return da<db;
        return a.label.compare(b.label,Qt::CaseInsensitive)<0;
    });
    return items;
}

}
