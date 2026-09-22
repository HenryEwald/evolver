#include "modeldocument.h"
#include "expression.h"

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

ModelDocument ModelDocument::linearString()
{
    ModelDocument document=linearSoapFilm();
    document.settings.representation="string";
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
    QJsonObject result{{"fixed",properties.fixed},{"no_refine",properties.noRefine},
                       {"constraints",constraints}};
    if(!properties.boundary.isEmpty()) result.insert("boundary",properties.boundary);
    return result;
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

// V07: one emitted line made of parts; every part with a role also gets its
// own byte span, so a formula, a boundary component or one parameter value
// maps back to its owner and field, not only to the whole line.
struct Part { QString text; QString role; };

void appendParts(Emission &emission, const AuthorId &id, const QString &role,
                 const QVector<Part> &parts)
{
    const auto begin=emission.source.size();
    const int lineNumber=emission.source.count('\n')+1;
    QVector<GeneratedSpan> fields;
    for(const auto &part: parts) {
        const auto at=emission.source.size();
        emission.source.append(part.text.toUtf8());
        if(!part.role.isEmpty())
            fields.append({id,part.role,at,emission.source.size(),lineNumber});
    }
    emission.source.append('\n');
    emission.spans.append({id,role,begin,emission.source.size(),lineNumber});
    emission.fields.append(fields);
}

QString propertyText(const ElementProperties &properties,
                     const QHash<AuthorId,QString> &constraintLabels,
                     const QHash<AuthorId,QString> &boundaryLabels)
{
    QStringList values;
    if(properties.fixed) values << "fixed";
    if(properties.noRefine) values << "no_refine";
    for(const auto &id: properties.constraints)
        values << "constraint " + constraintLabels.value(id,"<missing>");
    if(!properties.boundary.isEmpty())
        values << "boundary " + boundaryLabels.value(properties.boundary,"<missing>");
    return values.isEmpty() ? QString() : "  " + values.join("  ");
}

namespace Ex=Expressions;

bool reservedName(const QString &name)
{
    // Lexer tokens a declaration name cannot take: coordinates (COORD_),
    // boundary parameters (PARAM_: p followed by one digit) and the
    // constants pi, e and G.
    const auto key=name.toLower();
    if(Ex::coordinateIndex(name)>0) return true;
    if(key.size()==2 && key[0]=='p' && key[1].isDigit()) return true;
    return key=="pi" || key=="e" || key=="g";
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
    result.boundary=object.value("boundary").toString();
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
    if((settings.representation!="soapfilm" && settings.representation!="string") ||
            settings.order!="linear")
        issue(result,"unsupported_model",
              "V05 supports only linear soapfilm and string documents",authorId,"settings");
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
    for(const auto &item: boundaries) id(item.authorId,"Boundary");
    for(const auto &item: vertices) id(item.authorId,"Vertex");
    for(const auto &item: edges) id(item.authorId,"Edge");
    for(const auto &item: facets) id(item.authorId,"Facet");
    for(const auto &item: bodies) id(item.authorId,"Body");

    // V07: every exact expression field is imported as a typed tree and
    // checked in its datafile context. Syntax, arity, dimension and domain
    // mistakes are errors; a name this document does not declare is only a
    // warning, because the engine (and any opaque source) decides it.
    QStringList parameterNames;
    for(const auto &item: parameters) parameterNames<<item.name;
    auto checkExpression=[&](const QString &text,Ex::Context context,const AuthorId &owner,
                             const QString &field,const QString &what) {
        if(text.trimmed().isEmpty()) return;
        context.allowUnknownSymbols=true;
        if(context.spaceDimension==0) context.spaceDimension=settings.spaceDimension;
        const auto parsed=Ex::parse(text,context);
        if(!parsed.expr) {
            const auto message=parsed.diagnostics.isEmpty()?QString("not one expression")
                                                           :parsed.diagnostics.first().message;
            issue(result,"invalid_expression",what+" '"+text+"' does not parse: "+message,owner,field);
            return;
        }
        for(const auto &diagnostic: Ex::validate(*parsed.expr,context)) {
            if(diagnostic.code=="opaque") continue;   // the engine validates opaque text
            result.append({diagnostic.severity,diagnostic.code,what+": "+diagnostic.message,
                           owner,field});
        }
    };
    Ex::Context value; value.where=Ex::Context::DatafileValue; value.parameters=parameterNames;

    QSet<QString> declarationNames;
    QStringList earlier;
    for(const auto &item: parameters) {
        if(!identifier(item.name)) issue(result,"invalid_name",
            "Parameter name '"+item.name+"' is not an Evolver identifier",
            item.authorId,"name");
        else if(reservedName(item.name)) issue(result,"reserved_name",
            "Parameter name '"+item.name+"' is an engine token (coordinate, boundary "
            "parameter p1..p9, or pi/e/G)",item.authorId,"name");
        if(declarationNames.contains(item.name.toLower())) issue(result,"duplicate_declaration",
            "Declaration name '"+item.name+"' is duplicated",item.authorId,"name");
        declarationNames.insert(item.name.toLower());
        if(item.value.trimmed().isEmpty()) issue(result,"missing_expression",
            "Parameter "+item.name+" needs a value",item.authorId,"value");
        // The datafile is read top to bottom: a value sees earlier parameters only.
        Ex::Context sequential=value; sequential.parameters=earlier;
        checkExpression(item.value,sequential,item.authorId,"value","Parameter "+item.name+" value");
        earlier<<item.name;
        if(item.optimizing && item.delta.trimmed().isEmpty()) issue(result,"missing_delta",
            "Optimizing parameter "+item.name+" needs a positive delta expression",
            item.authorId,"delta");
    }
    auto declarationLabel=[&](const QString &kind,const QString &label,const AuthorId &owner) {
        if(!(sourceLabel(label)||identifier(label))) {
            issue(result,"invalid_label",kind+" label '"+label+
                  "' must be a positive integer or identifier",owner,"source_label");
            return;
        }
        if(sourceLabel(label)) return;
        if(reservedName(label)) issue(result,"reserved_name",kind+" name '"+label+
            "' is an engine token (coordinate, boundary parameter or constant)",owner,"source_label");
        if(declarationNames.contains(label.toLower())) issue(result,"duplicate_declaration",
            "Declaration name '"+label+"' is duplicated",owner,"source_label");
        declarationNames.insert(label.toLower());
    };
    QSet<QString> constraintLabels;
    QSet<AuthorId> constraintIds;
    for(const auto &item: constraints) {
        constraintIds.insert(item.authorId);
        declarationLabel("Constraint",item.sourceLabel,item.authorId);
        if(constraintLabels.contains(item.sourceLabel)) issue(result,"duplicate_label",
            "Duplicate constraint label "+item.sourceLabel,item.authorId,"source_label");
        constraintLabels.insert(item.sourceLabel);
        if(item.formula.trimmed().isEmpty()) issue(result,"missing_expression",
            "Constraint "+item.sourceLabel+" needs a formula",item.authorId,"formula");
        Ex::Context formula=value; formula.where=Ex::Context::ConstraintFormula;
        checkExpression(item.formula,formula,item.authorId,"formula",
                        "Constraint "+item.sourceLabel+" formula");
        if(item.nonnegative && item.nonpositive) issue(result,"conflicting_constraint_sign",
            "Constraint "+item.sourceLabel+" cannot be both nonnegative and nonpositive",
            item.authorId,"properties");
    }
    QSet<QString> boundaryLabels;
    QHash<AuthorId,const Boundary *> boundaryById;
    for(const auto &item: boundaries) {
        boundaryById.insert(item.authorId,&item);
        declarationLabel("Boundary",item.sourceLabel,item.authorId);
        if(boundaryLabels.contains(item.sourceLabel)) issue(result,"duplicate_label",
            "Duplicate boundary label "+item.sourceLabel,item.authorId,"source_label");
        boundaryLabels.insert(item.sourceLabel);
        // src/model.h: MAXPARAM is MAXCOORD, 4 in the default build.
        if(item.parameterCount<1 || item.parameterCount>4) issue(result,"boundary_parameters",
            "Boundary "+item.sourceLabel+" has "+QString::number(item.parameterCount)+
            " parameters; the engine allows 1 to 4 (MAXPARAM)",item.authorId,"parameter_count");
        if(item.components.size()!=settings.spaceDimension) issue(result,"component_arity",
            "Boundary "+item.sourceLabel+" has "+QString::number(item.components.size())+
            " coordinate functions; a "+QString::number(settings.spaceDimension)+
            "-dimensional model needs x1..x"+QString::number(settings.spaceDimension),
            item.authorId,"components");
        Ex::Context component=value; component.where=Ex::Context::BoundaryComponent;
        component.boundaryParameters=item.parameterCount;
        for(int axis=0;axis<item.components.size();++axis) {
            const QString field="component:"+QString::number(axis);
            if(item.components[axis].trimmed().isEmpty()) issue(result,"missing_expression",
                "Boundary "+item.sourceLabel+" needs x"+QString::number(axis+1),item.authorId,field);
            checkExpression(item.components[axis],component,item.authorId,field,
                            "Boundary "+item.sourceLabel+" x"+QString::number(axis+1));
        }
    }
    checkLabels(vertices,"vertex",result);
    checkLabels(edges,"edge",result);
    checkLabels(facets,"facet",result);
    checkLabels(bodies,"body",result);
    if(settings.representation=="string" && (!facets.isEmpty() || !bodies.isEmpty()))
        issue(result,"invalid_representation",
              "String documents cannot contain facets or bodies",authorId,"settings");

    QHash<AuthorId,const Vertex *> vertexById;
    for(const auto &vertex: vertices) {
        vertexById.insert(vertex.authorId,&vertex);
        const auto *onBoundary=boundaryById.value(vertex.properties.boundary,nullptr);
        // A boundary vertex is stated by its boundary parameters, not by
        // coordinates (src/lexinit.c read_vertices, errors 1124/1127).
        const int expected=onBoundary?onBoundary->parameterCount:settings.spaceDimension;
        if(vertex.coordinates.size()!=expected)
            issue(result,"coordinate_arity",onBoundary?
                  "Vertex "+vertex.sourceLabel+" is on boundary "+onBoundary->sourceLabel+" and has "+
                  QString::number(vertex.coordinates.size())+" values; expected its "+
                  QString::number(expected)+" boundary parameter value(s)":
                  "Vertex "+vertex.sourceLabel+" has "+
                  QString::number(vertex.coordinates.size())+" coordinates; expected "+
                  QString::number(settings.spaceDimension),vertex.authorId,"coordinates");
        for(int axis=0;axis<vertex.coordinates.size();++axis) {
            const auto &coordinate=vertex.coordinates[axis];
            if(coordinate.trimmed().isEmpty()) issue(result,"missing_expression",
                "Vertex "+vertex.sourceLabel+" has an empty coordinate",
                vertex.authorId,"coordinates");
            checkExpression(coordinate,value,vertex.authorId,
                            (onBoundary?"boundary_parameter:":"coordinate:")+QString::number(axis),
                            "Vertex "+vertex.sourceLabel+(onBoundary?" p":" coordinate ")+
                            QString::number(axis+1));
        }
        if(vertex.properties.constraints.size()>settings.spaceDimension)
            result.append({Diagnostic::Warning,"overconstrained","Vertex "+vertex.sourceLabel+" is on "+
                QString::number(vertex.properties.constraints.size())+" level sets in a "+
                QString::number(settings.spaceDimension)+"-dimensional space; at most "+
                QString::number(settings.spaceDimension)+" can be independent",
                vertex.authorId,"constraints"});
    }
    auto properties=[&](const ElementProperties &value, const AuthorId &owner,const QString &what) {
        QSet<AuthorId> seen;
        for(const auto &reference: value.constraints) {
            if(!constraintIds.contains(reference)) issue(result,"missing_reference",
                what+" references missing constraint "+reference,owner,"constraints");
            if(seen.contains(reference)) issue(result,"duplicate_reference",
                what+" repeats constraint "+reference,owner,"constraints");
            seen.insert(reference);
        }
        if(value.boundary.isEmpty()) return;
        if(!boundaryById.contains(value.boundary)) issue(result,"missing_reference",
            what+" references missing boundary "+value.boundary,owner,"boundary");
        // src/lexinit.c errors 1126 (vertex), edge and facet equivalents.
        if(!value.constraints.isEmpty()) issue(result,"constraint_boundary_conflict",
            what+" cannot be on both a constraint and a boundary",owner,"boundary");
    };
    for(const auto &vertex: vertices)
        properties(vertex.properties,vertex.authorId,"Vertex "+vertex.sourceLabel);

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
        properties(edge.properties,edge.authorId,"Edge "+edge.sourceLabel);
        if(!edge.properties.boundary.isEmpty() && boundaryById.contains(edge.properties.boundary))
            for(const auto &end: {edge.tail,edge.head}) {
                const auto *vertex=vertexById.value(end,nullptr);
                if(vertex && vertex->properties.boundary!=edge.properties.boundary)
                    result.append({Diagnostic::Warning,"edge_boundary_endpoint","Edge "+edge.sourceLabel+
                        " is on boundary "+boundaryById.value(edge.properties.boundary)->sourceLabel+
                        " but vertex "+vertex->sourceLabel+" is not; refinement interpolates the "
                        "endpoints' boundary parameters",edge.authorId,"boundary"});
            }
    }

    QHash<AuthorId,const Facet *> facetById;
    for(const auto &facet: facets) {
        facetById.insert(facet.authorId,&facet);
        properties(facet.properties,facet.authorId,"Facet "+facet.sourceLabel);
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
        if(body.targetVolume) checkExpression(*body.targetVolume,value,body.authorId,"target_volume",
                                              "Body "+body.sourceLabel+" target volume");
        if(body.density) checkExpression(*body.density,value,body.authorId,"density",
                                         "Body "+body.sourceLabel+" density");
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
    appendLine(result,authorId,"setting",settings.representation);
    appendLine(result,authorId,"setting","linear");
    result.source.append('\n');

    for(const auto &parameter: parameters) {
        QVector<Part> parts{{(parameter.optimizing ? "optimizing_parameter " : "parameter ")+
                             parameter.name+" = ",{}},{parameter.value,"value"}};
        if(parameter.optimizing) parts.append(Part{" pdelta = "+parameter.delta,{}});
        if(!parameter.scale.isEmpty()) parts.append(Part{" pscale = "+parameter.scale,{}});
        parts.append(Part{"  // @author "+parameter.authorId,{}});
        appendParts(result,parameter.authorId,"declaration",parts);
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
        if(constraint.global) flags << "global";
        QString head="constraint "+constraint.sourceLabel;
        if(!flags.isEmpty()) head += " "+flags.join(' ');
        appendParts(result,constraint.authorId,"declaration",{{head+" formula: ",{}},
            {constraint.formula,"formula"},{"  // @author "+constraint.authorId,{}}});
    }
    if(!constraints.isEmpty()) result.source.append('\n');

    // V07: a parametric boundary, one coordinate function per line as the
    // manual writes it; each component line is its own mapped span.
    QHash<AuthorId,QString> boundaryLabels;
    for(const auto &boundary: boundaries) {
        boundaryLabels.insert(boundary.authorId,boundary.sourceLabel);
        QString head="boundary "+boundary.sourceLabel+" parameters "+
                     QString::number(boundary.parameterCount);
        if(boundary.convex) head += " convex";
        if(boundary.nonwall) head += " nonwall";
        appendLine(result,boundary.authorId,"declaration",head+"  // @author "+boundary.authorId);
        for(int axis=0;axis<boundary.components.size();++axis)
            appendParts(result,boundary.authorId,"component:"+QString::number(axis),
                {{"  x"+QString::number(axis+1)+": ",{}},
                 {boundary.components[axis],"component_formula:"+QString::number(axis)}});
    }
    if(!boundaries.isEmpty()) result.source.append('\n');

    QHash<AuthorId,QString> vertexLabels,edgeLabels,facetLabels;
    for(const auto &vertex: vertices) vertexLabels.insert(vertex.authorId,vertex.sourceLabel);
    for(const auto &edge: edges) edgeLabels.insert(edge.authorId,edge.sourceLabel);
    for(const auto &facet: facets) facetLabels.insert(facet.authorId,facet.sourceLabel);

    appendLine(result,authorId,"section","vertices");
    for(const auto &vertex: vertices) {
        // A boundary vertex lists its boundary parameter values where a free
        // vertex lists coordinates; both are mapped value by value.
        const QString role=vertex.properties.boundary.isEmpty()?"coordinate:":"boundary_parameter:";
        QVector<Part> parts{{vertex.sourceLabel,{}}};
        for(int axis=0;axis<vertex.coordinates.size();++axis) {
            parts.append(Part{"  ",{}});
            parts.append(Part{vertex.coordinates[axis],role+QString::number(axis)});
        }
        parts.append(Part{propertyText(vertex.properties,constraintLabels,boundaryLabels),"properties"});
        parts.append(Part{"  // @author "+vertex.authorId,{}});
        appendParts(result,vertex.authorId,"geometry",parts);
    }
    result.source.append('\n');
    appendLine(result,authorId,"section","edges");
    for(const auto &edge: edges)
        appendLine(result,edge.authorId,"geometry",edge.sourceLabel+"  "+
            vertexLabels.value(edge.tail,"<missing>")+"  "+vertexLabels.value(edge.head,"<missing>")+
            propertyText(edge.properties,constraintLabels,boundaryLabels)+"  // @author "+edge.authorId);
    result.source.append('\n');
    if(settings.representation=="soapfilm") {
        appendLine(result,authorId,"section","faces");
        for(const auto &facet: facets) {
            QStringList references;
            for(const auto &reference: facet.boundary)
                references << (reference.reversed?"-":"")+
                    edgeLabels.value(reference.target,"<missing>");
            appendLine(result,facet.authorId,"geometry",facet.sourceLabel+"  "+
                references.join("  ")+propertyText(facet.properties,constraintLabels,boundaryLabels)+
                "  // @author "+facet.authorId);
        }
        result.source.append('\n');
        appendLine(result,authorId,"section","bodies");
        for(const auto &body: bodies) {
            QStringList references;
            for(const auto &reference: body.boundary)
                references << (reference.reversed?"-":"")+
                    facetLabels.value(reference.target,"<missing>");
            QString line=body.sourceLabel+"  "+references.join("  ");
            if(body.targetVolume) line += "  volume "+*body.targetVolume;
            if(body.density) line += "  density "+*body.density;
            appendLine(result,body.authorId,"geometry",line+"  // @author "+body.authorId);
        }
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
    for(const auto &item: constraints) {
        QJsonObject object{{"author_id",item.authorId},
            {"source_label",item.sourceLabel},{"formula",item.formula},{"convex",item.convex},
            {"nonnegative",item.nonnegative},{"nonpositive",item.nonpositive},{"nonwall",item.nonwall}};
        if(item.global) object.insert("global",true);
        constraintArray.append(object);
    }
    QJsonArray boundaryArray;
    for(const auto &item: boundaries) boundaryArray.append(QJsonObject{{"author_id",item.authorId},
        {"source_label",item.sourceLabel},{"parameter_count",item.parameterCount},
        {"components",stringsJson(item.components)},{"convex",item.convex},{"nonwall",item.nonwall}});
    QJsonObject declarationObject{{"parameters",parameterArray},{"constraints",constraintArray}};
    if(!boundaries.isEmpty()) declarationObject.insert("boundaries",boundaryArray);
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
        {"declarations",declarationObject},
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
            item.value("nonpositive").toBool(),item.value("nonwall").toBool(),
            item.value("global").toBool()});
    }
    for(const auto &entry: declarations.value("boundaries").toArray()) {
        const auto item=entry.toObject(); Boundary boundary;
        boundary.authorId=item.value("author_id").toString();
        boundary.sourceLabel=item.value("source_label").toString();
        boundary.parameterCount=item.value("parameter_count").toInt();
        for(const auto &component: item.value("components").toArray())
            boundary.components.append(component.toString());
        boundary.convex=item.value("convex").toBool();
        boundary.nonwall=item.value("nonwall").toBool();
        document.boundaries.append(boundary);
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
    if(hasErrors(local)) return std::nullopt;
    return document;
}


bool ModelDocument::hasErrors(const QList<Diagnostic> &diagnostics)
{
    for(const auto &diagnostic: diagnostics)
        if(diagnostic.severity==Diagnostic::Error) return true;
    return false;
}

const Constraint *ModelDocument::constraint(const AuthorId &id) const
{
    for(const auto &item: constraints) if(item.authorId==id) return &item;
    return nullptr;
}

const Boundary *ModelDocument::boundary(const AuthorId &id) const
{
    for(const auto &item: boundaries) if(item.authorId==id) return &item;
    return nullptr;
}

QVector<QString> ModelDocument::vertexPosition(const Vertex &vertex) const
{
    const auto *on=boundary(vertex.properties.boundary);
    if(!on) return vertex.coordinates;
    if(vertex.coordinates.size()!=on->parameterCount) return {};
    Ex::Context value; value.where=Ex::Context::DatafileValue; value.allowUnknownSymbols=true;
    QVector<Ex::Expr> parameters;
    for(const auto &text: vertex.coordinates) {
        const auto parsed=Ex::parse(text,value);
        if(!parsed.expr) return {};
        parameters.append(*parsed.expr);
    }
    Ex::Context component=value; component.where=Ex::Context::BoundaryComponent;
    component.boundaryParameters=on->parameterCount;
    QVector<QString> result;
    for(const auto &text: on->components) {
        const auto parsed=Ex::parse(text,component);
        if(!parsed.expr) return {};
        result.append(Ex::emitSource(Ex::substituteBoundaryParameters(*parsed.expr,parameters),true));
    }
    return result;
}

namespace {

QString axes(int dimension)
{
    return dimension<=3?QString("x, y, z").left(dimension==2?4:7)
                       :"x1..x"+QString::number(dimension);
}

QString manifold(int dimension)
{
    if(dimension<=0) return "a point set (over-constrained)";
    if(dimension==1) return "a curve";
    if(dimension==2) return "a surface";
    return "a "+QString::number(dimension)+"-dimensional set";
}

} // namespace

QString ModelDocument::constraintDomain(const Constraint &item) const
{
    const int n=settings.spaceDimension;
    QString sign=item.nonnegative?"f(x) >= 0 (one-sided, nonnegative)":
                 item.nonpositive?"f(x) <= 0 (one-sided, nonpositive)":"f(x) = 0";
    return "Level set "+sign+" in R^"+QString::number(n)+" over "+axes(n)+
           "; codimension 1, so each assigned vertex keeps "+QString::number(n-1)+
           " degree(s) of freedom"+(item.global?"; global: applies to every vertex":"");
}

QString ModelDocument::boundaryDomain(const Boundary &item) const
{
    const int k=item.parameterCount,n=settings.spaceDimension;
    return "Parametric boundary ("+manifold(k)+"): (p1"+(k>1?"..p"+QString::number(k):QString())+") in R^"+
           QString::number(k)+" -> R^"+QString::number(n)+" by x1..x"+QString::number(n)+
           "; an assigned vertex stores "+QString::number(k)+" parameter value(s) instead of "+
           QString::number(n)+" coordinates";
}

QString ModelDocument::vertexDomain(const Vertex &vertex) const
{
    const int n=settings.spaceDimension;
    if(const auto *on=boundary(vertex.properties.boundary))
        return "boundary "+on->sourceLabel+": "+QString::number(on->parameterCount)+
               " parameter(s), "+manifold(on->parameterCount)+(vertex.properties.fixed?", fixed":"");
    int levelSets=vertex.properties.constraints.size();
    for(const auto &item: constraints) if(item.global) ++levelSets;
    if(vertex.properties.fixed) return "fixed";
    if(levelSets==0) return "free in R^"+QString::number(n);
    return QString::number(levelSets)+" level set(s): "+manifold(n-levelSets)+" in R^"+QString::number(n);
}

QString ModelDocument::propertySummary(const ElementProperties &properties) const
{
    QStringList parts;
    if(properties.fixed) parts<<"fixed";
    for(const auto &id: properties.constraints)
        if(const auto *item=constraint(id)) parts<<"constraint "+item->sourceLabel;
    if(const auto *on=boundary(properties.boundary)) parts<<"boundary "+on->sourceLabel;
    return parts.join(", ");
}

} // namespace Authoring
