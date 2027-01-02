// Editor workspace (D-312): see previewmodel.h.
#include "ide/previewmodel.h"
#include "authoring/methodcatalog.h"
#include "selection.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <algorithm>

namespace Ide {

namespace {

struct KeyWord { SymbolKind kind; const char *word; const char *title; };
// Rows first, then declarations in the order a repeated click visits them.
const KeyWord keyWords[]={
    {SymbolKind::Vertex,"vertex","Vertex"},{SymbolKind::Edge,"edge","Edge"},
    {SymbolKind::Face,"face","Face"},{SymbolKind::Body,"body","Body"},
    {SymbolKind::Constraint,"constraint","Constraint"},{SymbolKind::Boundary,"boundary","Boundary"},
    {SymbolKind::Quantity,"quantity","Quantity"},{SymbolKind::MethodInstance,"method","Method"},
    {SymbolKind::ExtraAttribute,"attribute","Attribute"},{SymbolKind::Parameter,"parameter","Parameter"},
    {SymbolKind::Macro,"macro","Macro"}};

const KeyWord *wordOf(SymbolKind kind)
{
    for(const auto &w:keyWords) if(w.kind==kind) return &w;
    return nullptr;
}

bool isRow(SymbolKind k)
{
    return k==SymbolKind::Vertex || k==SymbolKind::Edge || k==SymbolKind::Face || k==SymbolKind::Body;
}

bool covers(const Range &outer,const Range &inner)
{
    return rangeContains(outer,inner.line,inner.column) && rangeContains(outer,inner.endLine,inner.endColumn);
}

void unite(PreviewModel::Ids &into,const PreviewModel::Ids &from)
{
    for(auto it=from.cbegin();it!=from.cend();++it) into[it.key()].unite(it.value());
}

}

QString previewKey(const Symbol &symbol)
{
    const auto *w=wordOf(symbol.kind);
    return w?QLatin1String(w->word)+u':'+symbol.name:QString();
}

int symbolForKey(const FeIndex &index,const QString &key)
{
    const QString word=key.section(u':',0,0), name=key.section(u':',1);
    for(const auto &w:keyWords) if(word==QLatin1String(w.word)) return index.findSymbol(w.kind,name);
    return -1;
}

QString previewKeyTitle(const QString &key)
{
    const QString word=key.section(u':',0,0);
    for(const auto &w:keyWords)
        if(word==QLatin1String(w.word)) return QLatin1String(w.title)+u' '+key.section(u':',1);
    return key;
}

PreviewModel::Ids PreviewModel::elementsOf(const QString &key) const
{
    Ids ids=members.value(key);
    if(!facetEdges.isEmpty()) {
        const auto facets=ids.value(ElementKey::Facet);
        for(const quint64 id:facets) ids[ElementKey::Edge].unite(facetEdges.value(id));
    }
    return ids;
}

QStringList PreviewModel::keysOf(int type,quint64 id) const
{
    QStringList out;
    id=unorientedElementId(id);
    const QString row=rows.value(type).value(id);
    if(!row.isEmpty()) out<<row;
    for(const QString &key:groups) if(key!=row && elementsOf(key).value(type).contains(id)) out<<key;
    return out;
}

std::shared_ptr<const PreviewModel> PreviewModel::build(quint64 revision,std::shared_ptr<const FeIndex> index,
    const QString &text,const QByteArray &geometry,const QJsonObject &manifest,const QString &encoding,const QList<QJsonObject> &pages)
{
    auto made=std::make_shared<PreviewModel>();
    auto &m=*made;
    m.revision=revision; m.index=index; m.geometry=geometry; m.manifest=manifest; m.encoding=encoding;
    const FeIndex &ix=*index;
    const bool strings=ix.shape.representation==u"string";

    QSet<QString> stated;
    for(const auto &row:ix.rows) stated.insert(previewKey(ix.symbols[row.symbol]));

    // Elements by the label they were read from. An element's `original` is
    // its datafile label in the packed form of its own ID, and it survives
    // the load's renumbering and facet splitting (gui/authorbinding.cpp).
    Ids all;
    QHash<quint64,QSet<quint64>> bodyFacets;
    static const char *const words[]={"vertex","edge","face","body"};
    for(const auto &page:pages) {
        const int type=elementTypeFromWord(page.value("type").toString());
        if(type<ElementKey::Vertex || type>ElementKey::Body) continue;
        for(const auto &item:page.value("elements").toArray()) {
            const auto entry=item.toObject();
            if(!entry.value("valid").toBool() || entry.value("inverted").toBool()) continue;
            const quint64 id=entry.value("id").toString().toULongLong();
            const quint64 ordinal=entry.value("ordinal").toString().toULongLong();
            const quint64 original=entry.value("original").toString().toULongLong();
            if(!id || !ordinal) continue;
            if(type!=ElementKey::Body) {
                all[type].insert(id);
                const auto boundary=entry.value("boundary").toString();
                if(!boundary.isEmpty()) m.members["boundary:"+boundary][type].insert(id);
                for(const auto &c:entry.value("constraints").toArray()) {
                    const auto number=c.toObject().value("number").toString();
                    if(!number.isEmpty()) m.members["constraint:"+number][type].insert(id);
                }
            }
            if(type==ElementKey::Facet) {
                for(const char *side:{"front_body","back_body"}) {
                    const auto body=entry.value(QLatin1String(side)).toObject().value("id").toString().toULongLong();
                    if(body) bodyFacets[unorientedElementId(body)].insert(id);
                }
                if(strings) for(const auto edge:facetLoopIds(entry,"edge")) m.facetEdges[id].insert(unorientedElementId(edge));
            }
            if(original+ordinal<=id) continue;            // made by the load, not stated
            const QString label=QString::number(original-id+ordinal);
            const QString key=QLatin1String(words[type])+u':'+label;
            if(!stated.contains(key)) continue;
            if(!m.first.contains(key)) m.first.insert(key,{type,id});
            if(type==ElementKey::Body) m.members[key][ElementKey::Facet].unite(bodyFacets.value(id));
            else { m.members[key][type].insert(id); m.rows[type].insert(id,key); }
            if(type==ElementKey::Vertex) m.labels.insert(id,label);
        }
    }

    // Declarations by use: the elements of every row that names one, and of
    // every declaration that names it in turn (a macro in an energy integrand
    // of constraint 1 shows constraint 1's elements).
    for(const auto &row:ix.rows)
        if(row.type==SymbolKind::Body || (strings && row.type==SymbolKind::Face)) m.groups.append(previewKey(ix.symbols[row.symbol]));
    const QStringList lines=text.split(u'\n');
    auto definition=[&](int s) {                           // without comments
        static const QRegularExpression comment(QStringLiteral("//[^\n]*|/\\*.*?\\*/"),QRegularExpression::DotMatchesEverythingOption);
        const Range &r=ix.symbols[s].definition;
        return lines.mid(r.line,r.endLine-r.line+1).join(u'\n').remove(comment);
    };
    QVector<int> declared;
    for(const auto &w:keyWords) {
        if(isRow(w.kind)) continue;
        for(int s=0;s<ix.symbols.size();++s) if(ix.symbols[s].kind==w.kind) {
            declared.append(s);
            const QString key=previewKey(ix.symbols[s]);
            if(!m.groups.contains(key)) m.groups.append(key);
        }
    }
    const QSet<int> isDeclared(declared.cbegin(),declared.cend());
    QHash<int,QSet<int>> usedBy;                          // declaration -> the symbols that name it
    for(const auto &ref:ix.references) {
        if(ref.symbol<0 || !isDeclared.contains(ref.symbol)) continue;
        auto row=std::upper_bound(ix.rows.cbegin(),ix.rows.cend(),ref.range.line,
            [](int line,const ElementRow &r) { return line<r.line; });
        if(row!=ix.rows.cbegin() && covers(ix.symbols[(--row)->symbol].definition,ref.range)) {
            usedBy[ref.symbol].insert(row->symbol);
            continue;
        }
        for(int s:declared)
            if(s!=ref.symbol && covers(ix.symbols[s].definition,ref.range)) usedBy[ref.symbol].insert(s);
    }
    // A global quantity or method instance applies to every element its
    // method reads: `global_method m`, or `method m ... global`.
    static const QRegularExpression methodWord(QStringLiteral("\\bmethod\\s+(\\w+)"),QRegularExpression::CaseInsensitiveOption),
        globalMethod(QStringLiteral("\\bglobal_method\\s+(\\w+)"),QRegularExpression::CaseInsensitiveOption),
        globalWord(QStringLiteral("\\bglobal\\b"),QRegularExpression::CaseInsensitiveOption);
    auto everyElementOf=[&](const QString &method) -> Ids {
        QString name=method;
        if(const int s=ix.findSymbol(SymbolKind::MethodInstance,name); s>=0) name=methodWord.match(definition(s)).captured(1);
        const auto *info=Authoring::findMethod(name.toLower());
        if(!info) return {};
        int type=elementTypeFromWord(info->element);
        if(type==ElementKey::Body || type==ElementKey::Facetedge) type=ElementKey::Facet;
        return {{type,all.value(type)}};
    };
    QHash<int,Ids> own;
    for(int s:std::as_const(declared)) {
        const auto &symbol=ix.symbols[s];
        if(symbol.kind==SymbolKind::Constraint || symbol.kind==SymbolKind::Boundary)
            own[s]=m.members.value(previewKey(symbol));
        else if(symbol.kind==SymbolKind::Quantity || symbol.kind==SymbolKind::MethodInstance) {
            const QString text=definition(s);
            for(auto it=globalMethod.globalMatch(text);it.hasNext();) unite(own[s],everyElementOf(it.next().captured(1)));
            if(globalWord.match(text).hasMatch())
                for(auto it=methodWord.globalMatch(text);it.hasNext();) unite(own[s],everyElementOf(it.next().captured(1)));
        }
    }
    for(int s:declared) {
        QSet<int> seen{s};
        QVector<int> queue{s};
        Ids ids;
        while(!queue.isEmpty()) {
            const int at=queue.takeLast();
            if(isRow(ix.symbols[at].kind)) { unite(ids,m.members.value(previewKey(ix.symbols[at]))); continue; }
            unite(ids,own.value(at));
            for(int user:usedBy.value(at)) if(!seen.contains(user)) { seen.insert(user); queue.append(user); }
        }
        if(!ids.isEmpty()) m.members.insert(previewKey(ix.symbols[s]),ids);
    }
    return made;
}

}
