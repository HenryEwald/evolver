// Editor workspace Task 21 (D-238): see ferename.h.
#include "ide/ferename.h"
#include "ide/felexer.h"

#include <QRegularExpression>
#include <algorithm>

namespace Ide {
namespace {
QVector<qsizetype> lineStarts(const QString &text)
{
    QVector<qsizetype> starts{0};
    for(qsizetype i=0;i<text.size();++i) if(text[i]==u'\n') starts.append(i+1);
    return starts;
}
qsizetype offsetOf(const QVector<qsizetype> &starts,int line,int column)
{
    return line>=0 && line<starts.size()?starts[line]+column:-1;
}
bool named(SymbolKind k)
{
    switch(k) {
    case SymbolKind::Parameter: case SymbolKind::Macro: case SymbolKind::Quantity: case SymbolKind::MethodInstance:
    case SymbolKind::ExtraAttribute: case SymbolKind::Procedure: case SymbolKind::Function: case SymbolKind::Variable:
        return true;
    default: return false;
    }
}
RenamePlan refuse(const QString &why) { RenamePlan p; p.refusal=why; return p; }
QString typeWord(SymbolKind k)
{
    return k==SymbolKind::Vertex?QStringLiteral("vertex"):k==SymbolKind::Edge?QStringLiteral("edge"):
           k==SymbolKind::Face?QStringLiteral("face"):k==SymbolKind::Body?QStringLiteral("body"):QString();
}
// The edit that changes the integer inside a label or reference range, keeping its sign.
TextEdit relabel(const QString &text,const QVector<qsizetype> &starts,const Range &r,int to)
{
    const qsizetype b=offsetOf(starts,r.line,r.column), e=offsetOf(starts,r.endLine,r.endColumn);
    qsizetype digits=b; while(digits<e && !text[digits].isDigit()) ++digits;
    return {digits,e,QString::number(to)};
}
}

QString nameRefusal(const QString &name)
{
    static const QRegularExpression identifier(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    if(!identifier.match(name).hasMatch()) return QString("%1 is not a name: use letters, digits and _, starting with a letter").arg(name);
    if(name.size()==1) return QString("%1 is a single letter, which is a command (doc/single.htm)").arg(name);
    const QString lower=name.toLower();
    Region region;
    if(FeLexer::isSectionWord(lower,&region)) return QString("%1 is a datafile section word").arg(name);
    for(KeywordTable t:{KeywordTable::Datafile,KeywordTable::Command,KeywordTable::Toggle,KeywordTable::Color,KeywordTable::Internal,
                        KeywordTable::MathFunction,KeywordTable::MathFunction2,KeywordTable::Constant})
        if(inTable(t,lower)) return QString("%1 is an Evolver keyword").arg(name);
    return {};
}

RenamePlan renameSymbol(const QHash<QString,QString> &texts,const QHash<QString,FeIndex> &indexes,const QString &file,
                        int symbol,const QString &newName)
{
    if(!indexes.contains(file) || !texts.contains(file)) return refuse("the file is not indexed");
    const FeIndex &ix=indexes[file];
    if(symbol<0 || symbol>=ix.symbols.size()) return refuse("no symbol at the caret");
    const Symbol &sym=ix.symbols[symbol];
    const QString &text=texts[file];
    const auto starts=lineStarts(text);
    RenamePlan plan;
    auto add=[&](const QString &path,qsizetype b,qsizetype e,const QString &to) { plan.edits.append({b,e,to}); plan.files.append(path); };
    if(sym.kind==SymbolKind::Constraint || sym.kind==SymbolKind::Boundary) {
        // A constraint or boundary is renamed by its number.
        bool ok=false; const int to=newName.toInt(&ok);
        if(!ok || to<=0) return refuse(QString("a %1 is named by a positive number").arg(sym.kind==SymbolKind::Constraint?"constraint":"boundary"));
        if(QString::number(to)==sym.name) return refuse("that is its current number");
        if(ix.findSymbol(sym.kind,QString::number(to))>=0) return refuse(QString("%1 %2 already exists").arg(sym.kind==SymbolKind::Constraint?"constraint":"boundary").arg(to));
        const TextEdit d=relabel(text,starts,sym.selection,to); add(file,d.begin,d.end,d.replacement);
        for(int r:ix.referencesTo(symbol)) { const TextEdit u=relabel(text,starts,ix.references[r].range,to); add(file,u.begin,u.end,u.replacement); }
        return plan;
    }
    if(!named(sym.kind)) return refuse(sym.kind==SymbolKind::Vertex || sym.kind==SymbolKind::Edge || sym.kind==SymbolKind::Face ||
                                       sym.kind==SymbolKind::Body?QStringLiteral("element labels are renumbered, not renamed"):
                                       QStringLiteral("this cannot be renamed"));
    if(newName==sym.name) return refuse("that is its current name");
    if(const QString why=nameRefusal(newName); !why.isEmpty()) return refuse(why);
    // Clashes, case-insensitively (identifiers are case-insensitive).
    auto clashes=[&](const FeIndex &other) {
        for(int s=0;s<other.symbols.size();++s)
            if(&other!=&ix || s!=symbol)
                if(named(other.symbols[s].kind) && other.symbols[s].name.compare(newName,Qt::CaseInsensitive)==0) return true;
        return false;
    };
    if(clashes(ix)) return refuse(QString("%1 already names a symbol in %2").arg(newName,file));
    add(file,offsetOf(starts,sym.selection.line,sym.selection.column),offsetOf(starts,sym.selection.endLine,sym.selection.endColumn),newName);
    for(int r:ix.referencesTo(symbol)) {
        const auto &range=ix.references[r].range;
        add(file,offsetOf(starts,range.line,range.column),offsetOf(starts,range.endLine,range.endColumn),newName);
    }
    // Scripts that use the name without declaring it.
    const Qt::CaseSensitivity cs=sym.kind==SymbolKind::Macro?Qt::CaseSensitive:Qt::CaseInsensitive;
    QStringList others=indexes.keys(); others.sort();
    for(const QString &path:others) {
        if(path==file || !texts.contains(path)) continue;
        const FeIndex &o=indexes[path];
        if(!o.script) continue;
        bool declares=false;
        // An assignment in a script sets the session's symbol; only a new
        // procedure, function, macro or quantity of that name is its own.
        for(const auto &s:o.symbols) if(named(s.kind) && s.kind!=SymbolKind::Variable && s.name.compare(sym.name,cs)==0) declares=true;
        if(declares) continue;
        if(clashes(o)) return refuse(QString("%1 already names a symbol in %2").arg(newName,path));
        const QString &t=texts[path];
        const auto st=lineStarts(t);
        FeLexer lexer(true); LineState state=lexer.initialState();
        const QStringList lines=t.split(u'\n');
        for(int l=0;l<lines.size();++l) {
            QString line=lines[l]; if(line.endsWith(u'\r')) line.chop(1);
            const auto lexed=lexer.lexLine(line,state);
            for(const auto &tok:lexed.tokens) {
                if(tok.kind!=Tok::Identifier && tok.kind!=Tok::Keyword && tok.kind!=Tok::Command) continue;
                if(QStringView(line).mid(tok.begin,tok.length).compare(sym.name,cs)!=0) continue;
                add(path,offsetOf(st,l,tok.begin),offsetOf(st,l,tok.begin+tok.length),newName);
            }
            state=lexed.end;
        }
    }
    return plan;
}

RenamePlan renumberElement(const QString &text,const FeIndex &ix,SymbolKind type,int from,int to)
{
    const int row=ix.findElement(type,from);
    if(row<0) return refuse(QString("there is no %1 %2").arg(typeWord(type)).arg(from));
    if(to<=0) return refuse("labels are positive integers");
    if(to==from) return refuse("that is its current label");
    if(ix.findElement(type,to)>=0) return refuse(QString("%1 %2 already exists").arg(typeWord(type)).arg(to));
    const auto starts=lineStarts(text);
    RenamePlan plan;
    const int s=ix.rows[row].symbol;
    QVector<TextEdit> edits{relabel(text,starts,ix.symbols[s].selection,to)};
    for(int r:ix.referencesTo(s)) edits.append(relabel(text,starts,ix.references[r].range,to));
    std::sort(edits.begin(),edits.end(),[](const TextEdit &a,const TextEdit &b) { return a.begin<b.begin; });
    for(const auto &e:edits) { plan.edits.append(e); plan.files.append(QString()); }
    return plan;
}

RenamePlan renumberSection(const QString &text,const FeIndex &ix,SymbolKind type)
{
    const auto starts=lineStarts(text);
    QHash<int,int> next;                     // old label -> new label
    int n=0;
    QVector<int> rows;
    for(int r=0;r<ix.rows.size();++r) if(ix.rows[r].type==type) { rows.append(r); next.insert(ix.rows[r].label,++n); }
    if(rows.isEmpty()) return refuse(QString("there are no %1 rows").arg(typeWord(type)));
    if(next.size()!=rows.size()) return refuse(QString("two %1 rows share a label").arg(typeWord(type)));
    RenamePlan plan;
    QVector<TextEdit> edits;
    for(int r:rows) {
        const int from=ix.rows[r].label, to=next.value(from);
        if(from==to) continue;
        const int s=ix.rows[r].symbol;
        edits.append(relabel(text,starts,ix.symbols[s].selection,to));
        for(int ref:ix.referencesTo(s)) edits.append(relabel(text,starts,ix.references[ref].range,to));
    }
    std::sort(edits.begin(),edits.end(),[](const TextEdit &a,const TextEdit &b) { return a.begin<b.begin; });
    for(const auto &e:edits) { plan.edits.append(e); plan.files.append(QString()); }
    if(plan.edits.isEmpty()) plan.refusal=QString("the %1 labels already run 1 to %2").arg(typeWord(type)).arg(n);
    return plan;
}

}
