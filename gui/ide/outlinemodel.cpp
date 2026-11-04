// Editor workspace (D-238): see outlinemodel.h. Wording and icons follow the
// mockup's Outline panel, crumb bar and fold summary (legend 4, 5, 7).
#include "ide/outlinemodel.h"
#include "ide/felexer.h"

#include <QMap>
#include <QSet>

#include <algorithm>

namespace Ide {
namespace {

const QString sep=QStringLiteral(" ")+QChar(0x00B7)+QStringLiteral(" ");

QString elementWord(SymbolKind k)
{
    switch(k) {
    case SymbolKind::Vertex: return QStringLiteral("vertex");
    case SymbolKind::Edge: return QStringLiteral("edge");
    case SymbolKind::Face: return QStringLiteral("face");
    case SymbolKind::Body: return QStringLiteral("body");
    default: return {};
    }
}

QString plural(const QString &section,int n)
{
    if(n!=1) return section;
    if(section==u"vertices") return QStringLiteral("vertex");
    if(section==u"bodies") return QStringLiteral("body");
    if(section==u"procedures") return QStringLiteral("procedure");
    return section.chopped(1);
}

int errorsIn(const FeIndex &ix,int line,int endLine)
{
    int n=0;
    for(const auto &d:ix.diagnostics) if(d.severity==0 && d.range.line>=line && d.range.line<=endLine) ++n;
    return n;
}

QString errorText(int n) { return n==1?QStringLiteral("1 error"):QString("%1 errors").arg(n); }

QString declarationIcon(SymbolKind k)
{
    switch(k) {
    case SymbolKind::Parameter: return QStringLiteral("P");
    case SymbolKind::Macro: return QStringLiteral("#");
    case SymbolKind::Constraint: return QStringLiteral("C");
    case SymbolKind::Boundary: return QString(QChar(0x2202));
    case SymbolKind::Quantity: case SymbolKind::MethodInstance: return QString(QChar(0x03A3));
    case SymbolKind::ExtraAttribute: return QStringLiteral("A");
    case SymbolKind::Procedure: case SymbolKind::Function: return QString(QChar(0x0192));
    case SymbolKind::Variable: return QStringLiteral("x");
    default: return {};
    }
}

QString declarationName(const Symbol &s)
{
    if(s.kind==SymbolKind::Constraint) return "constraint "+s.name;
    if(s.kind==SymbolKind::Boundary) return "boundary "+s.name;
    return s.name;
}

QString declarationDetail(const Symbol &s)
{
    if(s.kind==SymbolKind::Parameter) return s.detail.isEmpty()?QString():"= "+s.detail;
    if(s.kind==SymbolKind::Macro) return QStringLiteral("macro");
    return s.detail;
}

OutlineNode symbolNode(const FeIndex &ix,int s)
{
    const auto &sym=ix.symbols[s];
    OutlineNode n;
    n.icon=declarationIcon(sym.kind); n.name=declarationName(sym); n.detail=declarationDetail(sym);
    n.line=sym.selection.line; n.column=sym.selection.column; n.endLine=sym.definition.endLine; n.symbol=s;
    n.errors=errorsIn(ix,sym.definition.line,sym.definition.endLine);
    return n;
}

bool isDeclarationWord(const QString &w)
{
    static const QSet<QString> words{"parameter","optimizing_parameter","optimising_parameter","constraint","boundary",
                                     "quantity","method_instance","define","#define"};
    return words.contains(w);
}

}

QVector<OutlineNode> buildOutline(const FeIndex &ix,const QString &text)
{
    QVector<OutlineNode> out;
    int firstSection=-1;
    for(const auto &s:ix.symbols) if(s.kind==SymbolKind::Section) { firstSection=s.definition.line; break; }
    // A .cmd script has no sections, rows or header declarations.
    const bool script=firstSection<0 && ix.rows.isEmpty() &&
                      std::none_of(ix.symbols.begin(),ix.symbols.end(),[](const Symbol &s) {
                          return s.kind==SymbolKind::Parameter || s.kind==SymbolKind::Constraint || s.kind==SymbolKind::Macro; });

    // Declarations: named symbols of the header and the settings lines.
    OutlineNode decl; decl.name=QStringLiteral("Declarations"); decl.line=-1;
    QVector<QPair<int,int>> blocks;      // lines a declaration covers
    for(int s=0;s<ix.symbols.size();++s) {
        const auto &sym=ix.symbols[s];
        if(sym.parent>=0 || sym.kind==SymbolKind::Section || elementWord(sym.kind).size()) continue;
        if(script && (sym.kind==SymbolKind::Procedure || sym.kind==SymbolKind::Function || sym.kind==SymbolKind::Variable)) continue;
        if(firstSection>=0 && sym.definition.line>firstSection) continue;
        decl.children.append(symbolNode(ix,s));
        blocks.append({sym.definition.line,sym.definition.endLine});
    }
    if(!script) {
        const QStringList lines=text.split(u'\n');
        FeLexer lexer; LineState state=lexer.initialState();
        const int last=firstSection<0?int(lines.size()):firstSection;
        for(int i=0;i<last && i<lines.size();++i) {
            QString t=lines[i]; if(t.endsWith(u'\r')) t.chop(1);
            const LineState begin=state; const auto l=lexer.lexLine(t,state); state=l.end;
            if(begin.spliced || begin.parenDepth || begin.inBlockComment) continue;
            if(std::any_of(blocks.begin(),blocks.end(),[i](const QPair<int,int> &b) { return i>=b.first && i<=b.second; })) continue;
            int k=0; while(k<l.tokens.size() && l.tokens[k].kind==Tok::Space) ++k;
            if(k>=l.tokens.size() || l.tokens[k].kind!=Tok::Keyword || (!t.isEmpty() && t[0].isSpace())) continue;
            const QString word=t.mid(l.tokens[k].begin,l.tokens[k].length);
            if(isDeclarationWord(word.toLower())) continue;
            if(k+1<l.tokens.size() && t.mid(l.tokens[k+1].begin,1)==u":") continue;   // a block part
            QString rest;
            for(int j=k+1;j<l.tokens.size();++j) {
                if(l.tokens[j].kind==Tok::Comment) break;
                rest+=l.tokens[j].kind==Tok::Space?QStringLiteral(" "):t.mid(l.tokens[j].begin,l.tokens[j].length);
            }
            OutlineNode n; n.icon=QString(QChar(0x2699)); n.name=word; n.detail=rest.simplified();
            n.line=i; n.column=l.tokens[k].begin; n.endLine=i;
            decl.children.append(n);
        }
        std::stable_sort(decl.children.begin(),decl.children.end(),[](const OutlineNode &a,const OutlineNode &b) { return a.line<b.line; });
    }
    if(!decl.children.isEmpty()) {
        decl.line=decl.children.first().line; decl.endLine=decl.line;
        for(const auto &c:decl.children) { decl.endLine=qMax(decl.endLine,c.endLine); decl.errors+=c.errors; }
        out.append(decl);
    }

    // Sections.
    for(int s=0;s<ix.symbols.size();++s) {
        const auto &sec=ix.symbols[s];
        if(sec.kind!=SymbolKind::Section) continue;
        OutlineNode n; n.name=sec.name; n.line=sec.selection.line; n.column=sec.selection.column;
        n.endLine=sec.definition.endLine; n.symbol=s; n.errors=errorsIn(ix,sec.definition.line,sec.definition.endLine);
        const bool read=sec.name==u"read";
        n.icon=read?QStringLiteral("R"):sec.name.left(1).toUpper();
        int count=0;
        if(read) {
            for(int c=0;c<ix.symbols.size();++c) if(ix.symbols[c].parent==s) n.children.append(symbolNode(ix,c));
        } else {
            for(const auto &row:ix.rows) {
                const auto &sym=ix.symbols[row.symbol];
                if(sym.parent!=s) continue;
                ++count;
                OutlineNode c; c.name=elementWord(row.type)+u' '+QString::number(row.label);
                QStringList refs; for(int r:row.refs) refs<<QString::number(r);
                c.detail=refs.isEmpty()?sym.detail:refs.join(u' ');
                c.line=sym.selection.line; c.column=sym.selection.column; c.endLine=sym.definition.endLine;
                c.symbol=row.symbol; c.errors=errorsIn(ix,sym.definition.line,sym.definition.endLine);
                n.children.append(c);
            }
            n.detail=QString::number(count);
            if(n.errors) n.detail+=sep+errorText(n.errors);
        }
        out.append(n);
    }
    // A script lists its procedures and variables at the top level.
    if(script) for(int s=0;s<ix.symbols.size();++s) {
        const auto k=ix.symbols[s].kind;
        if(ix.symbols[s].parent<0 && (k==SymbolKind::Procedure || k==SymbolKind::Function || k==SymbolKind::Variable ||
                                      k==SymbolKind::ExtraAttribute))
            out.append(symbolNode(ix,s));
    }
    return out;
}

QVector<int> outlinePath(const QVector<OutlineNode> &nodes,int line)
{
    QVector<int> path;
    const QVector<OutlineNode> *level=&nodes;
    while(true) {
        int found=-1;
        for(int i=0;i<level->size();++i) {
            const auto &n=(*level)[i];
            if(n.line>=0 && line>=n.line && line<=n.endLine) { found=i; break; }
        }
        if(found<0) break;
        path.append(found);
        level=&(*level)[found].children;
    }
    return path;
}

QString foldSummary(const FeIndex &ix,int sectionSymbol)
{
    if(sectionSymbol<0 || sectionSymbol>=ix.symbols.size()) return {};
    const auto &sec=ix.symbols[sectionSymbol];
    QStringList parts;
    if(sec.name==u"read") {
        int procs=0; for(const auto &s:ix.symbols) if(s.parent==sectionSymbol && (s.kind==SymbolKind::Procedure || s.kind==SymbolKind::Function)) ++procs;
        parts<<QString("%1 %2").arg(procs).arg(plural("procedures",procs));
    } else {
        QMap<int,int> rowAt;    // line -> row
        int count=0, fixed=0;
        for(int r=0;r<ix.rows.size();++r) {
            const auto &sym=ix.symbols[ix.rows[r].symbol];
            if(sym.parent!=sectionSymbol) continue;
            ++count; if(ix.rows[r].attributes.contains(QStringLiteral("fixed"))) ++fixed;
            for(int l=sym.definition.line;l<=sym.definition.endLine;++l) rowAt.insert(l,r);
        }
        QMap<int,QSet<int>> onConstraint;   // constraint number -> rows
        for(const auto &ref:ix.references) {
            if(ref.role!=u"use" || ref.symbol<0 || ix.symbols[ref.symbol].kind!=SymbolKind::Constraint) continue;
            const auto it=rowAt.constFind(ref.range.line);
            if(it!=rowAt.constEnd()) onConstraint[ix.symbols[ref.symbol].name.toInt()].insert(*it);
        }
        parts<<QString("%1 %2").arg(count).arg(plural(sec.name,count));
        for(auto it=onConstraint.cbegin();it!=onConstraint.cend();++it)
            parts<<QString("%1 on constraint %2").arg(it.value().size()).arg(it.key());
        if(fixed) parts<<QString("%1 fixed").arg(fixed);
    }
    return QString(QChar(0x22EF))+u' '+parts.join(sep);
}

QVector<Crumb> breadcrumbPath(const FeIndex &ix,int line,int column)
{
    QVector<Crumb> out;
    // Section, or the header before the first one.
    int section=-1; QVector<QPair<QString,QPair<int,int>>> sections;
    for(int s=0;s<ix.symbols.size();++s) if(ix.symbols[s].kind==SymbolKind::Section) {
        const auto &sym=ix.symbols[s];
        sections.append({sym.name,{sym.selection.line,sym.selection.column}});
        if(line>=sym.definition.line && line<=sym.definition.endLine) section=s;
    }
    Crumb sec; sec.siblings=sections;
    if(section>=0) { sec.text=ix.symbols[section].name; sec.line=ix.symbols[section].selection.line; }
    else sec.text=QStringLiteral("declarations");
    out.append(sec);
    // Element row, declaration block or procedure.
    int owner=-1;
    for(int s=0;s<ix.symbols.size();++s) {
        const auto &sym=ix.symbols[s];
        if(sym.kind==SymbolKind::Section || sym.kind==SymbolKind::File) continue;
        if((section<0 && sym.parent>=0) || (section>=0 && sym.parent!=section)) continue;
        if(line>=sym.definition.line && line<=sym.definition.endLine) { owner=s; break; }
    }
    if(owner<0) return out;
    auto label=[&](const Symbol &s) {
        const QString word=elementWord(s.kind);
        return word.isEmpty()?declarationName(s):word+u' '+s.name;
    };
    Crumb own; own.text=label(ix.symbols[owner]);
    own.line=ix.symbols[owner].selection.line; own.column=ix.symbols[owner].selection.column;
    for(int s=0;s<ix.symbols.size() && own.siblings.size()<500;++s) {
        const auto &sym=ix.symbols[s];
        if(sym.kind==SymbolKind::Section || sym.parent!=ix.symbols[owner].parent) continue;
        own.siblings.append({label(sym),{sym.selection.line,sym.selection.column}});
    }
    out.append(own);
    // The reference token under the caret.
    auto refText=[&](const Reference &r) {
        if(r.role==u"use") return r.symbol>=0?label(ix.symbols[r.symbol]):QString();
        const QString kind=r.role==u"tail" || r.role==u"head" || r.role==u"vertex"?QStringLiteral("vertex"):
                           r.role==u"edge"?QStringLiteral("edge"):QStringLiteral("face");
        const int target=r.symbol>=0?ix.symbols[r.symbol].name.toInt():0;
        return kind+u' '+(r.negative?QString(QChar(0x2212)):QString())+(r.symbol>=0?QString::number(target):QStringLiteral("?"));
    };
    for(const auto &r:ix.references) {
        if(!rangeContains(r.range,line,column)) continue;
        Crumb tok; tok.text=refText(r); tok.line=r.range.line; tok.column=r.range.column;
        if(tok.text.isEmpty()) break;
        const auto &def=ix.symbols[owner].definition;
        for(const auto &o:ix.references)
            if(o.role!=u"use" && o.range.line>=def.line && o.range.line<=def.endLine)
                tok.siblings.append({refText(o),{o.range.line,o.range.column}});
        out.append(tok);
        break;
    }
    return out;
}

QString shapeText(const ModelShape &shape)
{
    QString order=shape.order.toUpper();
    if(shape.order==u"lagrange") order+=u' '+QString::number(shape.lagrangeOrder);
    return shape.representation.toUpper()+sep+order+sep+QString("space dimension %1").arg(shape.spaceDimension);
}

}
