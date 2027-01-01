#include "editordocument.h"

#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include <QLocale>
#include <QHash>
#include <QQueue>
#include <QRegularExpression>
#include <QSet>
#include <QtMath>
#include <algorithm>
#include <functional>
#include <numeric>
#include <queue>
#include <vector>

namespace Authoring {

EditorDocument::EditorDocument()
{
    newEmpty();
}

void EditorDocument::establish(ModelDocument document,const QString &name)
{
    State state;
    state.document=document; state.source=document.emitCanonical().source; state.action=name;
    establishState(state);
}

void EditorDocument::establishState(const State &state)
{
    current=state;
    currentImport.reset();
    history={current};
    cursor=baseline=0;
    savedPath.clear(); documentPath.clear(); refusal.clear();
}

void EditorDocument::newEmpty(const QString &representation,int dimension)
{
    auto document=representation=="string" ? ModelDocument::linearString()
                                            : ModelDocument::linearSoapFilm();
    document.settings.spaceDimension=qMax(2,dimension);
    // V08-04: a new simplex document starts as hypersurfaces of R^N.
    if(representation=="simplex") {
        document.settings.representation="simplex";
        document.settings.surfaceDimension=document.settings.spaceDimension-1;
    }
    establish(document,"New "+representation+" document");
}

void EditorDocument::useTemplate(const QString &name)
{
    if(name=="Empty string") { newEmpty("string",3); return; }
    if(name=="Empty soap film") { newEmpty("soapfilm",3); return; }
    if(name=="String segment") {
        newEmpty("string",3);
        auto document=current.document;
        document.vertices.append({newAuthorId(),"1",{"0","0","0"},{}});
        document.vertices.append({newAuthorId(),"2",{"1","0","0"},{}});
        document.edges.append({newAuthorId(),"1",document.vertices[0].authorId,
                               document.vertices[1].authorId,{},{}});
        establish(document,name);
        return;
    }
    newEmpty("soapfilm",3);
    auto document=current.document;
    const QVector<QVector<QString>> xyz={
        {"0","0","0"},{"1","0","0"},{"1","1","0"},{"0","1","0"},
        {"0","0","1"},{"1","0","1"},{"1","1","1"},{"0","1","1"}};
    for(int i=0;i<xyz.size();++i)
        document.vertices.append({newAuthorId(),nextLabel(i),xyz[i],{}});
    const int ends[][2]={{0,1},{1,2},{2,3},{3,0},{4,5},{5,6},
                         {6,7},{7,4},{0,4},{1,5},{2,6},{3,7}};
    for(int i=0;i<12;++i)
        document.edges.append({newAuthorId(),nextLabel(i),
            document.vertices[ends[i][0]].authorId,document.vertices[ends[i][1]].authorId,{},{}});
    establish(document,"Cube wireframe");
}

void EditorDocument::setSnap(bool enabled,const QString &value)
{
    snapping=enabled;
    bool ok=false;
    const double parsed=QLocale::c().toDouble(value,&ok);
    if(ok && qIsFinite(parsed) && parsed>0) spacing=value;
}

QVector<QString> EditorDocument::snapped(const QVector<QString> &coordinates) const
{
    if(!snapping) return coordinates;
    bool spacingOk=false;
    const double step=QLocale::c().toDouble(spacing,&spacingOk);
    if(!spacingOk || !qIsFinite(step) || step<=0) return coordinates;
    auto result=coordinates;
    for(auto &coordinate:result) {
        bool ok=false;
        const double value=QLocale::c().toDouble(coordinate,&ok);
        if(ok && qIsFinite(value))
            coordinate=QString::number(qRound64(value/step)*step,'g',17);
    }
    return result;
}

QString EditorDocument::nextLabel(int count)
{
    return QString::number(count+1);
}

bool EditorDocument::commit(ModelDocument document,Selection selected,const QString &action)
{
    State next;
    next.document=document; next.selection=selected; next.action=action;
    if(current.preserved) {
        // 21a/21c: kept text takes the change as a preserving patch when it
        // can: changed fields, words, lines and sections only.
        QString patchWhy;
        SourceDocument reread;
        if(const auto patched=SourceDocument::patchModel(current.source,current.document,document,&patchWhy,
                                                        currentImport?&*currentImport:nullptr,&reread)) {
            next.source=*patched; next.preserved=true;
            takeImport(next,reread);
            push(next);
            currentImport=reread;
            return true;
        } else if(current.opaque.isEmpty() && current.kept.isEmpty()) {
            next.source=document.emitCanonical().source;
            next.action+=" (text regenerated)";
        } else {
            // A value the model itself refuses is named as that, not as a
            // structural change.
            QStringList was;
            for(const auto &diagnostic:current.document.validate()) was<<diagnostic.message;
            for(const auto &diagnostic:document.validate())
                if(diagnostic.severity==Diagnostic::Error && !was.contains(diagnostic.message)) {
                    refusal="\""+action+"\" is not valid: "+diagnostic.message;
                    return false;
                }
            QStringList labels;
            for(const auto &region:current.opaque)
                if(!labels.contains(region.label)) labels<<region.label;
            // 21e: macros, the read section and includes are not source-only,
            // but the generated text cannot write them either.
            if(current.opaque.isEmpty())
                refusal=QString("\"%1\" cannot be patched into this model's text (%2), and regenerating the text "
                                "would drop %3. Edit the model text instead.")
                        .arg(action,patchWhy,current.kept.join(", "));
            else
                refusal=QString("\"%1\" cannot be patched into this model's text (%4), and regenerating the text "
                                "would drop its %2 source-only region(s) (%3). Edit the model text instead.")
                        .arg(action).arg(current.opaque.size()).arg(labels.join("; "),patchWhy);
            return false;
        }
    } else next.source=document.emitCanonical().source;
    push(next);
    return true;
}

void EditorDocument::push(const State &state)
{
    currentImport.reset();
    // V13: a redo branch that held the saved state is discarded, so no
    // reachable state is the saved document any more.
    if(baseline>cursor) baseline=-1;
    while(history.size()>cursor+1) history.removeLast();
    current=state;
    history.append(current);
    constexpr int limit=100;
    if(history.size()>limit) {
        history.removeFirst();
        baseline=qMax(-1,baseline-1);
    } else ++cursor;
    cursor=history.size()-1;
}

AuthorId EditorDocument::addVertex(const QVector<QString> &coordinates)
{
    if(coordinates.size()!=current.document.settings.spaceDimension) return {};
    for(const auto &value:coordinates) if(value.trimmed().isEmpty()) return {};
    auto document=current.document;
    const AuthorId id=newAuthorId();
    document.vertices.append({id,freshLabel(document.vertices),snapped(coordinates),{}});
    Selection selected; selected.vertices={id};
    if(!commit(document,selected,"Place vertex "+document.vertices.last().sourceLabel)) return {};
    return id;
}

bool EditorDocument::setVertexCoordinate(const AuthorId &id,int axis,const QString &value)
{
    if(value.trimmed().isEmpty()) return false;
    auto document=current.document;
    for(auto &vertex:document.vertices) if(vertex.authorId==id) {
        if(axis<0 || axis>=vertex.coordinates.size() || vertex.coordinates[axis]==value) return false;
        vertex.coordinates[axis]=value;
        Selection selected; selected.vertices={id};
        if(!commit(document,selected,"Edit vertex "+vertex.sourceLabel+" coordinate")) return {};
        return true;
    }
    return false;
}

AuthorId EditorDocument::connect(const AuthorId &tail,const AuthorId &head)
{
    if(tail.isEmpty() || head.isEmpty() || tail==head) return {};
    bool haveTail=false,haveHead=false;
    for(const auto &vertex:current.document.vertices) {
        haveTail|=vertex.authorId==tail; haveHead|=vertex.authorId==head;
    }
    if(!haveTail || !haveHead) return {};
    // V08-03: a periodic model may join two vertices by different crossings;
    // the new edge starts with no wrap and validation reports a duplicate
    // crossing until its wrap is set.
    const bool periodic=current.document.torus() || !current.document.settings.symmetryGroup.isEmpty();
    for(const auto &edge:current.document.edges)
        if(!periodic && ((edge.tail==tail && edge.head==head) || (edge.tail==head && edge.head==tail)))
            return {};
    auto document=current.document;
    const AuthorId id=newAuthorId();
    document.edges.append({id,freshLabel(document.edges),tail,head,{},{}});
    Selection selected; selected.edges={id};
    if(!commit(document,selected,"Connect edge "+document.edges.last().sourceLabel)) return {};
    return id;
}

bool EditorDocument::reverseEdge(const AuthorId &id)
{
    auto document=current.document;
    for(auto &edge:document.edges) if(edge.authorId==id) {
        // V08-03: the reversed edge crosses by the negated torus wrap; a
        // group element's inverse is the group's business, so a wrap code
        // stays with the edge's direction.
        if(!edge.wrapCode.isEmpty()) return false;
        std::swap(edge.tail,edge.head);
        for(auto &value:edge.wrap) value=-value;
        for(auto &facet:document.facets)
            for(auto &reference:facet.boundary)
                if(reference.target==id) reference.reversed=!reference.reversed;
        Selection selected; selected.edges={id};
        if(!commit(document,selected,"Reverse edge "+edge.sourceLabel)) return {};
        return true;
    }
    return false;
}

void EditorDocument::setSelection(const Selection &selection)
{
    current.selection=selection;
    history[cursor].selection=selection;
}

bool EditorDocument::removeSelection()
{
    if(current.selection.vertices.isEmpty() && current.selection.edges.isEmpty() &&
            current.selection.facets.isEmpty() && current.selection.bodies.isEmpty()) return false;
    auto document=current.document;
    QSet<QString> vertices(current.selection.vertices.cbegin(),current.selection.vertices.cend());
    QSet<QString> edges(current.selection.edges.cbegin(),current.selection.edges.cend());
    QSet<QString> facets(current.selection.facets.cbegin(),current.selection.facets.cend());
    QSet<QString> bodies(current.selection.bodies.cbegin(),current.selection.bodies.cend());
    for(const auto &edge:document.edges)
        if(vertices.contains(edge.tail) || vertices.contains(edge.head)) edges.insert(edge.authorId);
    for(const auto &facet:document.facets) {
        for(const auto &reference:facet.boundary)
            if(edges.contains(reference.target)) facets.insert(facet.authorId);
        // V08-04: a simplex facet goes with any of its vertices.
        for(const auto &vertex:facet.vertices)
            if(vertices.contains(vertex)) facets.insert(facet.authorId);
    }
    for(const auto &body:document.bodies)
        for(const auto &reference:body.boundary)
            if(facets.contains(reference.target)) bodies.insert(body.authorId);
    for(int i=document.bodies.size()-1;i>=0;--i)
        if(bodies.contains(document.bodies[i].authorId)) document.bodies.removeAt(i);
    for(int i=document.facets.size()-1;i>=0;--i)
        if(facets.contains(document.facets[i].authorId)) document.facets.removeAt(i);
    for(int i=document.edges.size()-1;i>=0;--i)
        if(edges.contains(document.edges[i].authorId)) document.edges.removeAt(i);
    for(int i=document.vertices.size()-1;i>=0;--i)
        if(vertices.contains(document.vertices[i].authorId)) document.vertices.removeAt(i);
    // V08-02: an edge whose midpoint vertex is deleted falls back to the
    // generated chord midpoint.
    for(auto &edge:document.edges) if(vertices.contains(edge.midpoint)) edge.midpoint.clear();
    if(!commit(document,{},"Delete author selection")) return {};
    return true;
}

AuthorId EditorDocument::makeFacet(const QVector<AuthorId> &selected,QString *why)
{
    QString reason;
    const auto loop=orientLoop(selected,&reason);
    if(loop) return makeFacetFromRefs(*loop,why);
    // V08-02: a string model's facet is an area bounded by any edges
    // (fe/slidestr.fe); a selection that is not one closed loop keeps its
    // order and each edge its own direction.
    if(current.document.settings.representation=="string" && !selected.isEmpty()) {
        QVector<OrientedRef> refs;
        for(const auto &id:selected) refs.append({id,false});
        return makeFacetFromRefs(refs,why);
    }
    if(why) *why=reason;
    return {};
}

std::optional<QVector<OrientedRef>> EditorDocument::orientLoop(const QVector<AuthorId> &selected,
                                                               QString *why) const
{
    if(selected.size()<3) {
        if(why) *why="Select at least three distinct edges";
        return {};
    }
    QHash<AuthorId,const Edge *> byId;
    for(const auto &edge:current.document.edges) byId.insert(edge.authorId,&edge);
    QSet<AuthorId> unique;
    QHash<AuthorId,QVector<AuthorId>> incident;
    for(const auto &id:selected) {
        if(unique.contains(id)) { if(why) *why="An edge is selected more than once"; return {}; }
        unique.insert(id);
        const auto edge=byId.value(id,nullptr);
        if(!edge) { if(why) *why="A selected edge no longer exists"; return {}; }
        incident[edge->tail].append(id); incident[edge->head].append(id);
    }
    for(auto it=incident.cbegin();it!=incident.cend();++it)
        if(it.value().size()!=2) {
            if(why) *why="Selected edges do not form one closed loop: vertex incidence is "+
                         QString::number(it.value().size())+", expected 2";
            return {};
        }
    QVector<OrientedRef> loop;
    QSet<AuthorId> used;
    const auto first=byId.value(selected[0]);
    AuthorId vertex=first->head, start=first->tail;
    loop.append({first->authorId,false}); used.insert(first->authorId);
    while(vertex!=start) {
        AuthorId next;
        for(const auto &candidate:incident.value(vertex))
            if(!used.contains(candidate)) { next=candidate; break; }
        if(next.isEmpty()) { if(why) *why="Selected edges contain a disconnected or open loop"; return {}; }
        const auto edge=byId.value(next);
        const bool reversed=edge->head==vertex;
        if(!reversed && edge->tail!=vertex) { if(why) *why="Selected edge incidence is inconsistent"; return {}; }
        loop.append({next,reversed}); used.insert(next);
        vertex=reversed?edge->tail:edge->head;
        if(loop.size()>selected.size()) { if(why) *why="Selected edges do not close"; return {}; }
    }
    if(used.size()!=selected.size()) {
        if(why) *why="Selected edges contain more than one loop";
        return {};
    }
    return loop;
}

AuthorId EditorDocument::makeFacetFromRefs(const QVector<OrientedRef> &boundary,QString *why)
{
    const bool stringModel=current.document.settings.representation=="string";
    if(boundary.size()<(stringModel?1:3)) {
        if(why) *why=stringModel?"A facet needs at least one oriented edge":"A facet needs at least three oriented edges";
        return {};
    }
    auto document=current.document;
    const AuthorId id=newAuthorId();
    document.facets.append({id,freshLabel(document.facets),boundary,{}});
    Selection selected; selected.facets={id};
    if(!commit(document,selected,"Construct facet "+document.facets.last().sourceLabel)) return {};
    return id;
}

bool EditorDocument::reverseFacet(const AuthorId &id)
{
    auto document=current.document;
    for(auto &facet:document.facets) if(facet.authorId==id) {
        // V08-04: swapping two vertices is an odd permutation, the opposite
        // orientation of the same simplex.
        if(facet.vertices.size()>=2) std::swap(facet.vertices[0],facet.vertices[1]);
        std::reverse(facet.boundary.begin(),facet.boundary.end());
        for(auto &reference:facet.boundary) reference.reversed=!reference.reversed;
        Selection selected; selected.facets={id};
        if(!commit(document,selected,"Reverse facet "+facet.sourceLabel)) return {};
        return true;
    }
    return false;
}

AuthorId EditorDocument::makeBody(const QVector<AuthorId> &selected,
                                  const QString &targetVolume,QString *why)
{
    // V08-02: a string body is a set of facet areas, taken as selected.
    if(current.document.settings.representation=="string") {
        QVector<OrientedRef> boundary;
        for(const auto &id:selected) {
            for(const auto &other:boundary) if(other.target==id) {
                if(why) *why="A facet is selected more than once";
                return {};
            }
            boundary.append({id,false});
        }
        if(boundary.isEmpty()) { if(why) *why="Select at least one facet"; return {}; }
        return makeBodyFromRefs(boundary,targetVolume,why);
    }
    if(current.document.simplex()) {
        const auto shell=orientSimplexShell(selected,why);
        return shell?makeBodyFromRefs(*shell,targetVolume,why):AuthorId();
    }
    if(selected.size()<4) { if(why) *why="Select at least four distinct facets"; return {}; }
    QHash<AuthorId,const Facet *> byId;
    for(const auto &facet:current.document.facets) byId.insert(facet.authorId,&facet);
    QSet<AuthorId> unique;
    struct Use { AuthorId facet; bool reversed; };
    QHash<AuthorId,QVector<Use>> uses;
    for(const auto &id:selected) {
        if(unique.contains(id)) { if(why) *why="A facet is selected more than once"; return {}; }
        unique.insert(id);
        const auto facet=byId.value(id,nullptr);
        if(!facet) { if(why) *why="A selected facet no longer exists"; return {}; }
        for(const auto &edge:facet->boundary) uses[edge.target].append({id,edge.reversed});
    }
    // 21j: an edge used by one selected facet is a rim.  The body may stay
    // open there when the rim lies on a constraint or boundary: its content
    // integral closes the body, or the open side adds no volume (fe/mound.fe,
    // on z = 0); validation names rims that no content integral closes.
    QHash<AuthorId,const Edge *> edgeById;
    for(const auto &edge:current.document.edges) edgeById.insert(edge.authorId,&edge);
    for(auto it=uses.cbegin();it!=uses.cend();++it) {
        if(it.value().size()==2) continue;
        const auto *edge=edgeById.value(it.key(),nullptr);
        const bool onDeclaration=edge && (!edge->properties.constraints.isEmpty() || !edge->properties.boundary.isEmpty());
        if(it.value().size()!=1 || !onDeclaration) {
            if(why) *why="Selected facets are not a closed shell: each edge must occur exactly twice, or once when "
                         "it lies on a constraint or boundary (a rim a content integral can close)";
            return {};
        }
    }
    QHash<AuthorId,bool> orientation;
    QQueue<AuthorId> pending;
    orientation.insert(selected[0],false); pending.enqueue(selected[0]);
    while(!pending.isEmpty()) {
        const auto facet=pending.dequeue();
        for(auto it=uses.cbegin();it!=uses.cend();++it) {
            const auto pair=it.value();
            if(pair.size()!=2) continue;
            int here=pair[0].facet==facet?0:(pair[1].facet==facet?1:-1);
            if(here<0) continue;
            const int other=1-here;
            const bool wanted=!pair[here].reversed ^ orientation.value(facet) ^ pair[other].reversed;
            if(orientation.contains(pair[other].facet)) {
                if(orientation.value(pair[other].facet)!=wanted) {
                    if(why) *why="Selected facets have inconsistent reversed incidence";
                    return {};
                }
            } else { orientation.insert(pair[other].facet,wanted); pending.enqueue(pair[other].facet); }
        }
    }
    if(orientation.size()!=selected.size()) {
        if(why) *why="Selected facets form disconnected shells";
        return {};
    }
    QVector<OrientedRef> boundary;
    for(const auto &id:selected) boundary.append({id,orientation.value(id)});
    // 21k: the orientation propagated from the first facet may face inward.
    // When the closed shell's volume has an advisory value (parameters
    // substituted), the body is assembled with its normals pointing out.
    Body candidate; candidate.boundary=boundary;
    if(const auto volume=current.document.advisoryBodyVolume(candidate); volume && *volume<0)
        for(auto &reference:boundary) reference.reversed=!reference.reversed;
    return makeBodyFromRefs(boundary,targetVolume,why);
}

AuthorId EditorDocument::makeBodyFromRefs(const QVector<OrientedRef> &boundary,
                                          const QString &targetVolume,QString *why)
{
    const bool stringModel=current.document.settings.representation=="string";
    if(!current.document.simplex() && boundary.size()<(stringModel?1:4)) {
        if(why) *why=stringModel?"A body needs at least one oriented facet":"A body needs at least four oriented facets";
        return {};
    }
    if(!targetVolume.isEmpty() && targetVolume.trimmed().isEmpty()) {
        if(why) *why="Target volume cannot contain only whitespace";
        return {};
    }
    auto document=current.document;
    const AuthorId id=newAuthorId();
    std::optional<QString> volume;
    if(!targetVolume.isEmpty()) volume=targetVolume;
    document.bodies.append({id,freshLabel(document.bodies),boundary,volume,{}});
    Selection selected; selected.bodies={id};
    // V08-04: a simplex body is refused when its ridges do not cancel or its
    // facets are not hypersurfaces.
    if(document.simplex())
        return commitChecked(document,selected,"Assemble body "+document.bodies.last().sourceLabel,{id},why)?id:AuthorId();
    if(!commit(document,selected,"Assemble body "+document.bodies.last().sourceLabel)) return {};
    return id;
}

bool EditorDocument::reverseBody(const AuthorId &id)
{
    auto document=current.document;
    for(auto &body:document.bodies) if(body.authorId==id) {
        for(auto &reference:body.boundary) reference.reversed=!reference.reversed;
        Selection selected; selected.bodies={id};
        if(!commit(document,selected,"Reverse body "+body.sourceLabel)) return {};
        return true;
    }
    return false;
}

AuthorId EditorDocument::setParameter(const QString &name,const QString &value)
{
    static const QRegularExpression identifier("^[A-Za-z_][A-Za-z0-9_]*$");
    if(!identifier.match(name).hasMatch() || value.trimmed().isEmpty()) return {};
    auto document=current.document;
    for(auto &parameter:document.parameters) if(parameter.name==name) {
        if(parameter.value==value && parameter.valueFile.isEmpty()) return {};
        parameter.value=value; parameter.valueFile.clear();   // 21e: a value replaces a parameter_file
        const auto id=parameter.authorId;
        return commitChecked(document,current.selection,"Set parameter "+name,{id},nullptr)?id:AuthorId();
    }
    Parameter parameter{newAuthorId(),name,value,false,{},{},{}};
    document.parameters.append(parameter);
    return commitChecked(document,current.selection,"Declare parameter "+name,{parameter.authorId},nullptr)
        ?parameter.authorId:AuthorId();
}

AuthorId EditorDocument::setParameterFile(const QString &name,const QString &file,QString *why)
{
    static const QRegularExpression identifier("^[A-Za-z_][A-Za-z0-9_]*$");
    if(!identifier.match(name).hasMatch()) { if(why) *why="enter a parameter name (letter or underscore first)"; return {}; }
    if(file.trimmed().isEmpty()) { if(why) *why="enter the values file name"; return {}; }
    auto document=current.document;
    for(auto &parameter:document.parameters) if(parameter.name==name) {
        if(parameter.valueFile==file.trimmed()) { if(why) *why="the parameter already reads that file"; return {}; }
        parameter.valueFile=file.trimmed(); parameter.value.clear();
        const auto id=parameter.authorId;
        return commitChecked(document,current.selection,"Read parameter "+name+" from a file",{id},why)?id:AuthorId();
    }
    Parameter parameter{newAuthorId(),name,{},false,{},{},file.trimmed()};
    document.parameters.append(parameter);
    return commitChecked(document,current.selection,"Declare parameter "+name+" from a file",{parameter.authorId},why)
        ?parameter.authorId:AuthorId();
}

bool EditorDocument::setParameterOptimization(const AuthorId &id,bool optimizing,const QString &delta,
                                              const QString &scale,QString *why)
{
    auto document=current.document;
    for(auto &parameter:document.parameters) if(parameter.authorId==id) {
        if(parameter.optimizing==optimizing && parameter.delta==delta.trimmed() && parameter.scale==scale.trimmed()) {
            if(why) *why="The parameter's optimization settings are unchanged";
            return false;
        }
        parameter.optimizing=optimizing;
        parameter.delta=delta.trimmed();
        parameter.scale=scale.trimmed();
        return commitChecked(document,current.selection,(optimizing?"Optimizing parameter ":"Fixed parameter ")+
                             parameter.name,{id},why);
    }
    if(why) *why="Select a parameter row";
    return false;
}

AuthorId EditorDocument::addWarningControl(bool suppress,int number,QString *why)
{
    auto document=current.document;
    const WarningControl item{newAuthorId(),suppress,number};
    document.warningControls.append(item);
    return commitChecked(document,current.selection,QString(suppress?"Suppress":"Unsuppress")+" warning "+
                         QString::number(number),{item.authorId},why)?item.authorId:AuthorId();
}

bool EditorDocument::updateWarningControl(const AuthorId &id,bool suppress,int number,QString *why)
{
    auto document=current.document;
    for(auto &item:document.warningControls) if(item.authorId==id) {
        if(item.suppress==suppress && item.number==number) {
            if(why) *why="The warning line is unchanged";
            return false;
        }
        item.suppress=suppress; item.number=number;
        return commitChecked(document,current.selection,QString(suppress?"Suppress":"Unsuppress")+" warning "+
                             QString::number(number),{id},why);
    }
    if(why) *why="Select a warning line";
    return false;
}

bool EditorDocument::removeWarningControl(const AuthorId &id,QString *why)
{
    auto document=current.document;
    for(int i=0;i<document.warningControls.size();++i) if(document.warningControls[i].authorId==id) {
        const auto item=document.warningControls[i];
        document.warningControls.removeAt(i);
        QStringList owners;
        for(const auto &other:document.warningControls) owners<<other.authorId;
        return commitChecked(document,current.selection,QString("Remove ")+(item.suppress?"suppress":"unsuppress")+
                             "_warning "+QString::number(item.number),owners,why);
    }
    if(why) *why="Select a warning line";
    return false;
}

bool EditorDocument::commitChecked(ModelDocument document,Selection selected,const QString &action,
                                   const QStringList &owners,QString *why)
{
    for(const auto &diagnostic:document.validate())
        if(diagnostic.severity==Diagnostic::Error &&
                (owners.contains(diagnostic.authorId) || diagnostic.authorId.isEmpty())) {
            if(why) *why=diagnostic.message;
            return false;
        }
    if(!commit(document,selected,action)) {
        if(why) { *why=refusal; refusal.clear(); }
        return false;
    }
    return true;
}

namespace {

template<class T>
QString nextFreeLabel(const QVector<T> &items)
{
    QSet<QString> used;
    for(const auto &item:items) used.insert(item.sourceLabel);
    int value=1;
    while(used.contains(QString::number(value))) ++value;
    return QString::number(value);
}

// A datafile value is one whitespace-separated list item; a value with
// top-level spaces is parenthesized so it cannot split (V06 listSafe rule).
QString listItem(QString text)
{
    text=text.trimmed();
    int depth=0; bool spaced=false;
    for(const QChar ch:text) {
        if(ch=='(') ++depth; else if(ch==')') --depth;
        else if(ch.isSpace() && depth==0) spaced=true;
    }
    return spaced?"("+text+")":text;
}

} // namespace

AuthorId EditorDocument::declareConstraint(const QString &formula,const QString &label,
                                           const ConstraintFlags &flags,QString *why)
{
    if(formula.trimmed().isEmpty()) { if(why) *why="A constraint needs a formula"; return {}; }
    auto document=current.document;
    Constraint item;
    item.authorId=newAuthorId();
    item.sourceLabel=label.trimmed().isEmpty()?nextFreeLabel(document.constraints):label.trimmed();
    item.formula=formula.trimmed();
    item.nonnegative=flags.nonnegative; item.nonpositive=flags.nonpositive; item.global=flags.global;
    item.convex=flags.convex; item.nonwall=flags.nonwall;
    document.constraints.append(item);
    return commitChecked(document,current.selection,"Declare constraint "+item.sourceLabel,
                         {item.authorId},why)?item.authorId:AuthorId();
}

bool EditorDocument::updateConstraint(const AuthorId &id,const QString &formula,
                                      const ConstraintFlags &flags,QString *why)
{
    auto document=current.document;
    for(auto &item:document.constraints) if(item.authorId==id) {
        if(item.formula==formula.trimmed() && item.nonnegative==flags.nonnegative &&
                item.nonpositive==flags.nonpositive && item.global==flags.global &&
                item.convex==flags.convex && item.nonwall==flags.nonwall) {
            if(why) *why="The constraint is unchanged";
            return false;
        }
        item.formula=formula.trimmed();
        item.nonnegative=flags.nonnegative; item.nonpositive=flags.nonpositive; item.global=flags.global;
        item.convex=flags.convex; item.nonwall=flags.nonwall;
        return commitChecked(document,current.selection,"Edit constraint "+item.sourceLabel,{id},why);
    }
    if(why) *why="The constraint no longer exists";
    return false;
}

bool EditorDocument::setConstraintFormula(const AuthorId &id,const QString &formula,QString *why)
{
    auto document=current.document;
    for(auto &item:document.constraints) if(item.authorId==id) {
        if(item.formula==formula.trimmed()) { if(why) *why="The formula is unchanged"; return false; }
        item.formula=formula.trimmed();
        return commitChecked(document,current.selection,"Edit constraint "+item.sourceLabel+" formula",
                             {id},why);
    }
    if(why) *why="The constraint no longer exists";
    return false;
}

bool EditorDocument::setIntegrands(const AuthorId &id,const DeclarationIntegrands &value,
                                   bool partnerHitting,QString *why)
{
    DeclarationIntegrands trimmed;
    for(const auto &text:value.energy) trimmed.energy.append(text.trimmed());
    for(const auto &text:value.content) trimmed.content.append(text.trimmed());
    trimmed.contentRank=value.contentRank.trimmed();
    auto document=current.document;
    for(auto &item:document.constraints) if(item.authorId==id) {
        if(partnerHitting) { if(why) *why="partner_hitting is a boundary flag; a constraint has none"; return false; }
        if(item.integrands==trimmed) { if(why) *why="The integrands are unchanged"; return false; }
        item.integrands=trimmed;
        return commitChecked(document,current.selection,"Edit constraint "+item.sourceLabel+" integrands",{id},why);
    }
    for(auto &item:document.boundaries) if(item.authorId==id) {
        if(item.integrands==trimmed && item.partnerHitting==partnerHitting) {
            if(why) *why="The integrands are unchanged";
            return false;
        }
        item.integrands=trimmed; item.partnerHitting=partnerHitting;
        return commitChecked(document,current.selection,"Edit boundary "+item.sourceLabel+" integrands",{id},why);
    }
    if(why) *why="Select a constraint or boundary";
    return false;
}

AuthorId EditorDocument::declareBoundary(int parameterCount,const QVector<QString> &components,
                                         const QString &label,bool convex,bool nonwall,QString *why)
{
    auto document=current.document;
    Boundary item;
    item.authorId=newAuthorId();
    item.sourceLabel=label.trimmed().isEmpty()?nextFreeLabel(document.boundaries):label.trimmed();
    item.parameterCount=parameterCount;
    for(const auto &component:components) item.components.append(component.trimmed());
    item.convex=convex; item.nonwall=nonwall;
    document.boundaries.append(item);
    return commitChecked(document,current.selection,"Declare boundary "+item.sourceLabel,
                         {item.authorId},why)?item.authorId:AuthorId();
}

bool EditorDocument::updateBoundary(const AuthorId &id,int parameterCount,
                                    const QVector<QString> &components,bool convex,bool nonwall,
                                    QString *why)
{
    auto document=current.document;
    for(auto &item:document.boundaries) if(item.authorId==id) {
        QVector<QString> trimmed;
        for(const auto &component:components) trimmed.append(component.trimmed());
        if(item.parameterCount==parameterCount && item.components==trimmed &&
                item.convex==convex && item.nonwall==nonwall) {
            if(why) *why="The boundary is unchanged";
            return false;
        }
        item.parameterCount=parameterCount; item.components=trimmed;
        item.convex=convex; item.nonwall=nonwall;
        QStringList owners{id};
        for(const auto &vertex:document.vertices)
            if(vertex.properties.boundary==id) owners<<vertex.authorId;
        return commitChecked(document,current.selection,"Edit boundary "+item.sourceLabel,owners,why);
    }
    if(why) *why="The boundary no longer exists";
    return false;
}

bool EditorDocument::setBoundaryComponent(const AuthorId &id,int axis,const QString &formula,QString *why)
{
    auto document=current.document;
    for(auto &item:document.boundaries) if(item.authorId==id) {
        if(axis<0 || axis>=item.components.size()) { if(why) *why="No such coordinate function"; return false; }
        if(item.components[axis]==formula.trimmed()) { if(why) *why="The component is unchanged"; return false; }
        item.components[axis]=formula.trimmed();
        return commitChecked(document,current.selection,"Edit boundary "+item.sourceLabel+" x"+
                             QString::number(axis+1),{id},why);
    }
    if(why) *why="The boundary no longer exists";
    return false;
}

bool EditorDocument::removeDeclaration(const AuthorId &id,QString *why)
{
    auto document=current.document;
    auto usedByElement=[&](auto test) {
        for(const auto &v:document.vertices) if(test(v.properties)) return "vertex "+v.sourceLabel;
        for(const auto &e:document.edges) if(test(e.properties)) return "edge "+e.sourceLabel;
        for(const auto &f:document.facets) if(test(f.properties)) return "facet "+f.sourceLabel;
        return QString();
    };
    for(int i=0;i<document.constraints.size();++i) if(document.constraints[i].authorId==id) {
        const auto user=usedByElement([&](const ElementProperties &p) { return p.constraints.contains(id); });
        if(!user.isEmpty()) { if(why) *why="Constraint "+document.constraints[i].sourceLabel+
                                           " is still assigned to "+user; return false; }
        const auto label=document.constraints[i].sourceLabel;
        document.constraints.removeAt(i);
        if(!commit(document,current.selection,"Remove constraint "+label)) return {};
        return true;
    }
    for(int i=0;i<document.boundaries.size();++i) if(document.boundaries[i].authorId==id) {
        const auto user=usedByElement([&](const ElementProperties &p) { return p.boundary==id; });
        if(!user.isEmpty()) { if(why) *why="Boundary "+document.boundaries[i].sourceLabel+
                                           " is still assigned to "+user; return false; }
        const auto label=document.boundaries[i].sourceLabel;
        document.boundaries.removeAt(i);
        if(!commit(document,current.selection,"Remove boundary "+label)) return {};
        return true;
    }
    // V08-01: a quantity or named instance still named by an element, or an
    // instance still listed by a quantity, stays.
    auto namedBy=[&](const AuthorId &target) {
        for(const auto &v:document.vertices) if(v.properties.quantities.contains(target)) return "vertex "+v.sourceLabel;
        for(const auto &e:document.edges) if(e.properties.quantities.contains(target)) return "edge "+e.sourceLabel;
        for(const auto &f:document.facets) if(f.properties.quantities.contains(target)) return "facet "+f.sourceLabel;
        for(const auto &q:document.quantities) for(const auto &use:q.methods)
            if(!use.inlineInstance && use.reference==target) return "quantity "+q.name;
        return QString();
    };
    for(int i=0;i<document.quantities.size();++i) if(document.quantities[i].authorId==id) {
        const auto name=document.quantities[i].name,user=namedBy(id);
        if(!user.isEmpty()) { if(why) *why="Quantity "+name+" is still named by "+user; return false; }
        document.quantities.removeAt(i);
        if(!commit(document,current.selection,"Remove quantity "+name)) return {};
        return true;
    }
    for(int i=0;i<document.methodInstances.size();++i) if(document.methodInstances[i].authorId==id) {
        const auto name=document.methodInstances[i].name,user=namedBy(id);
        if(!user.isEmpty()) { if(why) *why="Method instance "+name+" is still used by "+user; return false; }
        document.methodInstances.removeAt(i);
        if(!commit(document,current.selection,"Remove method instance "+name)) return {};
        return true;
    }
    for(int i=0;i<document.parameters.size();++i) if(document.parameters[i].authorId==id) {
        const auto name=document.parameters[i].name;
        const QRegularExpression word("(^|[^A-Za-z0-9_])"+QRegularExpression::escape(name)+"($|[^A-Za-z0-9_])",
                                      QRegularExpression::CaseInsensitiveOption);
        QStringList texts;
        for(int k=0;k<document.parameters.size();++k) if(k!=i) texts<<document.parameters[k].value;
        // 21j: integrands and content_rank use parameters too.
        auto integrandTexts=[&](const DeclarationIntegrands &in) {
            texts<<in.energy.toList()<<in.content.toList()<<in.contentRank;
        };
        for(const auto &c:document.constraints) { texts<<c.formula; integrandTexts(c.integrands); }
        for(const auto &b:document.boundaries) { texts<<b.components.toList(); integrandTexts(b.integrands); }
        for(const auto &v:document.vertices) texts<<v.coordinates.toList();
        for(const auto &b:document.bodies) { if(b.targetVolume) texts<<*b.targetVolume; if(b.density) texts<<*b.density; }
        auto instanceTexts=[&](const MethodInstance &m) {
            texts<<m.modulus<<m.parameter1<<m.scalarIntegrand<<m.vectorIntegrand.toList()<<m.formIntegrand.toList();
        };
        for(const auto &m:document.methodInstances) instanceTexts(m);
        for(const auto &q:document.quantities) {
            texts<<q.target<<q.modulus<<q.tolerance<<q.volconst;
            for(const auto &use:q.methods) if(use.inlineInstance) instanceTexts(use.instance);
        }
        for(const auto &text:texts) if(word.match(text).hasMatch()) {
            if(why) *why="Parameter "+name+" is still used in '"+text+"'";
            return false;
        }
        document.parameters.removeAt(i);
        if(!commit(document,current.selection,"Remove parameter "+name)) return {};
        return true;
    }
    if(why) *why="No such declaration";
    return false;
}

bool EditorDocument::assignConstraint(const AuthorId &id,bool on,QString *why)
{
    auto document=current.document;
    const auto *item=document.constraint(id);
    if(!item) { if(why) *why="Choose a declared constraint"; return false; }
    const auto label=item->sourceLabel;
    const auto &selected=current.selection;
    QStringList owners; int changed=0;
    auto apply=[&](ElementProperties &properties,const AuthorId &owner) {
        owners<<owner;
        if(on && !properties.constraints.contains(id)) { properties.constraints.append(id); ++changed; }
        if(!on && properties.constraints.removeAll(id)) ++changed;
    };
    for(auto &v:document.vertices) if(selected.vertices.contains(v.authorId)) apply(v.properties,v.authorId);
    for(auto &e:document.edges) if(selected.edges.contains(e.authorId)) apply(e.properties,e.authorId);
    for(auto &f:document.facets) if(selected.facets.contains(f.authorId)) apply(f.properties,f.authorId);
    if(owners.isEmpty()) { if(why) *why="Select vertices, edges or facets first"; return false; }
    if(!changed) { if(why) *why=on?"The selection is already on constraint "+label:
                                  "The selection is not on constraint "+label; return false; }
    return commitChecked(document,selected,(on?"Put selection on constraint ":"Take selection off constraint ")+
                         label,owners,why);
}

bool EditorDocument::assignBoundary(const AuthorId &id,const QVector<QString> &parameters,QString *why)
{
    auto document=current.document;
    const auto *item=document.boundary(id);
    if(!item) { if(why) *why="Choose a declared boundary"; return false; }
    const auto label=item->sourceLabel;
    const int count=item->parameterCount;
    const auto &selected=current.selection;
    if(!selected.vertices.isEmpty() && parameters.size()!=count) {
        if(why) *why="Boundary "+label+" has "+QString::number(count)+" parameter(s); give one value for each";
        return false;
    }
    QVector<QString> values;
    for(const auto &value:parameters) {
        if(value.trimmed().isEmpty()) { if(why) *why="A boundary parameter value is empty"; return false; }
        values<<listItem(value);
    }
    QStringList owners;
    for(auto &v:document.vertices) if(selected.vertices.contains(v.authorId)) {
        owners<<v.authorId; v.properties.boundary=id; v.coordinates=values;
    }
    for(auto &e:document.edges) if(selected.edges.contains(e.authorId)) {
        owners<<e.authorId; e.properties.boundary=id;
    }
    for(auto &f:document.facets) if(selected.facets.contains(f.authorId)) {
        owners<<f.authorId; f.properties.boundary=id;
    }
    if(owners.isEmpty()) { if(why) *why="Select vertices, edges or facets first"; return false; }
    return commitChecked(document,selected,"Put selection on boundary "+label,owners,why);
}

bool EditorDocument::releaseBoundary(QString *why)
{
    auto document=current.document;
    const auto &selected=current.selection;
    QStringList owners;
    for(auto &v:document.vertices) if(selected.vertices.contains(v.authorId) && !v.properties.boundary.isEmpty()) {
        const auto position=current.document.vertexPosition(v);
        if(position.size()!=document.settings.spaceDimension) {
            if(why) *why="Vertex "+v.sourceLabel+"'s boundary point could not be stated as expressions";
            return false;
        }
        owners<<v.authorId; v.coordinates=position; v.properties.boundary.clear();
    }
    for(auto &e:document.edges) if(selected.edges.contains(e.authorId) && !e.properties.boundary.isEmpty()) {
        owners<<e.authorId; e.properties.boundary.clear();
    }
    for(auto &f:document.facets) if(selected.facets.contains(f.authorId) && !f.properties.boundary.isEmpty()) {
        owners<<f.authorId; f.properties.boundary.clear();
    }
    if(owners.isEmpty()) { if(why) *why="No selected element is on a boundary"; return false; }
    return commitChecked(document,selected,"Take selection off its boundary",owners,why);
}

bool EditorDocument::setFixed(bool fixed,QString *why)
{
    auto document=current.document;
    const auto &selected=current.selection;
    int changed=0;
    auto apply=[&](ElementProperties &properties) {
        if(properties.fixed!=fixed) { properties.fixed=fixed; ++changed; }
        if(!fixed) properties.efixed=false;   // 21l: unfixing drops the efixed spelling
    };
    for(auto &v:document.vertices) if(selected.vertices.contains(v.authorId)) apply(v.properties);
    for(auto &e:document.edges) if(selected.edges.contains(e.authorId)) apply(e.properties);
    for(auto &f:document.facets) if(selected.facets.contains(f.authorId)) apply(f.properties);
    if(!changed) { if(why) *why=fixed?"Nothing selected that is not already fixed":
                                     "Nothing selected that is fixed"; return false; }
    if(!commit(document,selected,fixed?"Fix selection":"Unfix selection")) return {};
    return true;
}

QStringList EditorDocument::elementValueKeywords(const QString &kind)
{
    if(kind=="vertex") return {"original"};
    if(kind=="edge") return {"color","density","original"};
    if(kind=="facet") return {"color","frontcolor","backcolor","density","opacity","original"};
    if(kind=="body") return {"pressure","volconst","density","original"};
    return {};
}

bool EditorDocument::setElementValue(const QString &keyword,const QString &value,QString *why)
{
    const auto key=keyword.trimmed().toLower()=="tension"?QString("density"):keyword.trimmed().toLower();
    const auto text=value.trimmed();
    auto document=current.document;
    const auto &selected=current.selection;
    QStringList owners,refused;
    int changed=0;
    auto slot=[&](ElementProperties &p) -> QString * {
        return key=="color"?&p.color:key=="frontcolor"?&p.frontColor:key=="backcolor"?&p.backColor:
               key=="density"?&p.density:key=="opacity"?&p.opacity:key=="original"?&p.original:nullptr;
    };
    auto apply=[&](ElementProperties &p,const QString &kind,const QString &label,const AuthorId &id) {
        if(!elementValueKeywords(kind).contains(key)) { refused<<kind+" "+label+(kind=="vertex"?" (datafile error 2105 followed by 1325)":""); return; }
        auto *target=slot(p);
        if(!target || *target==text) return;
        *target=text; ++changed; owners<<id;
        // The reader's color sets both sides of a facet (measured), so a
        // facet color clears the side colors it overrides.
        if(key=="color" && kind=="facet") { p.frontColor.clear(); p.backColor.clear(); }
    };
    for(auto &v:document.vertices) if(selected.vertices.contains(v.authorId)) apply(v.properties,"vertex",v.sourceLabel,v.authorId);
    for(auto &e:document.edges) if(selected.edges.contains(e.authorId)) apply(e.properties,"edge",e.sourceLabel,e.authorId);
    for(auto &f:document.facets) if(selected.facets.contains(f.authorId)) apply(f.properties,"facet",f.sourceLabel,f.authorId);
    for(auto &b:document.bodies) if(selected.bodies.contains(b.authorId)) {
        if(!elementValueKeywords("body").contains(key)) { refused<<"body "+b.sourceLabel; continue; }
        if(key=="density") {
            const std::optional<QString> next=text.isEmpty()?std::nullopt:std::optional<QString>(text);
            if(b.density==next) continue;
            b.density=next;
        } else {
            auto &target=key=="pressure"?b.pressure:key=="volconst"?b.volconst:b.original;
            if(target==text) continue;
            target=text;
        }
        ++changed; owners<<b.authorId;
    }
    if(!refused.isEmpty()) {
        if(why) *why="The datafile reader does not take "+key+" on "+refused.join(", ")+
                     "; select elements that take it";
        return false;
    }
    if(!changed) { if(why) *why="Nothing selected has a different "+key; return false; }
    return commitChecked(document,selected,(text.isEmpty()?"Clear ":"Set ")+key+
                         (text.isEmpty()?QString():" "+text),owners,why);
}

QStringList EditorDocument::elementFlagKeywords(const QString &kind)
{
    // Measured on the CLI: the vertex, edge and facet readers of
    // src/lexinit.c; unsupported flags cause vertex error 2105 or warnings 2110/2115, and a
    // body line takes no flag (2119).
    if(kind=="vertex") return {"fixed","bare","hit_partner","axial_point"};
    if(kind=="edge") return {"fixed","efixed","no_refine","bare","noncontent"};
    if(kind=="facet") return {"fixed","no_refine","noncontent","no_display","nodisplay"};   // nodisplay: alias
    return {};
}

bool EditorDocument::setElementFlag(const QString &flag,bool on,QString *why)
{
    const auto key=flag.trimmed().toLower();
    auto document=current.document;
    const auto &selected=current.selection;
    QStringList owners,refused;
    int changed=0;
    auto apply=[&](ElementProperties &p,const QString &kind,const QString &label,const AuthorId &id) {
        if(!elementFlagKeywords(kind).contains(key)) {
            refused<<kind+" "+label+(kind=="vertex"?" (datafile error 2105 followed by 1325)":
                                     kind=="edge"?" (warning 2110)":" (warning 2115)");
            return;
        }
        const auto before=p;
        if(key=="fixed" || key=="efixed") {
            // Setting one spelling writes it; clearing either clears fixed.
            p.fixed=on; p.efixed=on && key=="efixed";
        } else if(key=="no_refine") p.noRefine=on;
        else if(key=="bare") p.bare=on;
        else if(key=="hit_partner") p.hitPartner=on;
        else if(key=="axial_point") p.axialPoint=on;
        else if(key=="noncontent") p.noncontent=on;
        else p.noDisplay=on;   // no_display or its alias nodisplay
        if(p.fixed!=before.fixed || p.efixed!=before.efixed || p.noRefine!=before.noRefine ||
           p.bare!=before.bare || p.hitPartner!=before.hitPartner || p.noncontent!=before.noncontent ||
           p.noDisplay!=before.noDisplay || p.axialPoint!=before.axialPoint) { ++changed; owners<<id; }
    };
    for(auto &v:document.vertices) if(selected.vertices.contains(v.authorId)) apply(v.properties,"vertex",v.sourceLabel,v.authorId);
    for(auto &e:document.edges) if(selected.edges.contains(e.authorId)) apply(e.properties,"edge",e.sourceLabel,e.authorId);
    for(auto &f:document.facets) if(selected.facets.contains(f.authorId)) apply(f.properties,"facet",f.sourceLabel,f.authorId);
    for(const auto &b:document.bodies) if(selected.bodies.contains(b.authorId))
        refused<<"body "+b.sourceLabel+" (warning 2119)";
    if(!refused.isEmpty()) {
        if(why) *why=key=="double_axial_point"?doubleAxialGuidance():
            "The datafile reader does not take "+key+" on "+refused.join(", ")+
            ". Select elements that take it";
        return false;
    }
    if(!changed) { if(why) *why=on?"Nothing selected lacks "+key:"Nothing selected has "+key; return false; }
    return commitChecked(document,selected,(on?"Set ":"Clear ")+key,owners,why);
}

namespace {

void trimAttribute(ExtraAttribute &item)
{
    item.name=item.name.trimmed(); item.element=item.element.trimmed().toLower();
    item.type=item.type.trimmed().toLower();
}

} // namespace

AuthorId EditorDocument::declareAttribute(ExtraAttribute attribute,QString *why)
{
    trimAttribute(attribute);
    if(attribute.name.isEmpty()) { if(why) *why="An extra attribute needs a name"; return {}; }
    attribute.authorId=newAuthorId();
    auto document=current.document;
    document.attributes.append(attribute);
    return commitChecked(document,current.selection,"Declare "+attribute.element+" attribute "+attribute.name,
                         {attribute.authorId},why)?attribute.authorId:AuthorId();
}

bool EditorDocument::updateAttribute(const AuthorId &id,ExtraAttribute value,QString *why)
{
    trimAttribute(value);
    value.authorId=id;
    auto document=current.document;
    for(auto &item:document.attributes) if(item.authorId==id) {
        if(item==value) { if(why) *why="The extra attribute is unchanged"; return false; }
        const auto uses=document.attributeUses(id);
        if(value.element!=item.element && !uses.isEmpty()) {
            if(why) *why=QString("%1 %2(s) give %3 a value; clear them before it changes element type")
                             .arg(uses.size()).arg(item.element,item.name);
            return false;
        }
        item=value;
        QStringList owners{id};
        for(const auto &use:uses) owners<<use.element;
        return commitChecked(document,current.selection,"Change extra attribute "+value.name,owners,why);
    }
    if(why) *why="No such extra attribute";
    return false;
}

bool EditorDocument::removeAttribute(const AuthorId &id,QString *why)
{
    auto document=current.document;
    for(int i=0;i<document.attributes.size();++i) if(document.attributes[i].authorId==id) {
        const auto name=document.attributes[i].name;
        const auto uses=document.attributeUses(id);
        if(!uses.isEmpty()) {
            if(why) *why=QString("Extra attribute %1 still has a value on %2 %3%4; clear its values first")
                             .arg(name,uses.first().kind,uses.first().label,
                                  uses.size()>1?QString(" and %1 more").arg(uses.size()-1):QString());
            return false;
        }
        document.attributes.removeAt(i);
        if(!commit(document,current.selection,"Remove extra attribute "+name)) {
            if(why) { *why=refusal; refusal.clear(); }
            return false;
        }
        return true;
    }
    if(why) *why="No such extra attribute";
    return false;
}

AuthorId EditorDocument::declareHeaderArray(HeaderArray array,QString *why)
{
    array.name=array.name.trimmed(); array.type=array.type.trimmed().toLower();
    array.authorId=newAuthorId();
    auto document=current.document;
    document.headerArrays.append(array);
    return commitChecked(document,current.selection,"Declare header array "+array.name,
                         {array.authorId},why)?array.authorId:AuthorId();
}

bool EditorDocument::updateHeaderArray(const AuthorId &id,HeaderArray array,QString *why)
{
    array.name=array.name.trimmed(); array.type=array.type.trimmed().toLower(); array.authorId=id;
    auto document=current.document;
    for(auto &item:document.headerArrays) if(item.authorId==id) {
        if(item==array) { if(why) *why="The header array is unchanged"; return false; }
        item=array;
        return commitChecked(document,current.selection,"Change header array "+array.name,{id},why);
    }
    if(why) *why="No such header array";
    return false;
}

bool EditorDocument::removeHeaderArray(const AuthorId &id,QString *why)
{
    auto document=current.document;
    for(int i=0;i<document.headerArrays.size();++i) if(document.headerArrays[i].authorId==id) {
        const auto name=document.headerArrays[i].name;
        document.headerArrays.removeAt(i);
        if(!commit(document,current.selection,"Remove header array "+name)) {
            if(why) { *why=refusal; refusal.clear(); }
            return false;
        }
        return true;
    }
    if(why) *why="No such header array";
    return false;
}

bool EditorDocument::setAttributeValue(const AuthorId &id,const QString &value,QString *why)
{
    const auto *item=current.document.attribute(id);
    if(!item) { if(why) *why="Choose a declared extra attribute"; return false; }
    const auto attribute=*item;
    const auto text=value.trimmed();
    auto document=current.document;
    const auto &selected=current.selection;
    QStringList owners,refused;
    int changed=0;
    auto apply=[&](QVector<AttributeValue> &extras,const QString &kind,const QString &label,const AuthorId &owner) {
        if(kind!=attribute.element) { refused<<kind+" "+label; return; }
        int at=-1;
        for(int k=0;k<extras.size();++k) if(extras[k].attribute==id) at=k;
        if(text.isEmpty()) {
            if(at<0) return;
            extras.removeAt(at);
        } else if(at>=0) {
            if(extras[at].value==text) return;
            extras[at].value=text;
        } else extras.append({id,text});
        ++changed; owners<<owner;
    };
    for(auto &v:document.vertices) if(selected.vertices.contains(v.authorId))
        apply(v.properties.extras,"vertex",v.sourceLabel,v.authorId);
    for(auto &e:document.edges) if(selected.edges.contains(e.authorId))
        apply(e.properties.extras,"edge",e.sourceLabel,e.authorId);
    for(auto &f:document.facets) if(selected.facets.contains(f.authorId))
        apply(f.properties.extras,"facet",f.sourceLabel,f.authorId);
    for(auto &b:document.bodies) if(selected.bodies.contains(b.authorId))
        apply(b.extras,"body",b.sourceLabel,b.authorId);
    if(!refused.isEmpty()) {
        if(why) *why=attribute.name+" is a "+attribute.element+" attribute, and "+refused.join(", ")+
                     " is not a "+attribute.element+"; the datafile reader misreads it on another element's line";
        return false;
    }
    if(!changed) {
        if(why) *why=text.isEmpty()?"Nothing selected has a value of "+attribute.name:
                                    "Select "+attribute.element+"s that do not already hold this value";
        return false;
    }
    return commitChecked(document,selected,(text.isEmpty()?"Clear ":"Set ")+attribute.name+
                         (text.isEmpty()?QString():" "+text),owners,why);
}

namespace {

void trimInstance(MethodInstance &item)
{
    if(item.authorId.isEmpty()) item.authorId=newAuthorId();
    item.name=item.name.trimmed(); item.method=item.method.trimmed();
    item.modulus=item.modulus.trimmed(); item.parameter1=item.parameter1.trimmed();
    item.kVectorOrder=item.kVectorOrder.trimmed(); item.scalarIntegrand=item.scalarIntegrand.trimmed();
    for(auto &value: item.vectorIntegrand) value=value.trimmed();
    for(auto &value: item.formIntegrand) value=value.trimmed();
}

void trimQuantity(Quantity &item)
{
    if(item.authorId.isEmpty()) item.authorId=newAuthorId();
    item.name=item.name.trimmed(); item.role=item.role.trimmed();
    item.target=item.target.trimmed(); item.modulus=item.modulus.trimmed();
    item.tolerance=item.tolerance.trimmed(); item.volconst=item.volconst.trimmed();
    for(auto &use: item.methods) if(use.inlineInstance) trimInstance(use.instance);
}

} // namespace

AuthorId EditorDocument::declareMethodInstance(MethodInstance instance,QString *why)
{
    instance.authorId.clear();
    trimInstance(instance);
    auto document=current.document;
    document.methodInstances.append(instance);
    return commitChecked(document,current.selection,"Declare method instance "+instance.name,
                         {instance.authorId},why)?instance.authorId:AuthorId();
}

bool EditorDocument::updateMethodInstance(const AuthorId &id,MethodInstance value,QString *why)
{
    auto document=current.document;
    for(auto &item:document.methodInstances) if(item.authorId==id) {
        value.authorId=id; trimInstance(value);
        const auto before=QJsonDocument(document.toJson()).toJson();
        item=value;
        if(QJsonDocument(document.toJson()).toJson()==before) { if(why) *why="The method instance is unchanged"; return false; }
        return commitChecked(document,current.selection,"Edit method instance "+value.name,{id},why);
    }
    if(why) *why="The method instance no longer exists";
    return false;
}

AuthorId EditorDocument::declareQuantity(Quantity quantity,QString *why)
{
    quantity.authorId.clear();
    for(auto &use: quantity.methods) use.instance.authorId.clear();
    trimQuantity(quantity);
    auto document=current.document;
    document.quantities.append(quantity);
    return commitChecked(document,current.selection,"Declare quantity "+quantity.name,
                         {quantity.authorId},why)?quantity.authorId:AuthorId();
}

bool EditorDocument::updateQuantity(const AuthorId &id,Quantity value,QString *why)
{
    auto document=current.document;
    for(auto &item:document.quantities) if(item.authorId==id) {
        value.authorId=id; trimQuantity(value);
        const auto before=QJsonDocument(document.toJson()).toJson();
        item=value;
        if(QJsonDocument(document.toJson()).toJson()==before) { if(why) *why="The quantity is unchanged"; return false; }
        return commitChecked(document,current.selection,"Edit quantity "+value.name,{id},why);
    }
    if(why) *why="The quantity no longer exists";
    return false;
}

bool EditorDocument::setIntegrand(const AuthorId &owner,int method,const QString &kind,int component,
                                  const QString &text,QString *why)
{
    auto document=current.document;
    MethodInstance *target=nullptr; QString label;
    for(auto &item:document.methodInstances) if(item.authorId==owner && method<0) {
        target=&item; label="method instance "+item.name;
    }
    for(auto &item:document.quantities) if(item.authorId==owner) {
        if(method<0 || method>=item.methods.size() || !item.methods[method].inlineInstance) {
            if(why) *why="Quantity "+item.name+" has no inline method "+QString::number(method+1);
            return false;
        }
        target=&item.methods[method].instance;
        label="quantity "+item.name+(item.methods.size()>1?" method "+QString::number(method+1):QString());
    }
    if(!target) { if(why) *why="Select a quantity or method instance row"; return false; }
    const auto value=text.trimmed();
    QString field;
    if(kind=="scalar") {
        if(target->scalarIntegrand==value) { if(why) *why="The integrand is unchanged"; return false; }
        target->scalarIntegrand=value; field="scalar integrand";
    } else if(kind=="vector" || kind=="form") {
        auto &values=kind=="vector"?target->vectorIntegrand:target->formIntegrand;
        if(component<0 || component>values.size()) { if(why) *why="No such integrand component"; return false; }
        if(component==values.size()) values.append(value);
        else if(values[component]==value) { if(why) *why="The component is unchanged"; return false; }
        else values[component]=value;
        field=kind+" q"+QString::number(component+1);
    } else { if(why) *why="Unknown integrand kind "+kind; return false; }
    return commitChecked(document,current.selection,"Edit "+label+" "+field,{owner},why);
}

bool EditorDocument::assignQuantity(const AuthorId &id,bool on,QString *why)
{
    auto document=current.document;
    const auto name=document.quantityTargetName(id);
    if(name.isEmpty()) { if(why) *why="Choose a declared quantity or method instance"; return false; }
    const auto &selected=current.selection;
    QStringList owners; int changed=0;
    auto apply=[&](ElementProperties &properties,const AuthorId &owner) {
        owners<<owner;
        if(on && !properties.quantities.contains(id)) { properties.quantities.append(id); ++changed; }
        if(!on && properties.quantities.removeAll(id)) ++changed;
    };
    for(auto &v:document.vertices) if(selected.vertices.contains(v.authorId)) apply(v.properties,v.authorId);
    for(auto &e:document.edges) if(selected.edges.contains(e.authorId)) apply(e.properties,e.authorId);
    for(auto &f:document.facets) if(selected.facets.contains(f.authorId)) apply(f.properties,f.authorId);
    if(owners.isEmpty()) { if(why) *why="Select vertices, edges or facets first"; return false; }
    if(!changed) { if(why) *why=on?"The selection already names "+name:"The selection does not name "+name; return false; }
    return commitChecked(document,selected,(on?"Selection names ":"Selection stops naming ")+name,owners,why);
}

bool EditorDocument::setBodyVolume(const AuthorId &id,const QString &value)
{
    if(!value.isEmpty() && value.trimmed().isEmpty()) return false;
    auto document=current.document;
    for(auto &body:document.bodies) if(body.authorId==id) {
        const std::optional<QString> next=value.isEmpty()?std::optional<QString>{}:
                                                        std::optional<QString>{value};
        if(body.targetVolume==next) return false;
        body.targetVolume=next;
        Selection selected; selected.bodies={id};
        if(!commit(document,selected,"Assign body "+body.sourceLabel+" volume")) return {};
        return true;
    }
    return false;
}

bool EditorDocument::setModelSettings(const ModelSettings &settings,QString *why)
{
    auto document=current.document;
    ModelSettings value=settings;
    value.spaceDimension=document.settings.spaceDimension;
    // V08-04: only a simplex model states its surface dimension.
    if(value.representation!="simplex") value.surfaceDimension=2;
    value.integralOrder=value.integralOrder.trimmed();
    value.integralOrder1D=value.integralOrder1D.trimmed();
    value.integralOrder2D=value.integralOrder2D.trimmed();
    value.symmetryGroup=value.symmetryGroup.trimmed();
    value.constraintTolerance=value.constraintTolerance.trimmed();   // 21n
    value.scaleLimit=value.scaleLimit.trimmed();
    value.gravityConstant=value.gravityConstant.trimmed();
    for(auto it=value.physicalSettings.begin();it!=value.physicalSettings.end();++it)
        it.value()=it.value().trimmed();
    for(auto &row:value.mobilityTensor) for(auto &entry:row) entry=entry.trimmed();
    // Identity lines come from the imported source, never from a form edit.
    value.identityMetadata=document.settings.identityMetadata;
    value.identityObservations=document.settings.identityObservations;
    for(auto it=value.legacyEnergies.begin();it!=value.legacyEnergies.end();++it)
        it.value()=it.value().trimmed();
    for(auto *text:{&value.evolution.autochop,&value.evolution.diffusion,&value.evolution.scale})   // 21o
        *text=text->trimmed();
    for(auto *matrix:{&value.periods,&value.displayPeriods})
        for(auto &row:*matrix) for(auto &entry:row) entry=entry.trimmed();
    for(auto *name:{&value.lengthMethodName,&value.areaMethodName,&value.volumeMethodName})   // 21p
        *name=name->trimmed();
    for(auto &component:value.hessianNormal) component=component.trimmed();
    {   // 21u
        auto &mv=value.metricView;
        for(auto *matrix:{&mv.metric,&mv.viewMatrix,&mv.clipCoeff})
            for(auto &row:*matrix) for(auto &entry:row) entry=entry.trimmed();
        for(auto *list:{&mv.displayOrigin,&mv.sliceCoeff}) for(auto &entry:*list) entry=entry.trimmed();
        for(auto *text:{&mv.metricKind,&mv.conformalMetric,&mv.zoomVertex,&mv.zoomRadius}) *text=text->trimmed();
    }
    const auto &old=document.settings;
    if(value.representation==old.representation && value.order==old.order &&
            value.lagrangeOrder==old.lagrangeOrder && value.integralOrder==old.integralOrder &&
            value.integralOrder1D==old.integralOrder1D && value.integralOrder2D==old.integralOrder2D &&
            value.periodic==old.periodic && value.periods==old.periods &&
            value.displayPeriods==old.displayPeriods && value.symmetryGroup==old.symmetryGroup &&
            value.torusDisplay==old.torusDisplay && value.viewTransformKind==old.viewTransformKind &&
            value.viewTransforms==old.viewTransforms && value.viewSwapColors==old.viewSwapColors &&
            value.viewTransformColors==old.viewTransformColors &&
            value.surfaceDimension==old.surfaceDimension && value.keepMacros==old.keepMacros &&
            value.keepOriginals==old.keepOriginals && value.loadLibraries==old.loadLibraries &&
            value.symmetricContent==old.symmetricContent &&
            value.constraintTolerance==old.constraintTolerance && value.scaleLimit==old.scaleLimit &&
            value.gravityConstant==old.gravityConstant && value.legacyEnergies==old.legacyEnergies &&
            value.physicalSettings==old.physicalSettings && value.mobilityTensor==old.mobilityTensor &&
            value.evolution==old.evolution && value.lengthMethodName==old.lengthMethodName &&
            value.areaMethodName==old.areaMethodName && value.volumeMethodName==old.volumeMethodName &&
            value.hessianNormal==old.hessianNormal && value.metricView==old.metricView) {
        if(why) *why="The model settings are unchanged";
        return false;
    }
    document.settings=value;
    // V08-03: edges and facets own wrap diagnostics, so a periodic setting
    // that would strand a wrap (or break a facet's crossings) is refused.
    QStringList owners{document.authorId};
    for(const auto &edge:document.edges) owners<<edge.authorId;
    for(const auto &facet:document.facets) owners<<facet.authorId;
    for(const auto &body:document.bodies) owners<<body.authorId;
    QString order=value.order=="lagrange"?"lagrange_order "+QString::number(value.lagrangeOrder):value.order;
    if(value.representation=="simplex") order="surface_dimension "+QString::number(value.surfaceDimension)+" "+order;
    QString quotient=value.periodic;
    if(!value.symmetryGroup.isEmpty()) quotient+=(quotient.isEmpty()?"":" ")+QString("symmetry_group ")+value.symmetryGroup;
    if(!value.torusDisplay.isEmpty()) quotient+=(quotient.isEmpty()?"":" ")+QString("display ")+value.torusDisplay;   // 21t1
    return commitChecked(document,current.selection,"Model settings "+value.representation+" "+order+
                         (quotient.isEmpty()?QString():" "+quotient),owners,why);
}

bool EditorDocument::setEdgeMidpoint(const AuthorId &edgeId,const AuthorId &vertex,QString *why)
{
    auto document=current.document;
    for(auto &edge:document.edges) if(edge.authorId==edgeId) {
        if(edge.midpoint==vertex) { if(why) *why="The edge already has this midpoint"; return false; }
        edge.midpoint=vertex;
        QString label="generated";
        for(const auto &item:document.vertices) if(item.authorId==vertex) label="vertex "+item.sourceLabel;
        Selection selected; selected.edges={edgeId};
        return commitChecked(document,selected,"Edge "+edge.sourceLabel+" midpoint "+label,
                             {document.authorId,edgeId},why);
    }
    if(why) *why="Select one edge";
    return false;
}

bool EditorDocument::setEdgeWrap(const AuthorId &edgeId,const QVector<int> &wrap,const QString &wrapCode,
                                 QString *why)
{
    auto document=current.document;
    for(auto &edge:document.edges) if(edge.authorId==edgeId) {
        QVector<int> value=wrap;
        if(std::all_of(value.cbegin(),value.cend(),[](int entry) { return entry==0; })) value.clear();
        const auto code=wrapCode.trimmed();
        if(edge.wrap==value && edge.wrapCode==code) { if(why) *why="The edge already has this wrap"; return false; }
        edge.wrap=value; edge.wrapCode=code;
        // The edge, every facet that uses it and every edge joining the same
        // two vertices own the diagnostics this change can cause.
        QStringList owners{edgeId};
        for(const auto &other:document.edges)
            if((other.tail==edge.tail && other.head==edge.head) || (other.tail==edge.head && other.head==edge.tail))
                owners<<other.authorId;
        for(const auto &facet:document.facets)
            for(const auto &reference:facet.boundary) if(reference.target==edgeId) owners<<facet.authorId;
        QString text=code.isEmpty()?QString():"wrap "+code;
        if(code.isEmpty()) {
            QStringList symbols;
            for(int axis=0;axis<document.settings.spaceDimension;++axis) {
                const int entry=value.value(axis,0);
                symbols<<(entry>0?"+":entry<0?"-":"*");
            }
            text=symbols.join(' ');
        }
        Selection selected; selected.edges={edgeId};
        return commitChecked(document,selected,"Edge "+edge.sourceLabel+" wrap "+text,owners,why);
    }
    if(why) *why="Select one edge";
    return false;
}

std::optional<QVector<AuthorId>> EditorDocument::verticesByLabel(const QString &labels,QString *why) const
{
    QVector<AuthorId> result;
    for(const auto &label:labels.split(QRegularExpression("[\\s,]+"),Qt::SkipEmptyParts)) {
        AuthorId id;
        for(const auto &vertex:current.document.vertices) if(vertex.sourceLabel==label) id=vertex.authorId;
        if(id.isEmpty()) { if(why) *why="There is no vertex "+label; return std::nullopt; }
        result<<id;
    }
    return result;
}

AuthorId EditorDocument::makeSimplexFacet(const QVector<AuthorId> &vertices,QString *why)
{
    if(!current.document.simplex()) {
        if(why) *why="Only a simplex model states facets as vertex lists; this document is "+
                     current.document.settings.representation;
        return {};
    }
    auto document=current.document;
    const AuthorId id=newAuthorId();
    Facet facet; facet.authorId=id; facet.sourceLabel=freshLabel(document.facets); facet.vertices=vertices;
    document.facets.append(facet);
    Selection selected; selected.facets={id};
    return commitChecked(document,selected,"Simplex facet "+facet.sourceLabel+" ("+
                         document.simplexVertexText(document.facets.last())+")",{id},why)?id:AuthorId();
}

bool EditorDocument::setSimplexFacetVertices(const AuthorId &id,const QVector<AuthorId> &vertices,QString *why)
{
    if(!current.document.simplex()) { if(why) *why="The document is not a simplex model"; return false; }
    auto document=current.document;
    for(auto &facet:document.facets) if(facet.authorId==id) {
        if(facet.vertices==vertices) { if(why) *why="The facet already lists these vertices"; return false; }
        facet.vertices=vertices;
        QStringList owners{id};
        for(const auto &body:document.bodies)
            for(const auto &reference:body.boundary) if(reference.target==id) owners<<body.authorId;
        Selection selected; selected.facets={id};
        return commitChecked(document,selected,"Simplex facet "+facet.sourceLabel+" ("+
                             document.simplexVertexText(facet)+")",owners,why);
    }
    if(why) *why="Select one facet";
    return false;
}

std::optional<QVector<OrientedRef>> EditorDocument::orientSimplexShell(const QVector<AuthorId> &selected,
                                                                       QString *why) const
{
    const auto &document=current.document;
    const int k=document.settings.surfaceDimension;
    if(selected.size()<k+2) {
        if(why) *why="Select at least "+QString::number(k+2)+" distinct simplex facets";
        return std::nullopt;
    }
    QHash<AuthorId,const Facet *> byId;
    QHash<AuthorId,QString> labels;
    for(const auto &facet:document.facets) byId.insert(facet.authorId,&facet);
    for(const auto &vertex:document.vertices) labels.insert(vertex.authorId,vertex.sourceLabel);
    auto less=[](const QString &a,const QString &b) { return a.size()!=b.size()?a.size()<b.size():a<b; };
    auto sign=[&](QVector<QString> list) {
        int result=1;
        for(int i=0;i<list.size();++i) for(int j=i+1;j<list.size();++j) if(less(list[j],list[i])) result=-result;
        return result;
    };
    // Each ridge (sorted labels) with the facets using it and the sign each
    // induces on it in the facet's own orientation.
    struct Use { AuthorId facet; int sign; };
    QHash<QString,QVector<Use>> ridges;
    QSet<AuthorId> unique;
    for(const auto &id:selected) {
        if(unique.contains(id)) { if(why) *why="A facet is selected more than once"; return std::nullopt; }
        unique.insert(id);
        const auto *facet=byId.value(id,nullptr);
        if(!facet || facet->vertices.size()!=k+1) {
            if(why) *why="Every selected facet must be a simplex of "+QString::number(k+1)+" vertices";
            return std::nullopt;
        }
        QVector<QString> names;
        for(const auto &vertex:facet->vertices) names<<labels.value(vertex);
        for(int i=0;i<names.size();++i) {
            auto ridge=names; ridge.removeAt(i);
            const int induced=(i%2?-1:1)*sign(ridge);
            std::sort(ridge.begin(),ridge.end(),less);
            ridges[QStringList(ridge.cbegin(),ridge.cend()).join(' ')].append({id,induced});
        }
    }
    for(auto it=ridges.cbegin();it!=ridges.cend();++it)
        if(it.value().size()!=2) {
            if(why) *why="Selected facets are not a closed hypersurface: ridge ("+it.key()+") is used "+
                         QString::number(it.value().size())+" time(s), expected 2";
            return std::nullopt;
        }
    // Keep the first facet's orientation and propagate: two facets sharing
    // a ridge must induce opposite signs on it.
    QHash<AuthorId,int> orientation;
    QQueue<AuthorId> pending;
    orientation.insert(selected[0],1); pending.enqueue(selected[0]);
    while(!pending.isEmpty()) {
        const auto facet=pending.dequeue();
        for(auto it=ridges.cbegin();it!=ridges.cend();++it) {
            const auto &pair=it.value();
            const int here=pair[0].facet==facet?0:(pair[1].facet==facet?1:-1);
            if(here<0) continue;
            const auto &other=pair[1-here];
            const int wanted=-orientation.value(facet)*pair[here].sign*other.sign;
            if(orientation.contains(other.facet)) {
                if(orientation.value(other.facet)!=wanted) {
                    if(why) *why="Selected facets are not orientable consistently across ridge ("+it.key()+")";
                    return std::nullopt;
                }
            } else { orientation.insert(other.facet,wanted); pending.enqueue(other.facet); }
        }
    }
    if(orientation.size()!=selected.size()) {
        if(why) *why="Selected facets form disconnected hypersurfaces";
        return std::nullopt;
    }
    QVector<OrientedRef> boundary;
    for(const auto &id:selected) boundary.append({id,orientation.value(id)<0});
    return boundary;
}

EditorDocument::ValidityReport EditorDocument::report() const
{
    ValidityReport result;
    result.diagnostics=current.document.validate();
    // 21e: a name the model does not declare may be a macro of the kept
    // text; say what it stands for instead of "not declared".
    static const QRegularExpression undeclared("^(.*)'([A-Za-z_][A-Za-z0-9_]*)' is not a declared parameter or variable");
    for(auto &diagnostic:result.diagnostics) {
        if(diagnostic.code!="unknown_symbol") continue;
        const auto match=undeclared.match(diagnostic.message);
        if(!match.hasMatch()) continue;
        for(const auto &binding:macroBindings(diagnostic.authorId)) if(binding.name==match.captured(2)) {
            diagnostic.code="macro_binding";
            diagnostic.message=match.captured(1)+"'"+binding.name+"' is datafile macro "+binding.name+" = "+
                               binding.body+" (line "+QString::number(binding.line)+"), read as "+binding.expansion;
            break;
        }
    }
    QHash<AuthorId,const Vertex *> vertices;
    QHash<AuthorId,const Edge *> edges;
    for(const auto &vertex:current.document.vertices) vertices.insert(vertex.authorId,&vertex);
    for(const auto &edge:current.document.edges) edges.insert(edge.authorId,&edge);
    const auto cell=current.document.torus()?current.document.numericPeriods():std::nullopt;
    auto problem=[&](const AuthorId &id) {
        QStringList messages;
        for(const auto &diagnostic:result.diagnostics)
            if(diagnostic.authorId==id && diagnostic.severity==Diagnostic::Error)
                messages<<diagnostic.message;
        return messages.join("; ");
    };
    for(const auto &facet:current.document.facets) {
        FacetReport entry; entry.authorId=facet.authorId; entry.label=facet.sourceLabel;
        entry.problem=problem(facet.authorId); entry.valid=entry.problem.isEmpty();
        // V08-04: a simplex facet's vertex list, orientation and content;
        // a triangle in R^3 also has the normal its vertex order gives.
        if(current.document.simplex()) {
            entry.vertices=current.document.simplexVertexText(facet);
            entry.orientation=current.document.simplexOrientationText(facet);
            entry.content=current.document.simplexContent(facet);
            QVector<QVector3D> corners;
            for(const auto &id:facet.vertices) {
                const auto vertex=vertices.value(id,nullptr);
                if(!vertex || vertex->coordinates.size()!=3) break;
                double xyz[3]; bool all=true;
                for(int axis=0;axis<3;++axis) {
                    bool ok=false; xyz[axis]=QLocale::c().toDouble(vertex->coordinates[axis],&ok);
                    all=all && ok && qIsFinite(xyz[axis]);
                }
                if(!all) break;
                corners<<QVector3D(xyz[0],xyz[1],xyz[2]);
            }
            if(corners.size()==3 && facet.vertices.size()==3) {
                const auto normal=QVector3D::crossProduct(corners[1]-corners[0],corners[2]-corners[0]);
                if(normal.lengthSquared()>1e-24f) {
                    entry.hasNormal=true; entry.normal=normal.normalized();
                    entry.centroid=(corners[0]+corners[1]+corners[2])/3;
                }
            }
            result.facets.append(entry);
            continue;
        }
        QVector<QVector3D> points;
        // V08-03: a torus facet's vertices are unwrapped along its edges'
        // crossings, so the normal is the covering-space polygon's.
        QVector3D offset;
        for(const auto &reference:facet.boundary) {
            const auto edge=edges.value(reference.target,nullptr);
            if(!edge) { points.clear(); break; }
            const auto vertex=vertices.value(reference.reversed?edge->head:edge->tail,nullptr);
            // 21k: coordinates that name parameters (or a boundary vertex's
            // parameter values) are evaluated with the declared values.
            const auto position=vertex?current.document.advisoryPosition(*vertex):std::nullopt;
            if(!position || position->size()<3) { points.clear(); break; }
            points.append(QVector3D(float((*position)[0]),float((*position)[1]),float((*position)[2]))+offset);
            if(cell) for(int i=0;i<edge->wrap.size() && i<cell->size();++i)
                for(int axis=0;axis<3 && axis<(*cell)[i].size();++axis)
                    offset[axis]+=float((reference.reversed?-1:1)*edge->wrap[i]*(*cell)[i][axis]);
        }
        if(points.size()>=3) {
            QVector3D normal,centroid;
            for(int i=0;i<points.size();++i) {
                const auto a=points[i],b=points[(i+1)%points.size()];
                normal+=QVector3D((a.y()-b.y())*(a.z()+b.z()),
                                  (a.z()-b.z())*(a.x()+b.x()),
                                  (a.x()-b.x())*(a.y()+b.y()));
                centroid+=a;
            }
            if(normal.lengthSquared()>1e-24f) {
                entry.hasNormal=true; entry.normal=normal.normalized();
                entry.centroid=centroid/points.size();
            }
        }
        result.facets.append(entry);
    }
    for(const auto &body:current.document.bodies) {
        BodyReport entry; entry.authorId=body.authorId; entry.label=body.sourceLabel;
        entry.targetVolume=body.targetVolume.value_or(QString());
        entry.problem=problem(body.authorId); entry.valid=entry.problem.isEmpty();
        if(current.document.simplex()) entry.content=current.document.bodyContent(body);
        entry.volume=current.document.advisoryBodyVolume(body);
        if(entry.volume)
            entry.orientation=QString(*entry.volume<0?"inward":"outward")+" (encloses "+
                              QString::number(*entry.volume,'g',6)+")";
        else if(current.document.settings.representation=="soapfilm" && current.document.settings.spaceDimension==3 &&
                !current.document.torus() && current.document.settings.symmetryGroup.isEmpty())
            entry.orientation="not evaluated (open, or a coordinate has no advisory value); Preview asks the engine";
        result.bodies.append(entry);
    }
    int errors=0;
    for(const auto &diagnostic:result.diagnostics) errors+=diagnostic.severity==Diagnostic::Error;
    result.valid=errors==0;
    const int warnings=result.diagnostics.size()-errors;
    result.summary=result.valid?QString("Valid author topology - ready to preview")+
        (warnings?QString(" (%1 warning(s); the engine decides)").arg(warnings):QString()):
        QString::number(errors)+" authoring error(s); Preview and Apply are blocked";
    return result;
}

namespace {

QString firstProblem(const QList<SourceDiagnostic> &diagnostics)
{
    for(const auto &diagnostic:diagnostics)
        if(diagnostic.severity==Diagnostic::Error)
            return QString("line %1: %2").arg(diagnostic.line).arg(diagnostic.message);
    return QString("the text is not a valid model");
}

}

void EditorDocument::takeImport(State &state,const SourceDocument &imported)
{
    state.opaque=imported.opaqueRegions(); state.aliases=imported.aliasSpellings();
    state.macros=imported.macros(); state.startup=imported.startupFiles(); state.read=imported.readSection();
    state.kept=imported.keptSource();
    state.links.clear();
    const auto &d=imported.document();
    state.links.reserve(d.vertices.size()+d.edges.size()+d.facets.size()+d.bodies.size()+
                        d.parameters.size()+d.headerArrays.size()+d.constraints.size()+
                        d.boundaries.size()+d.methodInstances.size()+d.quantities.size()+1);
    auto take=[&](const AuthorId &id) { state.links.insert(id,imported.links(id)); };
    take(d.authorId);
    for(const auto &item:d.parameters) take(item.authorId);
    for(const auto &item:d.headerArrays) take(item.authorId);
    for(const auto &item:d.constraints) take(item.authorId);
    for(const auto &item:d.boundaries) take(item.authorId);
    for(const auto &item:d.methodInstances) take(item.authorId);
    for(const auto &item:d.quantities) take(item.authorId);
    for(const auto &item:d.vertices) take(item.authorId);
    for(const auto &item:d.edges) take(item.authorId);
    for(const auto &item:d.facets) take(item.authorId);
    for(const auto &item:d.bodies) take(item.authorId);
}

QVector<EditorDocument::MacroBinding> EditorDocument::macroBindings(const AuthorId &owner) const
{
    QVector<MacroBinding> result;
    const auto spans=current.links.value(owner);
    for(const auto &macro:current.macros) {
        for(const auto &use:macro.uses) {
            if(use.inMacro || use.inRead) continue;
            bool inside=false;
            for(const auto &span:spans) {
                // The document's primary link is the whole file.
                if(owner==current.document.authorId && span.role=="primary") continue;
                inside|=use.source.byteBegin>=span.byteBegin && use.source.byteEnd<=span.byteEnd;
            }
            if(!inside) continue;
            const int line=int(current.source.left(macro.source.byteBegin).count('\n'))+1;
            bool seen=false;
            for(const auto &binding:result) seen|=binding.name==macro.name && binding.line==line;
            if(!seen) result.append({macro.name,macro.body,use.expansion,line});
        }
    }
    return result;
}

QStringList EditorDocument::ownersAt(const QVector<qsizetype> &offsets,qint64 *steps) const
{
    // FIX-508: one pass over the text. Every owned span is listed once in the
    // order that decides between overlapping owners; the offsets ascend, so
    // spans are opened by start and closed by end.
    struct Span { qsizetype begin,end; const char *kind; const QString *name; };
    QVector<Span> spans;
    const auto &d=current.document;
    for(const auto &macro:current.macros)
        spans.append({macro.source.byteBegin,macro.source.byteEnd,"macro ",&macro.name});
    auto add=[&](const AuthorId &id,const char *kind,const QString &name) {
        const auto found=current.links.constFind(id);
        if(found==current.links.cend()) return;
        for(const auto &span:*found)
            if(span.role=="primary") spans.append({span.byteBegin,span.byteEnd,kind,&name});
    };
    for(const auto &item:d.parameters) add(item.authorId,"parameter ",item.name);
    for(const auto &item:d.headerArrays) add(item.authorId,"header array ",item.name);
    for(const auto &item:d.constraints) add(item.authorId,"constraint ",item.sourceLabel);
    for(const auto &item:d.boundaries) add(item.authorId,"boundary ",item.sourceLabel);
    for(const auto &item:d.methodInstances) add(item.authorId,"method instance ",item.name);
    for(const auto &item:d.quantities) add(item.authorId,"quantity ",item.name);
    for(const auto &item:d.vertices) add(item.authorId,"vertex ",item.sourceLabel);
    for(const auto &item:d.edges) add(item.authorId,"edge ",item.sourceLabel);
    for(const auto &item:d.facets) add(item.authorId,"facet ",item.sourceLabel);
    for(const auto &item:d.bodies) add(item.authorId,"body ",item.sourceLabel);
    // A constraint's integrand lines are source-only continuations of it.
    for(const auto &region:current.opaque)
        spans.append({region.source.byteBegin,region.source.byteEnd,"",&region.label});
    QVector<int> byBegin(spans.size());
    std::iota(byBegin.begin(),byBegin.end(),0);
    std::stable_sort(byBegin.begin(),byBegin.end(),[&](int a,int b) { return spans[a].begin<spans[b].begin; });
    std::priority_queue<int,std::vector<int>,std::greater<int>> open;   // the first in the list wins
    qsizetype next=0;
    qint64 work=spans.size();
    QStringList result;
    result.reserve(offsets.size());
    for(const auto offset:offsets) {
        for(;next<byBegin.size() && spans[byBegin[next]].begin<=offset;++next,++work) open.push(byBegin[next]);
        for(;!open.empty() && spans[open.top()].end<=offset;++work) open.pop();
        ++work;
        if(!open.empty()) result<<QLatin1String(spans[open.top()].kind)+*spans[open.top()].name;
        else if(current.read && offset>=current.read->source.byteBegin) result<<"the read section";
        else result<<"the header";
    }
    if(steps) *steps=work;
    return result;
}

bool EditorDocument::setMacroBody(int index,const QString &body,QString *why)
{
    if(!current.preserved || index<0 || index>=current.macros.size()) {
        if(why) *why="the model text has no such macro";
        return false;
    }
    if(current.macros[index].body==body.trimmed()) { if(why) *why="the replacement is unchanged"; return false; }
    const auto source=SourceDocument::importRoot(current.source,{},&current.document);
    const auto bytes=source.withMacroBody(index,body,why);
    if(!bytes) return false;
    const auto imported=SourceDocument::importRoot(*bytes,{},&current.document);
    if(!imported.currentTextValid()) {
        if(why) *why="the text would not be valid: "+(imported.diagnostics().isEmpty()?QString():
                                                     imported.diagnostics().first().message);
        return false;
    }
    State state;
    state.document=imported.document(); state.selection=current.selection;
    state.source=*bytes; state.preserved=true;
    takeImport(state,imported);
    state.action="Set macro "+current.macros[index].name;
    push(state);
    return true;
}

bool EditorDocument::openSource(const QByteArray &bytes,const QString &path,QString *why,
                                QList<SourceDiagnostic> *diagnostics)
{
    const auto imported=SourceDocument::importRoot(bytes,path);
    if(diagnostics) *diagnostics=imported.diagnostics();
    if(!imported.currentTextValid()) {
        if(why) *why=firstProblem(imported.diagnostics());
        return false;
    }
    State state;
    state.document=imported.document(); state.source=bytes; state.preserved=true;
    takeImport(state,imported);
    state.action="Open "+(path.isEmpty()?QString("model text"):QFileInfo(path).fileName());
    establishState(state);
    currentImport=imported;
    applied.clear(); appliedPath.clear();
    return true;
}

bool EditorDocument::applyText(const QByteArray &bytes,QString *why,QList<SourceDiagnostic> *diagnostics)
{
    if(bytes==current.source) { if(why) *why="the text is unchanged"; return false; }
    // Nodes keep their AuthorIds by `// @author` comment or label match.
    const auto imported=SourceDocument::importRoot(bytes,{},&current.document);
    if(diagnostics) *diagnostics=imported.diagnostics();
    if(!imported.currentTextValid()) {
        if(why) *why=firstProblem(imported.diagnostics());
        return false;
    }
    State state;
    state.document=imported.document(); state.source=bytes; state.preserved=true;
    takeImport(state,imported);
    state.action="Edit model text";
    push(state);
    currentImport=imported;
    // 21b: the text is valid; an ambiguous identity is said as a warning.
    if(diagnostics && !imported.identityChange().isEmpty())
        diagnostics->append({Diagnostic::Warning,"identity_changed",imported.identityChange(),
                             imported.rootFile().authorId,{},0,1,1,false});
    return true;
}

bool EditorDocument::formatText(QString *why)
{
    if(!current.preserved) { if(why) *why="the text is already the generated form"; return false; }
    if(!current.opaque.isEmpty()) {
        if(why) *why=QString("%1 source-only region(s) would be dropped; the generated text holds only "
                             "what the editors show").arg(current.opaque.size());
        return false;
    }
    if(!current.kept.isEmpty()) {
        if(why) *why="the generated text would drop "+current.kept.join(", ");
        return false;
    }
    State state;
    state.document=current.document; state.selection=current.selection;
    state.source=current.document.emitCanonical().source; state.action="Format model text";
    push(state);
    return true;
}

QByteArray EditorDocument::serializeDocument() const
{
    auto json=current.document.toJson();
    // Additive, optional field: format_version stays 1.
    if(current.preserved)
        json.insert("source",QJsonObject{{"encoding","base64"},
                                         {"bytes",QString::fromLatin1(current.source.toBase64())}});
    return QJsonDocument(json).toJson(QJsonDocument::Indented);
}

bool EditorDocument::openDocument(const QByteArray &json,QString *why)
{
    QList<Diagnostic> problems;
    const auto document=ModelDocument::deserialize(json,&problems);
    if(!document) {
        if(why) *why=problems.isEmpty()?QString("not an author document"):problems[0].message;
        return false;
    }
    const auto source=QJsonDocument::fromJson(json).object().value("source").toObject();
    if(source.isEmpty()) {
        establish(*document,"Open author document");
        applied.clear(); appliedPath.clear();
        return true;
    }
    if(source.value("encoding").toString()!="base64") {
        if(why) *why="the document's source encoding is not base64";
        return false;
    }
    const auto bytes=QByteArray::fromBase64(source.value("bytes").toString().toLatin1());
    const auto imported=SourceDocument::importRoot(bytes,{},&*document);
    if(!imported.currentTextValid()) {
        if(why) *why="its model text is not valid: "+firstProblem(imported.diagnostics());
        return false;
    }
    State state;
    state.document=imported.document(); state.source=bytes; state.preserved=true;
    takeImport(state,imported);
    state.action="Open author document";
    establishState(state);
    applied.clear(); appliedPath.clear();
    return true;
}

void EditorDocument::noteApplied(const QString &path)
{
    applied=current.source; appliedPath=path;
}

QString EditorDocument::undoText() const
{
    return canUndo()?history[cursor].action:QString();
}

QString EditorDocument::redoText() const
{
    return canRedo()?history[cursor+1].action:QString();
}

bool EditorDocument::undo()
{
    if(!canUndo()) return false;
    current=history[--cursor]; return true;
}

bool EditorDocument::redo()
{
    if(!canRedo()) return false;
    current=history[++cursor]; return true;
}

QStringList EditorDocument::historyActions() const
{
    QStringList result;
    for(const auto &state:history) result<<state.action;
    return result;
}

} // namespace Authoring
