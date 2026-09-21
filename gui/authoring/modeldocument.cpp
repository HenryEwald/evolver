#include "modeldocument.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>

namespace Authoring {

AuthorId newAuthorId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces).toLower();
}

bool isAuthorId(const AuthorId &id)
{
    static const QRegularExpression pattern(
        "^[0-9a-f]{8}-[0-9a-f]{4}-[1-5][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$");
    return pattern.match(id).hasMatch();
}

ModelDocument ModelDocument::linearSoapFilm()
{
    ModelDocument document;
    document.authorId=newAuthorId();
    return document;
}

namespace {

void issue(QList<Diagnostic> &out, const QString &code, const QString &message,
           const AuthorId &id={}, const QString &field={})
{
    out.append({Diagnostic::Error,code,message,id,field});
}

bool sourceLabel(const QString &text)
{
    static const QRegularExpression label("^[1-9][0-9]*$");
    return label.match(text).hasMatch();
}

bool identifier(const QString &text)
{
    static const QRegularExpression name("^[A-Za-z_][A-Za-z0-9_]*$");
    return name.match(text).hasMatch();
}

QJsonObject orientedJson(const OrientedRef &reference)
{
    return {{"target",reference.target},{"reversed",reference.reversed}};
}

QJsonArray refsJson(const QVector<OrientedRef> &references)
{
    QJsonArray result;
    for(const auto &reference: references) result.append(orientedJson(reference));
    return result;
}

QJsonObject propertiesJson(const ElementProperties &properties)
{
    QJsonArray constraints;
    for(const auto &id: properties.constraints) constraints.append(id);
    return {{"fixed",properties.fixed},{"no_refine",properties.noRefine},
            {"constraints",constraints}};
}

void appendLine(Emission &emission, const AuthorId &id, const QString &role,
                const QString &line)
{
    const auto bytes=(line+'\n').toUtf8();
    const auto begin=emission.source.size();
    const int lineNumber=emission.source.count('\n')+1;
    emission.source.append(bytes);
    emission.spans.append({id,role,begin,emission.source.size(),lineNumber});
}

QString propertyText(const ElementProperties &properties,
                     const QHash<AuthorId,QString> &constraintLabels)
{
    QStringList values;
    if(properties.fixed) values << "fixed";
    if(properties.noRefine) values << "no_refine";
    for(const auto &id: properties.constraints)
        values << "constraint " + constraintLabels.value(id,"<missing>");
    return values.isEmpty() ? QString() : "  " + values.join("  ");
}

QJsonArray stringsJson(const QVector<QString> &values)
{
    QJsonArray result;
    for(const auto &value: values) result.append(value);
    return result;
}

ElementProperties readProperties(const QJsonValue &value)
{
    ElementProperties result;
    const auto object=value.toObject();
    result.fixed=object.value("fixed").toBool();
    result.noRefine=object.value("no_refine").toBool();
    for(const auto &entry: object.value("constraints").toArray())
        result.constraints.append(entry.toString());
    return result;
}

QVector<OrientedRef> readRefs(const QJsonValue &value)
{
    QVector<OrientedRef> result;
    for(const auto &entry: value.toArray()) {
        const auto object=entry.toObject();
        result.append({object.value("target").toString(),object.value("reversed").toBool()});
    }
    return result;
}

template<class T>
void checkLabels(const QVector<T> &items, const QString &kind, QList<Diagnostic> &out)
{
    QSet<QString> labels;
    for(const auto &item: items) {
        if(!sourceLabel(item.sourceLabel))
            issue(out,"invalid_label",kind+" label '"+item.sourceLabel+
                  "' must be a positive decimal integer",item.authorId,"source_label");
        else if(labels.contains(item.sourceLabel))
            issue(out,"duplicate_label","Duplicate "+kind+" label "+item.sourceLabel,
                  item.authorId,"source_label");
        labels.insert(item.sourceLabel);
    }
}

} // namespace

QList<Diagnostic> ModelDocument::validate() const
{
    QList<Diagnostic> result;
    if(settings.representation!="soapfilm" || settings.order!="linear")
        issue(result,"unsupported_model",
              "V02 supports only linear soapfilm documents",authorId,"settings");
    if(settings.spaceDimension<2)
        issue(result,"invalid_dimension","Space dimension must be at least 2",
              authorId,"space_dimension");

    QSet<AuthorId> ids;
    auto id=[&](const AuthorId &value, const QString &kind) {
        if(!isAuthorId(value)) issue(result,"invalid_author_id",
            kind+" has a non-canonical author ID",value,"author_id");
        if(ids.contains(value)) issue(result,"duplicate_author_id",
            "Author ID "+value+" is used more than once",value,"author_id");
        ids.insert(value);
    };
    id(authorId,"Document");
    for(const auto &item: parameters) id(item.authorId,"Parameter");
    for(const auto &item: constraints) id(item.authorId,"Constraint");
    for(const auto &item: vertices) id(item.authorId,"Vertex");
    for(const auto &item: edges) id(item.authorId,"Edge");
    for(const auto &item: facets) id(item.authorId,"Facet");
    for(const auto &item: bodies) id(item.authorId,"Body");

    QSet<QString> declarationNames;
    for(const auto &item: parameters) {
        if(!identifier(item.name)) issue(result,"invalid_name",
            "Parameter name '"+item.name+"' is not an Evolver identifier",
            item.authorId,"name");
        if(declarationNames.contains(item.name)) issue(result,"duplicate_declaration",
            "Declaration name '"+item.name+"' is duplicated",item.authorId,"name");
        declarationNames.insert(item.name);
        if(item.value.trimmed().isEmpty()) issue(result,"missing_expression",
            "Parameter "+item.name+" needs a value",item.authorId,"value");
        if(item.optimizing && item.delta.trimmed().isEmpty()) issue(result,"missing_delta",
            "Optimizing parameter "+item.name+" needs a positive delta expression",
            item.authorId,"delta");
    }
    QSet<QString> constraintLabels;
    QSet<AuthorId> constraintIds;
    for(const auto &item: constraints) {
        constraintIds.insert(item.authorId);
        if(!(sourceLabel(item.sourceLabel)||identifier(item.sourceLabel)))
            issue(result,"invalid_label","Constraint label '"+item.sourceLabel+
                  "' must be a positive integer or identifier",item.authorId,"source_label");
        if(constraintLabels.contains(item.sourceLabel)) issue(result,"duplicate_label",
            "Duplicate constraint label "+item.sourceLabel,item.authorId,"source_label");
        constraintLabels.insert(item.sourceLabel);
        if(item.formula.trimmed().isEmpty()) issue(result,"missing_expression",
            "Constraint "+item.sourceLabel+" needs a formula",item.authorId,"formula");
        if(item.nonnegative && item.nonpositive) issue(result,"conflicting_constraint_sign",
            "Constraint "+item.sourceLabel+" cannot be both nonnegative and nonpositive",
            item.authorId,"properties");
    }
    checkLabels(vertices,"vertex",result);
    checkLabels(edges,"edge",result);
    checkLabels(facets,"facet",result);
    checkLabels(bodies,"body",result);

    QHash<AuthorId,const Vertex *> vertexById;
    for(const auto &vertex: vertices) {
        vertexById.insert(vertex.authorId,&vertex);
        if(vertex.coordinates.size()!=settings.spaceDimension)
            issue(result,"coordinate_arity","Vertex "+vertex.sourceLabel+" has "+
                  QString::number(vertex.coordinates.size())+" coordinates; expected "+
                  QString::number(settings.spaceDimension),vertex.authorId,"coordinates");
        for(const auto &coordinate: vertex.coordinates)
            if(coordinate.trimmed().isEmpty()) issue(result,"missing_expression",
                "Vertex "+vertex.sourceLabel+" has an empty coordinate",
                vertex.authorId,"coordinates");
    }
    auto properties=[&](const ElementProperties &value, const AuthorId &owner) {
        QSet<AuthorId> seen;
        for(const auto &reference: value.constraints) {
            if(!constraintIds.contains(reference)) issue(result,"missing_reference",
                "Element references missing constraint "+reference,owner,"constraints");
            if(seen.contains(reference)) issue(result,"duplicate_reference",
                "Element repeats constraint "+reference,owner,"constraints");
            seen.insert(reference);
        }
    };
    for(const auto &vertex: vertices) properties(vertex.properties,vertex.authorId);

    QHash<AuthorId,const Edge *> edgeById;
    for(const auto &edge: edges) {
        edgeById.insert(edge.authorId,&edge);
        if(!vertexById.contains(edge.tail)) issue(result,"missing_reference",
            "Edge "+edge.sourceLabel+" tail references missing vertex "+edge.tail,
            edge.authorId,"tail");
        if(!vertexById.contains(edge.head)) issue(result,"missing_reference",
            "Edge "+edge.sourceLabel+" head references missing vertex "+edge.head,
            edge.authorId,"head");
        if(edge.tail==edge.head) issue(result,"invalid_incidence",
            "Edge "+edge.sourceLabel+" must have two distinct endpoints",
            edge.authorId,"endpoints");
        properties(edge.properties,edge.authorId);
    }

    QHash<AuthorId,const Facet *> facetById;
    for(const auto &facet: facets) {
        facetById.insert(facet.authorId,&facet);
        properties(facet.properties,facet.authorId);
        if(facet.boundary.size()<3) issue(result,"invalid_incidence",
            "Facet "+facet.sourceLabel+" needs at least three oriented edges",
            facet.authorId,"boundary");
        QSet<AuthorId> seen;
        QVector<QPair<AuthorId,AuthorId>> directed;
        for(const auto &reference: facet.boundary) {
            if(!edgeById.contains(reference.target)) {
                issue(result,"missing_reference","Facet "+facet.sourceLabel+
                    " references missing edge "+reference.target,facet.authorId,"boundary");
                continue;
            }
            if(seen.contains(reference.target)) issue(result,"duplicate_reference",
                "Facet "+facet.sourceLabel+" repeats edge "+reference.target,
                facet.authorId,"boundary");
            seen.insert(reference.target);
            const auto edge=edgeById.value(reference.target);
            directed.append(reference.reversed ? qMakePair(edge->head,edge->tail)
                                               : qMakePair(edge->tail,edge->head));
        }
        if(directed.size()==facet.boundary.size() && directed.size()>=3)
            for(int n=0;n<directed.size();++n)
                if(directed[n].second!=directed[(n+1)%directed.size()].first) {
                    issue(result,"open_facet_loop","Facet "+facet.sourceLabel+
                        " is not a closed oriented edge loop at boundary position "+
                        QString::number(n+1),facet.authorId,"boundary");
                    break;
                }
    }

    for(const auto &body: bodies) {
        if(body.boundary.size()<4) issue(result,"invalid_incidence",
            "Body "+body.sourceLabel+" needs at least four oriented facets",
            body.authorId,"boundary");
        QSet<AuthorId> seen;
        QHash<AuthorId,QVector<QPair<AuthorId,AuthorId>>> edgeUses;
        bool missing=false;
        for(const auto &reference: body.boundary) {
            if(!facetById.contains(reference.target)) {
                issue(result,"missing_reference","Body "+body.sourceLabel+
                    " references missing facet "+reference.target,body.authorId,"boundary");
                missing=true; continue;
            }
            if(seen.contains(reference.target)) issue(result,"duplicate_reference",
                "Body "+body.sourceLabel+" repeats facet "+reference.target,
                body.authorId,"boundary");
            seen.insert(reference.target);
            const auto facet=facetById.value(reference.target);
            for(const auto &edgeReference: facet->boundary) {
                if(!edgeById.contains(edgeReference.target)) { missing=true; continue; }
                const auto edge=edgeById.value(edgeReference.target);
                bool reversed=edgeReference.reversed != reference.reversed;
                edgeUses[edgeReference.target].append(reversed ? qMakePair(edge->head,edge->tail)
                                                               : qMakePair(edge->tail,edge->head));
            }
        }
        if(!missing)
            for(auto it=edgeUses.cbegin();it!=edgeUses.cend();++it) {
                const auto uses=it.value();
                if(uses.size()!=2 || uses[0].first!=uses[1].second ||
                        uses[0].second!=uses[1].first) {
                    issue(result,"invalid_body_orientation","Body "+body.sourceLabel+
                        " does not use edge "+edgeById.value(it.key())->sourceLabel+
                        " exactly twice in opposite directions",body.authorId,"boundary");
                }
            }
        if(body.targetVolume && body.targetVolume->trimmed().isEmpty()) issue(result,
            "missing_expression","Body "+body.sourceLabel+" has an empty target volume",
            body.authorId,"target_volume");
    }
    return result;
}

Emission ModelDocument::emitCanonical() const
{
    Emission result;
    appendLine(result,authorId,"document","// Generated by Surface Evolver GUI authoring document v1");
    appendLine(result,authorId,"identity","// @author "+authorId);
    if(settings.spaceDimension!=3)
        appendLine(result,authorId,"setting","space_dimension "+QString::number(settings.spaceDimension));
    appendLine(result,authorId,"setting","soapfilm");
    appendLine(result,authorId,"setting","linear");
    result.source.append('\n');

    for(const auto &parameter: parameters) {
        QString line=(parameter.optimizing ? "optimizing_parameter " : "parameter ")+
                     parameter.name+" = "+parameter.value;
        if(parameter.optimizing) line += " pdelta = "+parameter.delta;
        if(!parameter.scale.isEmpty()) line += " pscale = "+parameter.scale;
        line += "  // @author "+parameter.authorId;
        appendLine(result,parameter.authorId,"declaration",line);
    }
    if(!parameters.isEmpty()) result.source.append('\n');

    QHash<AuthorId,QString> constraintLabels;
    for(const auto &constraint: constraints) {
        constraintLabels.insert(constraint.authorId,constraint.sourceLabel);
        QStringList flags;
        if(constraint.convex) flags << "convex";
        if(constraint.nonnegative) flags << "nonnegative";
        if(constraint.nonpositive) flags << "nonpositive";
        if(constraint.nonwall) flags << "nonwall";
        QString line="constraint "+constraint.sourceLabel;
        if(!flags.isEmpty()) line += " "+flags.join(' ');
        line += " formula: "+constraint.formula+"  // @author "+constraint.authorId;
        appendLine(result,constraint.authorId,"declaration",line);
    }
    if(!constraints.isEmpty()) result.source.append('\n');

    QHash<AuthorId,QString> vertexLabels,edgeLabels,facetLabels;
    for(const auto &vertex: vertices) vertexLabels.insert(vertex.authorId,vertex.sourceLabel);
    for(const auto &edge: edges) edgeLabels.insert(edge.authorId,edge.sourceLabel);
    for(const auto &facet: facets) facetLabels.insert(facet.authorId,facet.sourceLabel);

    appendLine(result,authorId,"section","vertices");
    for(const auto &vertex: vertices) {
        QStringList coordinates;
        for(const auto &coordinate: vertex.coordinates) coordinates.append(coordinate);
        appendLine(result,vertex.authorId,"geometry",vertex.sourceLabel+"  "+
            coordinates.join("  ")+
            propertyText(vertex.properties,constraintLabels)+"  // @author "+vertex.authorId);
    }
    result.source.append('\n');
    appendLine(result,authorId,"section","edges");
    for(const auto &edge: edges)
        appendLine(result,edge.authorId,"geometry",edge.sourceLabel+"  "+
            vertexLabels.value(edge.tail,"<missing>")+"  "+vertexLabels.value(edge.head,"<missing>")+
            propertyText(edge.properties,constraintLabels)+"  // @author "+edge.authorId);
    result.source.append('\n');
    appendLine(result,authorId,"section","faces");
    for(const auto &facet: facets) {
        QStringList references;
        for(const auto &reference: facet.boundary)
            references << (reference.reversed?"-":"")+edgeLabels.value(reference.target,"<missing>");
        appendLine(result,facet.authorId,"geometry",facet.sourceLabel+"  "+references.join("  ")+
            propertyText(facet.properties,constraintLabels)+"  // @author "+facet.authorId);
    }
    result.source.append('\n');
    appendLine(result,authorId,"section","bodies");
    for(const auto &body: bodies) {
        QStringList references;
        for(const auto &reference: body.boundary)
            references << (reference.reversed?"-":"")+facetLabels.value(reference.target,"<missing>");
        QString line=body.sourceLabel+"  "+references.join("  ");
        if(body.targetVolume) line += "  volume "+*body.targetVolume;
        if(body.density) line += "  density "+*body.density;
        appendLine(result,body.authorId,"geometry",line+"  // @author "+body.authorId);
    }
    result.source.append("\nread\n");
    return result;
}

QJsonObject ModelDocument::toJson() const
{
    QJsonArray parameterArray,constraintArray,vertexArray,edgeArray,facetArray,bodyArray;
    for(const auto &item: parameters) parameterArray.append(QJsonObject{{"author_id",item.authorId},
        {"name",item.name},{"value",item.value},{"optimizing",item.optimizing},
        {"delta",item.delta},{"scale",item.scale}});
    for(const auto &item: constraints) constraintArray.append(QJsonObject{{"author_id",item.authorId},
        {"source_label",item.sourceLabel},{"formula",item.formula},{"convex",item.convex},
        {"nonnegative",item.nonnegative},{"nonpositive",item.nonpositive},{"nonwall",item.nonwall}});
    for(const auto &item: vertices) vertexArray.append(QJsonObject{{"author_id",item.authorId},
        {"source_label",item.sourceLabel},{"coordinates",stringsJson(item.coordinates)},
        {"properties",propertiesJson(item.properties)}});
    for(const auto &item: edges) edgeArray.append(QJsonObject{{"author_id",item.authorId},
        {"source_label",item.sourceLabel},{"tail",item.tail},{"head",item.head},
        {"properties",propertiesJson(item.properties)}});
    for(const auto &item: facets) facetArray.append(QJsonObject{{"author_id",item.authorId},
        {"source_label",item.sourceLabel},{"boundary",refsJson(item.boundary)},
        {"properties",propertiesJson(item.properties)}});
    for(const auto &item: bodies) {
        QJsonObject object{{"author_id",item.authorId},{"source_label",item.sourceLabel},
                           {"boundary",refsJson(item.boundary)}};
        if(item.targetVolume) object.insert("target_volume",*item.targetVolume);
        if(item.density) object.insert("density",*item.density);
        bodyArray.append(object);
    }
    return {{"format_version",FormatVersion},{"author_id",authorId},
        {"settings",QJsonObject{{"representation",settings.representation},
                                {"order",settings.order},
                                {"space_dimension",settings.spaceDimension}}},
        {"declarations",QJsonObject{{"parameters",parameterArray},{"constraints",constraintArray}}},
        {"geometry",QJsonObject{{"vertices",vertexArray},{"edges",edgeArray},
                                {"facets",facetArray},{"bodies",bodyArray}}}};
}

QByteArray ModelDocument::serialize() const
{
    return QJsonDocument(toJson()).toJson(QJsonDocument::Indented);
}

std::optional<ModelDocument> ModelDocument::deserialize(const QByteArray &bytes,
                                                        QList<Diagnostic> *diagnostics)
{
    QList<Diagnostic> local;
    QJsonParseError error;
    const auto json=QJsonDocument::fromJson(bytes,&error);
    if(error.error!=QJsonParseError::NoError || !json.isObject()) {
        issue(local,"invalid_document","Author document JSON is invalid at byte "+
              QString::number(error.offset)+": "+error.errorString());
        if(diagnostics) *diagnostics=local;
        return std::nullopt;
    }
    const auto root=json.object();
    if(root.value("format_version").toInt(-1)!=FormatVersion) {
        issue(local,"unsupported_format","Author document format_version must be 1");
        if(diagnostics) *diagnostics=local;
        return std::nullopt;
    }
    ModelDocument document;
    document.authorId=root.value("author_id").toString();
    const auto settings=root.value("settings").toObject();
    document.settings.representation=settings.value("representation").toString();
    document.settings.order=settings.value("order").toString();
    document.settings.spaceDimension=settings.value("space_dimension").toInt();
    const auto declarations=root.value("declarations").toObject();
    for(const auto &entry: declarations.value("parameters").toArray()) {
        const auto item=entry.toObject();
        document.parameters.append({item.value("author_id").toString(),item.value("name").toString(),
            item.value("value").toString(),item.value("optimizing").toBool(),
            item.value("delta").toString(),item.value("scale").toString()});
    }
    for(const auto &entry: declarations.value("constraints").toArray()) {
        const auto item=entry.toObject();
        document.constraints.append({item.value("author_id").toString(),
            item.value("source_label").toString(),item.value("formula").toString(),
            item.value("convex").toBool(),item.value("nonnegative").toBool(),
            item.value("nonpositive").toBool(),item.value("nonwall").toBool()});
    }
    const auto geometry=root.value("geometry").toObject();
    for(const auto &entry: geometry.value("vertices").toArray()) {
        const auto item=entry.toObject(); QVector<QString> coordinates;
        for(const auto &coordinate: item.value("coordinates").toArray()) coordinates.append(coordinate.toString());
        document.vertices.append({item.value("author_id").toString(),
            item.value("source_label").toString(),coordinates,readProperties(item.value("properties"))});
    }
    for(const auto &entry: geometry.value("edges").toArray()) {
        const auto item=entry.toObject();
        document.edges.append({item.value("author_id").toString(),
            item.value("source_label").toString(),item.value("tail").toString(),
            item.value("head").toString(),readProperties(item.value("properties"))});
    }
    for(const auto &entry: geometry.value("facets").toArray()) {
        const auto item=entry.toObject();
        document.facets.append({item.value("author_id").toString(),
            item.value("source_label").toString(),readRefs(item.value("boundary")),
            readProperties(item.value("properties"))});
    }
    for(const auto &entry: geometry.value("bodies").toArray()) {
        const auto item=entry.toObject(); Body body;
        body.authorId=item.value("author_id").toString();
        body.sourceLabel=item.value("source_label").toString();
        body.boundary=readRefs(item.value("boundary"));
        if(item.contains("target_volume")) body.targetVolume=item.value("target_volume").toString();
        if(item.contains("density")) body.density=item.value("density").toString();
        document.bodies.append(body);
    }
    local=document.validate();
    if(diagnostics) *diagnostics=local;
    if(!local.isEmpty()) return std::nullopt;
    return document;
}

} // namespace Authoring
