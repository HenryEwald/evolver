// Editor workspace Task 18 (D-238): see idenavigation.h.
#include "ide/idenavigation.h"
#include "ide/fetopology.h"

#include <QRegularExpression>
#include <climits>

namespace Ide {

bool LocationStack::isJump(const Location &from,const Location &to)
{
    return from.path!=to.path || qAbs(from.line-to.line)>10;
}

bool LocationStack::record(const Location &from,const Location &to,bool always)
{
    if(!always && !isJump(from,to)) return false;
    if(from.path==to.path && from.line==to.line && from.column==to.column) return false;
    past.append(from);
    while(past.size()>capacity) past.removeFirst();
    future.clear();
    return true;
}

Location LocationStack::back(const Location &current)
{
    if(past.isEmpty()) return {};
    future.append(current);
    return past.takeLast();
}

Location LocationStack::forward(const Location &current)
{
    if(future.isEmpty()) return {};
    past.append(current);
    return future.takeLast();
}

int reanchorBookmark(const Bookmark &mark,const QStringList &lines)
{
    const QString want=mark.text.trimmed();
    auto same=[&](int line) { return line>=0 && line<lines.size() && lines[line].trimmed()==want; };
    if(same(mark.line)) return mark.line;
    // Nearest first, the line above before the line below at equal distance.
    for(int d=1;d<=20;++d) {
        if(same(mark.line-d)) return mark.line-d;
        if(same(mark.line+d)) return mark.line+d;
    }
    return -1;
}

namespace {
QString typeWord(SymbolKind k)
{
    switch(k) {
    case SymbolKind::Vertex: return QStringLiteral("vertex");
    case SymbolKind::Edge: return QStringLiteral("edge");
    case SymbolKind::Face: return QStringLiteral("face");
    case SymbolKind::Body: return QStringLiteral("body");
    default: return {};
    }
}
bool isElement(SymbolKind k) { return !typeWord(k).isEmpty(); }

int rowOfSymbol(const FeIndex &ix,int symbol)
{
    for(int r=0;r<ix.rows.size();++r) if(ix.rows[r].symbol==symbol) return r;
    return -1;
}
int rowAt(const FeIndex &ix,SymbolKind type,int line)
{
    for(int r=0;r<ix.rows.size();++r) if(ix.rows[r].type==type && ix.rows[r].line==line) return r;
    return -1;
}
ReferenceItem rowItem(const FeIndex &ix,int row,const QString &detail)
{
    const auto &r=ix.rows[row];
    const auto &sel=ix.symbols[r.symbol].selection;
    return {r.line,sel.column,sel.endColumn,typeWord(r.type)+u' '+QString::number(r.label),detail};
}
// The read section's lines, so uses there form their own group (card K).
QPair<int,int> readLines(const FeIndex &ix)
{
    for(const auto &s:ix.symbols)
        if(s.kind==SymbolKind::Section && s.name==u"read") return {s.definition.line,INT_MAX};
    return {-1,-1};
}
}

ReferenceResult referencesFor(const FeIndex &ix,int symbol)
{
    ReferenceResult out;
    if(symbol<0 || symbol>=ix.symbols.size()) return out;
    const Symbol &sym=ix.symbols[symbol];
    if(sym.kind==SymbolKind::Section || sym.kind==SymbolKind::File) return out;
    out.valid=true; out.definitionLine=sym.selection.line;
    const auto read=readLines(ix);
    auto inRead=[&](int line) { return read.first>=0 && line>=read.first; };
    const auto refs=ix.referencesTo(symbol);
    ReferenceGroup readGroup{QStringLiteral("in read commands"),{}};
    for(int i:refs) {
        const auto &r=ix.references[i];
        if(inRead(r.range.line)) readGroup.items.append({r.range.line,r.range.column,r.range.endColumn,QString(),QString()});
    }
    if(isElement(sym.kind)) {
        const int row=rowOfSymbol(ix,symbol);
        const int label=row>=0?ix.rows[row].label:sym.name.toInt();
        out.subject=typeWord(sym.kind)+u' '+QString::number(label);
        if(sym.kind==SymbolKind::Vertex) {
            ReferenceGroup ends{QStringLiteral("as an edge end"),{}}, loops{QStringLiteral("on face loops (through edges)"),{}};
            for(int i:refs) {
                const auto &r=ix.references[i];
                if(r.role!=u"tail" && r.role!=u"head") continue;
                const int e=rowAt(ix,SymbolKind::Edge,r.range.line);
                if(e<0 || (!ends.items.isEmpty() && ends.items.last().line==r.range.line)) continue;
                const auto v=verticesOfEdge(ix,e);
                ends.items.append(rowItem(ix,e,v.size()==2?QString("%1 → %2").arg(v[0]).arg(v[1]):QString()));
            }
            for(int f=0;f<ix.rows.size();++f) {
                if(ix.rows[f].type!=SymbolKind::Face) continue;
                const auto loop=faceLoop(ix,f);
                if(loop.vertices.contains(label)) loops.items.append(rowItem(ix,f,chainText(loop.vertices)));
            }
            out.groups<<ends<<loops;
        } else if(sym.kind==SymbolKind::Edge || sym.kind==SymbolKind::Face) {
            const bool edge=sym.kind==SymbolKind::Edge;
            ReferenceGroup used{edge?QStringLiteral("on face loops"):QStringLiteral("in bodies"),{}};
            for(int i:refs) {
                const auto &r=ix.references[i];
                if(r.role!=(edge?u"edge":u"face")) continue;
                const int owner=rowAt(ix,edge?SymbolKind::Face:SymbolKind::Body,r.range.line);
                if(owner<0) continue;
                const QString sign=(r.negative?QStringLiteral("−"):QStringLiteral("+"))+QString::number(label);
                ReferenceItem item=rowItem(ix,owner,edge?sign+QStringLiteral("  ")+chainText(faceLoop(ix,owner).vertices):sign);
                item.column=r.range.column; item.endColumn=r.range.endColumn;
                used.items.append(item);
            }
            out.groups<<used;
        }
        out.groups<<readGroup;
        return out;
    }
    out.subject=sym.name;
    ReferenceGroup uses{QStringLiteral("uses"),{}};
    for(int i:refs) {
        const auto &r=ix.references[i];
        if(!inRead(r.range.line)) uses.items.append({r.range.line,r.range.column,r.range.endColumn,QString(),r.role});
    }
    out.groups<<uses<<readGroup;
    return out;
}

QString includeAt(const QString &lineText,int column)
{
    Q_UNUSED(column);
    static const QRegularExpression re(QStringLiteral(R"re(^\s*(?:#include|read)\s+"([^"]+)")re"),
                                       QRegularExpression::CaseInsensitiveOption);
    const auto m=re.match(lineText);
    return m.hasMatch()?m.captured(1):QString();
}

}
