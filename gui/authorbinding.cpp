// 21b - the runtime binding of author elements to engine elements.
//
// The gui/authoring/README.md contract: a successful Apply records a separate,
// ephemeral map (document_id, author_id) -> (model_generation, element_type,
// packed_engine_id), and any reload or generation change invalidates the whole
// map.  Nothing here is inferred from coordinates or from storage order.  The
// engine publishes each element's `original` (src/lexinit.c sets it from the
// datafile label, and it survives the load's renumbering), so the author
// element whose label is that number is the one the engine made from it (21k:
// an element that states `original N` is the one whose original is N).  The
// pages are the phase-12 `element_page` answers, asked at ready boundaries and
// queued behind the selection's own queries.
//
// The map is then checked against the engine's own structure: every bound
// edge must join the engine vertices its author tail and head are bound to,
// and every bound facet must have the engine vertices of its author loop.
//
// A topology change retires the map: the element counts or the engine's mesh
// operation counters moving means refine, delete, pop, equiangulation or a
// similar operation ran, and elements it made have no AuthorId (V01 contract).
// A selection made through the map carries the bound element's fingerprint, so
// a replaced slot is caught when it is re-confirmed, and that invalidates the
// whole map too.
#include "shell.h"
#include "engine.h"
#include "authoring/modeldocument.h"
#include <QJsonArray>
#include <QLabel>
#include <QPlainTextEdit>
#include <QSet>
#include <algorithm>

namespace {

QString canonicalLabel(const QString &label)
{
    bool ok=false;
    const auto value=label.trimmed().toULongLong(&ok);
    return ok && value>0?QString::number(value):QString();
}

const char *const countKeys[]={"vertices","edges","facets","bodies","facetedges"};

bool sameCounts(const QJsonObject &a,const QJsonObject &b)
{
    for(const char *key: countKeys)
        if(a.value(QLatin1String(key))!=b.value(QLatin1String(key))) return false;
    return true;
}

QString typePlural(int type)
{
    switch(type) {
    case ElementKey::Vertex: return "vertices";
    case ElementKey::Edge: return "edges";
    case ElementKey::Facet: return "facets";
    case ElementKey::Body: return "bodies";
    }
    return QString();
}

} // namespace


void Shell::invalidateAuthorBinding(const QString &why)
{
    auto &binding=authorBinding;
    if(binding.state==AuthorBinding::State::None || binding.state==AuthorBinding::State::Invalid) return;
    binding.state=AuthorBinding::State::Invalid;
    binding.reason=why;
    binding.byAuthor.clear();
    binding.bodyFacets.clear();
    binding.stringFacetEdges.clear();
    binding.vertexLabels.clear();
    binding.memberships.clear();
    binding.engineCorners.clear();
    binding.engineEnds.clear();
    if(transcript) transcript->appendPlainText("[Author binding invalid: "+why+"]");
    renderAuthorBinding();
}

void Shell::updateAuthorBinding()
{
    if(!engine || !engine->haveState) return;
    auto &binding=authorBinding;
    const auto generation=engine->stateGeneration;
    const auto counts=engine->stateValues.value("counts").toObject();
    const auto mesh=engine->stateValues.value("mesh_counts").toObject();
    switch(binding.state) {
    case AuthorBinding::State::None:
    case AuthorBinding::State::Invalid:
        return;
    case AuthorBinding::State::Pending:
        if(generation<=binding.fromGeneration) return;
        if(!engine->stateValues.value("model_present").toBool()) {
            invalidateAuthorBinding("the Apply load did not leave a model in the engine");
            return;
        }
        binding.generation=generation;
        binding.topologyRevision=engine->stateRevision;
        binding.counts=counts;
        binding.meshCounts=mesh;
        binding.state=AuthorBinding::State::Paging;
        binding.pagingType=ElementKey::Vertex;
        binding.pagingOffset=0;
        renderAuthorBinding();
        return;
    case AuthorBinding::State::Paging:
    case AuthorBinding::State::Bound:
        if(generation!=binding.generation) {
            invalidateAuthorBinding(QString("the model was replaced (generation %1 to %2); author elements are "
                                            "bound only to the model Apply loaded").arg(binding.generation).arg(generation));
            return;
        }
        if(!engine->stateValues.value("model_present").toBool()) {
            invalidateAuthorBinding("the engine no longer has the loaded model");
            return;
        }
        // Read replies at a checked revision may have different optional
        // fields because they spend part of the snapshot budget on a page.
        if(engine->stateRevision==binding.topologyRevision) return;
        binding.topologyRevision=engine->stateRevision;
        if(!sameCounts(counts,binding.counts) || mesh!=binding.meshCounts)
            invalidateAuthorBinding(QString("the engine's topology changed at revision %1 (element counts or mesh "
                                            "operation counters moved: refine, delete, pop, equiangulation or "
                                            "similar); elements it made have no AuthorId")
                                    .arg(engine->stateRevision));
        return;
    }
}

void Shell::consumeAuthorBindingPage(const QJsonObject &page)
{
    auto &binding=authorBinding;
    if(binding.state!=AuthorBinding::State::Paging) return;
    const int type=elementTypeFromWord(page.value("type").toString());
    if(type!=binding.pagingType || page.value("by_id").toBool()) return;
    for(const auto &item: page.value("elements").toArray()) {
        const auto entry=item.toObject();
        if(!entry.value("valid").toBool() || entry.value("inverted").toBool()) continue;
        const quint64 id=entry.value("id").toString().toULongLong();
        const quint64 ordinal=entry.value("ordinal").toString().toULongLong();
        const quint64 original=entry.value("original").toString().toULongLong();
        // The packed ID is its type and valid bits plus ordinal - 1, and the
        // original carries the same bits, so the original's own ordinal - the
        // datafile label - follows without decoding any mask.
        if(!id || !ordinal || original+ordinal<=id) continue;
        const auto label=QString::number(original-id+ordinal);
        const auto author=binding.labels.value(type).value(label);
        if(type!=ElementKey::Body) {
            const auto boundary=entry.value("boundary").toString();
            if(!boundary.isEmpty()) binding.memberships["boundary:"+boundary][type].insert(id);
            for(const auto &item:entry.value("constraints").toArray()) {
                const auto number=item.toObject().value("number").toString();
                if(!number.isEmpty()) binding.memberships["constraint:"+number][type].insert(id);
            }
        }
        if(type==ElementKey::Facet) {
            for(const auto side:{"front_body","back_body"}) {
                const auto body=entry.value(side).toObject().value("id").toString().toULongLong();
                if(body) binding.bodyFacets[body].insert(id);
            }
            if(binding.stringModel)
                for(const auto &corner:entry.value("corners").toArray()) {
                    const auto edge=corner.toObject().value("edge").toObject().value("id").toString().toULongLong();
                    if(edge) binding.stringFacetEdges[id].insert(unorientedElementId(edge));
                }
        }
        if(author.isEmpty()) continue;
        if(type==ElementKey::Vertex) binding.vertexLabels.insert(id,label);
        binding.byAuthor[author].append({type,id,ordinal,elementFingerprint(entry)});
        if(type==ElementKey::Edge)
            binding.engineEnds[author].append({entry.value("tail").toObject().value("id").toString().toULongLong(),
                                               entry.value("head").toObject().value("id").toString().toULongLong()});
        if(type==ElementKey::Facet)
            for(const auto &corner: entry.value("corners").toArray())
                binding.engineCorners[author]<<corner.toObject().value("vertex").toObject().value("id").toString().toULongLong();
    }
    if(page.value("more").toBool()) {
        binding.pagingOffset=page.value("next_offset").toString().toULongLong();
        return;
    } else if(binding.pagingType<ElementKey::Body) {
        ++binding.pagingType;
        binding.pagingOffset=0;
    } else {
        finishAuthorBinding();
        return;
    }
    renderAuthorBinding();
}

void Shell::finishAuthorBinding()
{
    auto &binding=authorBinding;
    auto packed=[&](const QString &author) {
        const auto entries=binding.byAuthor.value(author);
        return entries.isEmpty()?quint64(0):entries.first().packedId;
    };
    QSet<quint64> boundVertices;
    for(const auto &entries: binding.byAuthor)
        for(const auto &entry: entries) if(entry.type==ElementKey::Vertex) boundVertices.insert(entry.packedId);
    binding.edgesChecked=binding.edgesAgree=binding.facetsChecked=binding.facetsAgree=0;
    QString first;
    auto ids=[](const QVector<quint64> &list) {
        QStringList text; for(const auto id: list) text<<QString::number(id); return text.join(' ');
    };
    for(auto it=binding.engineEnds.cbegin();it!=binding.engineEnds.cend();++it) {
        const auto ends=binding.edgeEnds.value(it.key());
        ++binding.edgesChecked;
        bool agree=true;
        for(const auto &engineEnds: it.value())
            if(packed(ends.first)!=engineEnds.first || packed(ends.second)!=engineEnds.second) {
                agree=false;
                if(first.isEmpty()) first="an edge joins engine vertices "+ids({engineEnds.first,engineEnds.second})+
                                          ", its author vertices are bound to "+ids({packed(ends.first),packed(ends.second)});
            }
        binding.edgesAgree+=agree;
    }
    // A facet's engine facets, together, have exactly the engine vertices its
    // author vertices are bound to, plus only vertices no author vertex is
    // bound to (the centre the load adds when it splits a larger facet).
    auto sorted=[](const QSet<quint64> &set) {
        QVector<quint64> list(set.begin(),set.end()); std::sort(list.begin(),list.end()); return list;
    };
    for(auto it=binding.engineCorners.cbegin();it!=binding.engineCorners.cend();++it) {
        QSet<quint64> author;
        for(const auto &vertex: binding.facetVertices.value(it.key())) author.insert(packed(vertex));
        if(author.isEmpty() || author.contains(0)) continue;
        QSet<quint64> engineSide;
        for(const auto id: it.value()) if(boundVertices.contains(id)) engineSide.insert(id);
        ++binding.facetsChecked;
        if(author==engineSide) ++binding.facetsAgree;
        else if(first.isEmpty())
            first="a facet has bound engine vertices "+ids(sorted(engineSide))+", its author vertices are bound to "+
                  ids(sorted(author));
    }
    binding.revision=engine?engine->stateRevision:0;
    if(binding.edgesAgree!=binding.edgesChecked || binding.facetsAgree!=binding.facetsChecked) {
        binding.state=AuthorBinding::State::Paging;   // so the invalidation below reports it
        invalidateAuthorBinding(QString("the engine's structure does not match the applied document (edge ends "
                                        "agree %1 of %2, facet vertices %3 of %4; %5)")
                                .arg(binding.edgesAgree).arg(binding.edgesChecked)
                                .arg(binding.facetsAgree).arg(binding.facetsChecked).arg(first));
        return;
    }
    binding.state=AuthorBinding::State::Bound;
    // Critique F3: a successful binding is not console news. The status bar
    // says it in words; the full check stays in the Author binding view.
    statusLine("Design elements linked to the live model",4000);
    renderAuthorBinding();
}

bool Shell::selectAuthorElement(const QString &authorId,QString *message)
{
    const auto &binding=authorBinding;
    if(binding.state!=AuthorBinding::State::Bound) {
        if(message) *message=authorBindingText();
        return false;
    }
    const auto entries=binding.byAuthor.value(authorId);
    if(entries.isEmpty()) {
        if(message) *message="that author element has no engine element in this binding (it is not in the applied "
                             "document, or its label is not a datafile number)";
        return false;
    }
    const auto entry=entries.first();
    if(message) {
        QStringList names;
        for(const auto &e: entries) names<<elementTypeWord(e.type)+"["+QString::number(e.ordinal)+"]";
        *message="Selected in the simulation: "+names.first()+
            (entries.size()>1?QString(" (the engine made %1 %2 from this author element: %3)")
                                  .arg(entries.size()).arg(typePlural(entry.type),names.join(", "))
                             :QString());
    }
    selectElement(entry.type,entry.packedId,-1,"the Author binding");
    // The fingerprint read at binding time: a slot the engine reused since
    // is caught when the selection is re-confirmed, never retargeted.
    selection.fingerprint=entry.fingerprint;
    selectionFromBinding=true;
    return true;
}

QString Shell::authorBindingText() const
{
    const auto &binding=authorBinding;
    switch(binding.state) {
    case AuthorBinding::State::None:
        return "Not bound: after Apply, each author vertex, edge, facet and body is bound to the engine element "
               "made from it.";
    case AuthorBinding::State::Pending:
        return "Apply sent; waiting for the loaded model to bind author elements.";
    case AuthorBinding::State::Paging:
        return "Binding: reading the engine's "+typePlural(binding.pagingType)+" (generation "+
               QString::number(binding.generation)+").";
    case AuthorBinding::State::Invalid:
        return "Binding invalid: "+binding.reason+". Apply again to bind the author elements.";
    case AuthorBinding::State::Bound: break;
    }
    int bound[4]={0,0,0,0},engineCount[4]={0,0,0,0};
    for(const auto &entries: binding.byAuthor) {
        const int type=entries.isEmpty()?-1:entries.first().type;
        if(type<ElementKey::Vertex || type>ElementKey::Body) continue;
        ++bound[type]; engineCount[type]+=int(entries.size());
    }
    auto part=[&](int type) {
        auto text=QString("%1 of %2 %3").arg(bound[type]).arg(binding.labels.value(type).size()).arg(typePlural(type));
        if(engineCount[type]!=bound[type]) text+=QString(" (%1 engine %2)").arg(engineCount[type]).arg(typePlural(type));
        return text;
    };
    return QString("Bound to generation %1 (revision %2): %3, %4, %5, %6; edge ends agree %7 of %8, facet "
                   "vertices %9 of %10. Selecting one author element selects its engine element.")
        .arg(binding.generation).arg(binding.revision)
        .arg(part(ElementKey::Vertex),part(ElementKey::Edge),part(ElementKey::Facet),part(ElementKey::Body))
        .arg(binding.edgesAgree).arg(binding.edgesChecked).arg(binding.facetsAgree).arg(binding.facetsChecked);
}

void Shell::renderAuthorBinding()
{
    if(auto *label=findChild<QLabel *>("authorBinding")) label->setText(authorBindingText());
    refreshEditorHighlight();
}
