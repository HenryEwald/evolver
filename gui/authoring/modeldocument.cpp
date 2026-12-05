#include "modeldocument.h"
#include "expression.h"
#include "methodcatalog.h"
#include "symmetrycatalog.h"
#include "testauthorids.h"
#include "generatedauthorids.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QHash>
#include <QMap>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>
#include <algorithm>
#include <functional>
#include <cmath>

namespace Authoring {
namespace {
thread_local quint64 *testAuthorSequence=nullptr;
thread_local ScopedGeneratedAuthorIds *generatedAuthorSequence=nullptr;
}
ScopedGeneratedAuthorIds::ScopedGeneratedAuthorIds(const QByteArray &input)
    :nameSpace(QUuid::createUuidV5(QUuid("cd732ccd-c23b-49af-82bb-b8c0a8f8f8d3"),input)),previous(generatedAuthorSequence)
{ generatedAuthorSequence=this; }
ScopedGeneratedAuthorIds::~ScopedGeneratedAuthorIds()
{ generatedAuthorSequence=previous; }
ScopedScratchAuthorIds::ScopedScratchAuthorIds():ids("read-only-geometry"),previous(testAuthorSequence)
{ testAuthorSequence=nullptr; }
ScopedScratchAuthorIds::~ScopedScratchAuthorIds()
{ testAuthorSequence=previous; }
ScopedTestAuthorIds::ScopedTestAuthorIds():previous(testAuthorSequence)
{
    testAuthorSequence=&next;
}
ScopedTestAuthorIds::~ScopedTestAuthorIds()
{
    testAuthorSequence=previous;
}

AuthorId newAuthorId()
{
    if(testAuthorSequence) return QString("00000000-0000-4000-8000-%1").arg(++*testAuthorSequence,12,16,QChar('0'));
    if(generatedAuthorSequence) return QUuid::createUuidV5(generatedAuthorSequence->nameSpace,QByteArray::number(++generatedAuthorSequence->next)).toString(QUuid::WithoutBraces).toLower();
    return QUuid::createUuid().toString(QUuid::WithoutBraces).toLower();
}

bool isAuthorId(const AuthorId &id)
{
    if(id.size()!=36 || id[8]!='-' || id[13]!='-' || id[18]!='-' || id[23]!='-' ||
       id[14]<'1' || id[14]>'5' || (id[19]!='8' && id[19]!='9' && id[19]!='a' && id[19]!='b'))
        return false;
    for(int i=0;i<36;++i) {
        if(i==8 || i==13 || i==18 || i==23) continue;
        const auto ch=id[i].unicode();
        if(!((ch>='0' && ch<='9') || (ch>='a' && ch<='f'))) return false;
    }
    return true;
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
    if(text.isEmpty() || text[0]<'1' || text[0]>'9') return false;
    for(int i=1;i<text.size();++i) if(text[i]<'0' || text[i]>'9') return false;
    return true;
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

// 21m: extra attribute values as [{attribute, value}] in line order.
QJsonArray extrasJson(const QVector<AttributeValue> &extras)
{
    QJsonArray result;
    for(const auto &extra: extras) result.append(QJsonObject{{"attribute",extra.attribute},{"value",extra.value}});
    return result;
}

QVector<AttributeValue> readExtras(const QJsonValue &value)
{
    QVector<AttributeValue> result;
    for(const auto &entry: value.toArray()) {
        const auto object=entry.toObject();
        result.append({object.value("attribute").toString(),object.value("value").toString()});
    }
    return result;
}

QJsonObject propertiesJson(const ElementProperties &properties)
{
    QJsonArray constraints;
    for(const auto &id: properties.constraints) constraints.append(id);
    QJsonObject result{{"fixed",properties.fixed},{"no_refine",properties.noRefine},
                       {"constraints",constraints}};
    if(!properties.boundary.isEmpty()) result.insert("boundary",properties.boundary);
    if(!properties.quantities.isEmpty()) {
        QJsonArray quantities;
        for(const auto &id: properties.quantities) quantities.append(id);
        result.insert("quantities",quantities);
    }
    // 21k, additive: optional fields; format_version stays 1.
    auto value=[&](const char *key,const QString &text) { if(!text.isEmpty()) result.insert(key,text); };
    value("color",properties.color); value("frontcolor",properties.frontColor);
    value("backcolor",properties.backColor); value("density",properties.density);
    value("tag",properties.tag); value("original",properties.original);
    // 21l, additive: element flags, written only when set.
    auto flag=[&](const char *key,bool on) { if(on) result.insert(key,true); };
    flag("efixed",properties.efixed); flag("bare",properties.bare); flag("hit_partner",properties.hitPartner);
    flag("noncontent",properties.noncontent); flag("no_display",properties.noDisplay);
    flag("axial_point",properties.axialPoint);
    // 21m, additive: extra attribute values, written only when present.
    if(!properties.extras.isEmpty()) result.insert("extras",extrasJson(properties.extras));
    return result;
}

// 21ab: the line number of the next emitted line.  Only the bytes after the
// last span's start are counted, so emission stays linear in the document
// (counting the whole source for every line made each Author gesture
// quadratic).
int nextLineNumber(const Emission &emission)
{
    if(emission.spans.isEmpty()) return int(emission.source.count('\n'))+1;
    const auto &last=emission.spans.last();
    return last.line+int(QByteArrayView(emission.source).sliced(last.byteBegin).count('\n'));
}

void appendLine(Emission &emission, const AuthorId &id, const QString &role,
                const QString &line)
{
    const auto bytes=(line+'\n').toUtf8();
    const auto begin=emission.source.size();
    const int lineNumber=nextLineNumber(emission);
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
    const int lineNumber=nextLineNumber(emission);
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

// 21j: a declaration's energy and content blocks after its formula or
// coordinate functions: a keyword line (span role `energy` / `content`) and
// one `eK:` / `cK:` line per component (span `energy:k`, field
// `energy_formula:k`), as doc/datafile.htm writes them.
void appendIntegrands(Emission &emission,const AuthorId &id,const DeclarationIntegrands &integrands)
{
    auto block=[&](const QVector<QString> &list,const QString &name,const QString &letter) {
        if(list.isEmpty()) return;
        appendLine(emission,id,name,"  "+name+":");
        for(int k=0;k<list.size();++k)
            appendParts(emission,id,name+":"+QString::number(k),
                {{"    "+letter+QString::number(k+1)+": ",{}},{list[k],name+"_formula:"+QString::number(k)}});
    };
    block(integrands.energy,"energy","e");
    block(integrands.content,"content","c");
}


QString propertyText(const ElementProperties &properties,
                     const QHash<AuthorId,QString> &constraintLabels,
                     const QHash<AuthorId,QString> &boundaryLabels,
                     const QHash<AuthorId,QString> &quantityWords={},
                     const QHash<AuthorId,QString> &attributeNames={})
{
    QStringList values;
    // 21l: an edge's fixed flag keeps its `efixed` spelling (its own token).
    if(properties.fixed) values << (properties.efixed ? "efixed" : "fixed");
    if(properties.noRefine) values << "no_refine";
    if(properties.bare) values << "bare";
    if(properties.hitPartner) values << "hit_partner";
    if(properties.axialPoint) values << "axial_point";
    if(properties.noncontent) values << "noncontent";
    if(properties.noDisplay) values << "no_display";
    for(const auto &id: properties.constraints)
        values << "constraint " + constraintLabels.value(id,"<missing>");
    if(!properties.boundary.isEmpty())
        values << "boundary " + boundaryLabels.value(properties.boundary,"<missing>");
    // V08-01: a quantity is named bare, which every element section accepts
    // (QUANTITY_NAME_); `quantity NAME` fails on vertex and facet lines in
    // src/lexinit.c (errors 1121/1179).  A named instance is `method NAME`.
    for(const auto &id: properties.quantities) values << quantityWords.value(id,"<missing>");
    // 21k: valued properties.  A facet's `color` sets both sides, so it goes
    // before frontcolor and backcolor (a later color overrides them).  A
    // constant expression is written as typed: the reader takes it across
    // words (`density TT + 1`, measured), and the importer joins them again.
    auto value=[&](const char *keyword,const QString &text) {
        if(!text.isEmpty()) values << QString(keyword)+" "+text.trimmed();
    };
    value("color",properties.color); value("frontcolor",properties.frontColor);
    value("backcolor",properties.backColor); value("density",properties.density);
    value("tag",properties.tag); value("original",properties.original);
    // 21m: extra attribute values, each its name and initializer as held.
    for(const auto &extra: properties.extras)
        values << attributeNames.value(extra.attribute,"<missing>")+" "+extra.value.trimmed();
    return values.isEmpty() ? QString() : "  " + values.join("  ");
}

QJsonObject instanceJson(const MethodInstance &item)
{
    QJsonObject object{{"author_id",item.authorId},{"method",item.method}};
    if(!item.name.isEmpty()) object.insert("name",item.name);
    if(!item.modulus.isEmpty()) object.insert("modulus",item.modulus);
    if(item.global) object.insert("global",true);
    if(item.ignoreFixed) object.insert("ignore_fixed",true);
    if(item.ignoreConstraints) object.insert("ignore_constraints",true);
    if(!item.parameter1.isEmpty()) object.insert("parameter_1",item.parameter1);
    if(!item.kVectorOrder.isEmpty()) object.insert("k_vector_order",item.kVectorOrder);
    if(!item.scalarIntegrand.isEmpty()) object.insert("scalar_integrand",item.scalarIntegrand);
    QJsonArray vector,form;
    for(const auto &value: item.vectorIntegrand) vector.append(value);
    for(const auto &value: item.formIntegrand) form.append(value);
    if(!vector.isEmpty()) object.insert("vector_integrand",vector);
    if(!form.isEmpty()) object.insert("form_integrand",form);
    if(!item.elementModulus.isEmpty()) object.insert("element_modulus",item.elementModulus);   // 21p, additive
    return object;
}

MethodInstance readInstance(const QJsonObject &object)
{
    MethodInstance item;
    item.authorId=object.value("author_id").toString();
    item.name=object.value("name").toString();
    item.method=object.value("method").toString();
    item.modulus=object.value("modulus").toString();
    item.global=object.value("global").toBool();
    item.ignoreFixed=object.value("ignore_fixed").toBool();
    item.ignoreConstraints=object.value("ignore_constraints").toBool();
    item.parameter1=object.value("parameter_1").toString();
    item.kVectorOrder=object.value("k_vector_order").toString();
    item.scalarIntegrand=object.value("scalar_integrand").toString();
    for(const auto &value: object.value("vector_integrand").toArray()) item.vectorIntegrand.append(value.toString());
    for(const auto &value: object.value("form_integrand").toArray()) item.formIntegrand.append(value.toString());
    item.elementModulus=object.value("element_modulus").toString();
    return item;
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

// 21m: why the datafile reader would not take `name` as a new extra
// attribute name (empty when it would), measured on the CLI.  The tables are
// generated from src/datafile.lex (gui/authoring/generate_keyword_catalog.py).
struct LexerKeyword { const char *name; const char *table; };
const LexerKeyword lexerKeywords[]={
#include "keywordcatalog.inc"
};
const char *datafileKeywords[]={
#include "datafilekeywords.inc"
};

QString attributeNameClash(const QString &name)
{
    const auto key=name.toLower();
    if(reservedName(name)) return "an engine token (a coordinate, a boundary parameter p1..p9, or pi/e/G): "
                                  "DATAFILE ERROR 1067";
    static const QSet<QString> datafileWords=[] {
        QSet<QString> words;
        for(const char *word: datafileKeywords) words.insert(QString::fromLatin1(word));
        return words;
    }();
    if(datafileWords.contains(key)) return "a datafile keyword: DATAFILE ERROR 1067 (Need new identifier)";
    // The predefined extra attributes (vertexnormal, the constraint lists,
    // __force, __velocity) are found before the command keywords (measured:
    // vertexnormal is 1067, while area or refine only warn 2328).
    if(const auto *builtin=Ex::findAttribute(name);
       builtin && (builtin->token=="EXTRA_ATTRIBUTE_" || builtin->token=="VERTEXNORMAL_"))
        return "a predefined extra attribute: DATAFILE ERROR 1067 (Need new identifier)";
    for(const auto &row: lexerKeywords) if(key==QLatin1String(row.name)) {
        const QString table=QString::fromLatin1(row.table);
        if(table=="command_keywords" || table=="togglenames")
            return "a command keyword: the engine warns 2328 and the attribute cannot be read back (ERROR 3574)";
        return "a lexer keyword ("+table+"): DATAFILE ERROR 1067 (Need new identifier)";
    }
    if(Ex::findAttribute(name)) return "a built-in element attribute: DATAFILE ERROR 1067 (Need new identifier)";
    return {};
}

QJsonArray stringsJson(const QVector<QString> &values)
{
    QJsonArray result;
    for(const auto &value: values) result.append(value);
    return result;
}

// 21j, additive: optional fields; format_version stays 1.
void integrandsJson(QJsonObject &object,const DeclarationIntegrands &integrands)
{
    if(!integrands.energy.isEmpty()) object.insert("energy",stringsJson(integrands.energy));
    if(!integrands.content.isEmpty()) object.insert("content",stringsJson(integrands.content));
    if(!integrands.contentRank.isEmpty()) object.insert("content_rank",integrands.contentRank);
}

DeclarationIntegrands readIntegrands(const QJsonObject &object)
{
    DeclarationIntegrands result;
    for(const auto &entry: object.value("energy").toArray()) result.energy.append(entry.toString());
    for(const auto &entry: object.value("content").toArray()) result.content.append(entry.toString());
    result.contentRank=object.value("content_rank").toString();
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
    for(const auto &entry: object.value("quantities").toArray())
        result.quantities.append(entry.toString());
    result.color=object.value("color").toString();
    result.frontColor=object.value("frontcolor").toString();
    result.backColor=object.value("backcolor").toString();
    result.density=object.value("density").toString();
    result.tag=object.value("tag").toString();
    result.original=object.value("original").toString();
    result.efixed=object.value("efixed").toBool();
    result.bare=object.value("bare").toBool();
    result.hitPartner=object.value("hit_partner").toBool();
    result.noncontent=object.value("noncontent").toBool();
    result.noDisplay=object.value("no_display").toBool();
    result.axialPoint=object.value("axial_point").toBool();
    result.extras=readExtras(object.value("extras"));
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

// V08-03: a period matrix as JSON rows, and back.
QJsonArray matrixJson(const QVector<QVector<QString>> &rows)
{
    QJsonArray result;
    for(const auto &row: rows) result.append(stringsJson(row));
    return result;
}

QVector<QVector<QString>> readMatrix(const QJsonValue &value)
{
    QVector<QVector<QString>> result;
    for(const auto &row: value.toArray()) {
        QVector<QString> values;
        for(const auto &entry: row.toArray()) values.append(entry.toString());
        result.append(values);
    }
    return result;
}

// One whitespace-separated datafile list item: text with top-level spaces is
// parenthesized so the period or vertex list cannot split it (V06 rule).
QString listValue(QString text)
{
    text=text.trimmed();
    int depth=0; bool spaced=false;
    for(const QChar ch: text) {
        if(ch=='(') ++depth; else if(ch==')') --depth;
        else if(ch.isSpace() && depth==0) spaced=true;
    }
    return spaced?"("+text+")":text;
}

// The `* + -` symbol of one torus wrap entry, as read_edges() reads it.
QString wrapSymbol(int value)
{
    return value>0?"+":value<0?"-":"*";
}

std::optional<double> plainNumber(const QString &text)
{
    // D-152/D-155: short ASCII integers are exact in double. Other syntax
    // keeps the existing conversion and finite-value check.
    if(!text.isEmpty() && text.size()<=6) {
        int integer=0;
        bool digits=true;
        for(const auto ch:text) {
            if(ch<'0' || ch>'9') { digits=false; break; }
            integer=10*integer+ch.unicode()-'0';
        }
        if(digits) return integer;
    }
    bool ok=false;
    const double value=text.trimmed().toDouble(&ok);
    if(!ok || !std::isfinite(value)) return std::nullopt;
    return value;
}

// Solves M c = d for the coordinates c of d in the basis of the columns of M
// (Gaussian elimination with partial pivoting); nothing when M is singular.
std::optional<QVector<double>> solve(QVector<QVector<double>> m,QVector<double> d)
{
    const int n=d.size();
    for(int col=0;col<n;++col) {
        int pivot=col;
        for(int row=col+1;row<n;++row) if(std::fabs(m[row][col])>std::fabs(m[pivot][col])) pivot=row;
        if(std::fabs(m[pivot][col])<1e-14) return std::nullopt;
        std::swap(m[pivot],m[col]); std::swap(d[pivot],d[col]);
        for(int row=0;row<n;++row) {
            if(row==col) continue;
            const double f=m[row][col]/m[col][col];
            for(int k=col;k<n;++k) m[row][k]-=f*m[col][k];
            d[row]-=f*d[col];
        }
    }
    for(int i=0;i<n;++i) d[i]/=m[i][i];
    return d;
}

template<class T>
void checkLabels(const QVector<T> &items, const QString &kind, QList<Diagnostic> &out)
{
    QSet<QString> labels;
    labels.reserve(items.size());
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

// V08-04: labels compare as the positive integers they are.
bool labelLess(const QString &a,const QString &b)
{
    return a.size()!=b.size()?a.size()<b.size():a<b;
}

// The sign of the permutation that sorts `labels` ascending: +1 even, -1 odd,
// 0 when a label repeats.
int permutationSign(QVector<QString> labels)
{
    int sign=1;
    for(int i=0;i<labels.size();++i)
        for(int j=i+1;j<labels.size();++j) {
            if(labels[i]==labels[j]) return 0;
            if(labelLess(labels[j],labels[i])) sign=-sign;
        }
    return sign;
}

double determinant(QVector<QVector<double>> m)
{
    const int n=m.size();
    double result=1;
    for(int c=0;c<n;++c) {
        int pivot=c;
        for(int r=c+1;r<n;++r) if(std::fabs(m[r][c])>std::fabs(m[pivot][c])) pivot=r;
        if(m[pivot][c]==0) return 0;
        if(pivot!=c) { std::swap(m[pivot],m[c]); result=-result; }
        result*=m[c][c];
        for(int r=c+1;r<n;++r) {
            const double f=m[r][c]/m[c][c];
            for(int k=c;k<n;++k) m[r][k]-=f*m[c][k];
        }
    }
    return result;
}

} // namespace

QList<Diagnostic> ModelDocument::validate() const
{
    QList<Diagnostic> result;
    // V08-02: representation, element order and integration orders, with the
    // rules src/lexinit.c and src/model.c apply while reading the header.
    const bool stringModel=settings.representation=="string";
    const bool quadratic=settings.order=="quadratic";
    const bool simplexModel=settings.representation=="simplex";
    if(!stringModel && !simplexModel && settings.representation!="soapfilm")
        issue(result,"invalid_representation","Representation '"+settings.representation+
              "' must be string, soapfilm or simplex",authorId,"representation");
    // V08-04: surface_dimension belongs to the simplex representation
    // (src/lexinit.c: error 1064 above the space dimension, 1107 for a
    // surface dimension over 2 without simplex_representation).
    if(simplexModel) {
        if(settings.surfaceDimension<1 || settings.surfaceDimension>settings.spaceDimension)
            issue(result,"surface_dimension","surface_dimension "+QString::number(settings.surfaceDimension)+
                  " must be 1 to the space dimension "+QString::number(settings.spaceDimension)+
                  " (engine error 1064)",authorId,"surface_dimension");
        if(settings.order!="linear")
            issue(result,"simplex_order","A simplex model is authored linear; simplex Lagrange elements are "
                  "outside card V08-04 (the lagrange command converts a loaded simplex model)",authorId,"order");
        if(!settings.periodic.isEmpty() || !settings.symmetryGroup.isEmpty())
            issue(result,"simplex_periodic","Periodic and symmetry-group simplex models are outside card V08-04; "
                  "clear the torus or symmetry group, or use soapfilm",authorId,"representation");
        if(!edges.isEmpty())
            issue(result,"simplex_edges","A simplex model lists facets as vertex lists and the engine derives "
                  "their edges; this document has "+QString::number(edges.size())+" edge(s)",authorId,
                  "representation");
    } else if(settings.surfaceDimension!=2)
        issue(result,"surface_dimension","surface_dimension "+QString::number(settings.surfaceDimension)+
              " needs simplex_representation (engine error 1107); a "+settings.representation+
              " model's dimension follows its representation",authorId,"surface_dimension");
    if(settings.order!="linear" && !quadratic && settings.order!="lagrange")
        issue(result,"invalid_order","Element order '"+settings.order+
              "' must be linear, quadratic or lagrange",authorId,"order");
    if(settings.order=="lagrange") {
        if(settings.lagrangeOrder<1 || settings.lagrangeOrder>20)
            issue(result,"lagrange_order","Lagrange order "+QString::number(settings.lagrangeOrder)+
                  " must be 1 to 20 (engine errors 1799/3505; MAXLAGRANGE is 20)",authorId,"lagrange_order");
    } else if(settings.lagrangeOrder!=0)
        issue(result,"lagrange_order_without_lagrange","lagrange_order "+QString::number(settings.lagrangeOrder)+
              " is set, but the element order is "+settings.order+"; lagrange_order belongs to the "
              "lagrange order only",authorId,"lagrange_order");
    if(quadratic && settings.spaceDimension>3)
        issue(result,"quadratic_dimension","A quadratic model in R^"+QString::number(settings.spaceDimension)+
              " needs convert_to_quantities before the datafile is read (engine error 1807)",authorId,"order");
    auto integrationOrder=[&](const QString &text,const QString &keyword) {
        if(text.trimmed().isEmpty()) return;
        bool ok=false; const int value=text.trimmed().toInt(&ok);
        if(!ok || value<1) issue(result,"integration_order",keyword+" '"+text+"' must be a positive "
            "integer; the engine ignores anything else with a warning (1093-1098)",authorId,keyword);
    };
    integrationOrder(settings.integralOrder,"integral_order");
    integrationOrder(settings.integralOrder1D,"integral_order_1d");
    integrationOrder(settings.integralOrder2D,"integral_order_2d");
    if(settings.spaceDimension<2)
        issue(result,"invalid_dimension","Space dimension must be at least 2",
              authorId,"space_dimension");

    QSet<AuthorId> ids;
    ids.reserve(1+vertices.size()+edges.size()+facets.size()+bodies.size()+parameters.size()+
                constraints.size()+boundaries.size()+methodInstances.size()+quantities.size()+
                warningControls.size()+attributes.size()+headerArrays.size());
    auto id=[&](const AuthorId &value, const char *kind) {
        if(!isAuthorId(value)) issue(result,"invalid_author_id",
            QLatin1String(kind)+" has a non-canonical author ID",value,"author_id");
        if(ids.contains(value)) issue(result,"duplicate_author_id",
            "Author ID "+value+" is used more than once",value,"author_id");
        ids.insert(value);
    };
    id(authorId,"Document");
    for(const auto &item: warningControls) id(item.authorId,"Warning control");
    for(const auto &item: attributes) id(item.authorId,"Extra attribute");
    for(const auto &item: headerArrays) id(item.authorId,"Header array");
    for(const auto &item: parameters) id(item.authorId,"Parameter");
    for(const auto &item: constraints) id(item.authorId,"Constraint");
    for(const auto &item: boundaries) id(item.authorId,"Boundary");
    for(const auto &item: methodInstances) id(item.authorId,"Method instance");
    for(const auto &item: quantities) {
        id(item.authorId,"Quantity");
        for(const auto &use: item.methods) if(use.inlineInstance) id(use.instance.authorId,"Inline method instance");
    }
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
        // A finite numeric literal has no names, operators or context rules
        // to validate. Large imported models contain thousands of these.
        if(plainNumber(text)) return;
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
        // 21e: a parameter_file parameter has a file instead of a value.
        if(!item.valueFile.isEmpty()) {
            if(!item.value.trimmed().isEmpty()) issue(result,"value_and_file",
                "Parameter "+item.name+" has both a value and a parameter_file",item.authorId,"value_file");
            if(item.valueFile.contains('"') || item.valueFile.contains('\n') || item.valueFile.contains('\r'))
                issue(result,"invalid_file_name","Parameter "+item.name+" parameter_file name cannot hold a "
                      "quote or a line break",item.authorId,"value_file");
        } else if(item.value.trimmed().isEmpty()) issue(result,"missing_expression",
            "Parameter "+item.name+" needs a value",item.authorId,"value");
        // The datafile is read top to bottom: a value sees earlier parameters only.
        Ex::Context sequential=value; sequential.parameters=earlier;
        checkExpression(item.value,sequential,item.authorId,"value","Parameter "+item.name+" value");
        earlier<<item.name;
        // 21n: pdelta and pscale are constant expressions read after the
        // value (the parameter itself is declared by then); empty is the
        // engine default (0.0001 and 1).  The reader takes any value,
        // measured: a delta of 0 or less and a scale of 0 load.
        sequential.parameters=earlier;
        checkExpression(item.delta,sequential,item.authorId,"delta","Parameter "+item.name+" pdelta");
        checkExpression(item.scale,sequential,item.authorId,"scale","Parameter "+item.name+" pscale");
        if(!item.delta.trimmed().isEmpty()) {
            const auto delta=advisoryValue(item.delta);
            if(delta && *delta<=0) result.append({Diagnostic::Warning,"nonpositive_delta","Parameter "+item.name+
                " pdelta "+item.delta.trimmed()+" is not positive: the engine takes it, but its finite-difference "
                "gradient divides by it",item.authorId,"delta"});
        }
        if(!item.scale.trimmed().isEmpty()) {
            const auto scale=advisoryValue(item.scale);
            if(scale && *scale==0 && item.optimizing) result.append({Diagnostic::Warning,"zero_scale","Optimizing "
                "parameter "+item.name+" has pscale 0: the engine takes it and never moves the parameter",
                item.authorId,"scale"});
        }
    }
    // 21n: constraint_tolerance and scale_limit are constant expressions over
    // the parameters.  A tolerance of 0 or less is replaced by the default
    // with warning 2102 (measured), so the author refuses it.
    {
        Ex::Context setting=value; setting.parameters=parameterNames;
        checkExpression(settings.constraintTolerance,setting,authorId,"constraint_tolerance","constraint_tolerance");
        checkExpression(settings.scaleLimit,setting,authorId,"scale_limit","scale_limit");
        checkExpression(settings.gravityConstant,setting,authorId,"gravity_constant","gravity constant");
        for(auto it=settings.legacyEnergies.cbegin();it!=settings.legacyEnergies.cend();++it) {
            if(it.key()=="wulff" || it.key()=="approximate_curvature") continue;
            if(!it.value().isEmpty()) checkExpression(it.value(),setting,authorId,it.key(),it.key());
        }
        for(auto it=settings.physicalSettings.cbegin();it!=settings.physicalSettings.cend();++it) {
            if(it.key()=="normal_curvature" || it.key()=="boundary_curvature") continue;
            if(it.key()=="mobility") {
                Ex::Context formula=value; formula.where=Ex::Context::MethodIntegrand;
                formula.integrandCoordinates=settings.spaceDimension;
                checkExpression(it.value(),formula,authorId,it.key(),it.key());
            } else if(!it.value().isEmpty()) checkExpression(it.value(),setting,authorId,it.key(),it.key());
        }
        if(!settings.mobilityTensor.isEmpty()) {
            const int n=settings.spaceDimension;
            if(settings.mobilityTensor.size()!=n) issue(result,"mobility_tensor_arity",
                "mobility_tensor needs "+QString::number(n)+" rows",authorId,"mobility_tensor");
            Ex::Context formula=value; formula.where=Ex::Context::MethodIntegrand;
            formula.integrandCoordinates=n;
            for(int row=0;row<settings.mobilityTensor.size();++row) {
                if(settings.mobilityTensor[row].size()!=n) issue(result,"mobility_tensor_arity",
                    "mobility_tensor row "+QString::number(row+1)+" needs "+QString::number(n)+" values",
                    authorId,"mobility_tensor");
                for(int column=0;column<settings.mobilityTensor[row].size();++column)
                    checkExpression(settings.mobilityTensor[row][column],formula,authorId,
                        "mobility_tensor:"+QString::number(row)+":"+QString::number(column),"mobility tensor entry");
            }
        }
        if(settings.physicalSettings.contains("mobility") && !settings.mobilityTensor.isEmpty())
            issue(result,"mobility_conflict","Choose either mobility or mobility_tensor",authorId,"mobility");
        // 21u: the metric is a grid of coordinate formulas (src/lexinit.c
        // METRIC_ reads N x N with exparse); conformal_metric is one.  The
        // view values are constants (read_const, read_array_initializer).
        const auto &mv=settings.metricView;
        {
            const int n=settings.spaceDimension;
            Ex::Context formula=value; formula.where=Ex::Context::MethodIntegrand;
            formula.integrandCoordinates=n;
            if(!mv.metricKind.isEmpty() && mv.metricKind!="metric" && mv.metricKind!="conformal_metric")
                issue(result,"metric_kind","The metric is metric or conformal_metric",authorId,"metric_kind");
            if(mv.metricKind=="metric") {
                bool shaped=mv.metric.size()==n;
                for(const auto &row:mv.metric) shaped&=row.size()==n;
                if(!shaped) issue(result,"metric_arity","metric needs "+QString::number(n)+" rows of "+
                    QString::number(n)+" formulas (engine error 1072)",authorId,"metric");
                for(int row=0;row<mv.metric.size();++row)
                    for(int column=0;column<mv.metric[row].size();++column) {
                        const auto role="metric:"+QString::number(row)+":"+QString::number(column);
                        if(mv.metric[row][column].trimmed().isEmpty())
                            issue(result,"missing_expression","metric entry "+QString::number(row+1)+","+
                                  QString::number(column+1)+" is empty (engine error 1072)",authorId,role);
                        else checkExpression(mv.metric[row][column],formula,authorId,role,"metric entry");
                    }
            } else if(!mv.metric.isEmpty()) issue(result,"metric_kind","A metric grid needs the metric kind",
                                                  authorId,"metric");
            if(mv.metricKind=="conformal_metric") {
                if(mv.conformalMetric.trimmed().isEmpty()) issue(result,"missing_expression",
                    "conformal_metric needs a formula (engine error 1071)",authorId,"conformal_metric");
                else checkExpression(mv.conformalMetric,formula,authorId,"conformal_metric","conformal metric");
            } else if(!mv.conformalMetric.isEmpty()) issue(result,"metric_kind",
                "A conformal factor needs the conformal_metric kind",authorId,"conformal_metric");
            // src/filml.c, stringl.c, metric.c test klein_metric_flag first,
            // so a Klein model ignores a metric grid or conformal factor.
            if(mv.kleinMetric && !mv.metricKind.isEmpty()) issue(result,"metric_conflict","klein_metric replaces "
                "the "+mv.metricKind+"; the engine would ignore it. Choose one metric",authorId,"klein_metric");
            if(mv.kleinMetric) for(const auto &vertex:vertices) {
                double r2=0; bool plain=vertex.coordinates.size()==n;
                for(const auto &c:vertex.coordinates) {
                    bool ok=false; const double x=c.trimmed().toDouble(&ok);
                    plain&=ok; r2+=x*x;
                }
                if(plain && r2>=1) issue(result,"klein_disk","Vertex "+vertex.sourceLabel+" is outside the unit "
                    "ball of the Klein model (engine error 2087)",vertex.authorId,"coordinates");
            }
            Ex::Context constant=value; constant.parameters=parameterNames;
            auto constants=[&](const QVector<QString> &cells,const QString &role,const QString &what) {
                for(int k=0;k<cells.size();++k) {
                    if(cells[k].trimmed().isEmpty()) issue(result,"missing_expression",what+" value "+
                        QString::number(k+1)+" is empty",authorId,role+QString::number(k));
                    else checkExpression(cells[k],constant,authorId,role+QString::number(k),what+" value");
                }
            };
            if(!mv.viewMatrix.isEmpty()) {
                bool shaped=mv.viewMatrix.size()==n+1;
                for(const auto &row:mv.viewMatrix) shaped&=row.size()==n+1;
                if(!shaped) issue(result,"view_matrix_arity","view_matrix needs "+QString::number(n+1)+" rows of "+
                    QString::number(n+1)+" values (engine error 1861)",authorId,"view_matrix");
                for(int row=0;row<mv.viewMatrix.size();++row)
                    constants(mv.viewMatrix[row],"view_matrix:"+QString::number(row)+":","view_matrix");
            }
            if(!mv.displayOrigin.isEmpty()) {
                if(mv.displayOrigin.size()!=n) issue(result,"display_origin_arity","display_origin needs "+
                    QString::number(n)+" values (engine error 3861)",authorId,"display_origin");
                constants(mv.displayOrigin,"display_origin:","display_origin");
            }
            // measured: clip_coeff holds MAXCLIPS = 10 planes of MAXCOORD+2
            // = 6 values (errors 2539 and 2132); the engine uses N+1 of them.
            if(mv.clipCoeff.size()>10) issue(result,"clip_coeff_arity","clip_coeff holds at most 10 planes "
                "(engine error 2539)",authorId,"clip_coeff");
            for(int row=0;row<mv.clipCoeff.size();++row) {
                if(mv.clipCoeff[row].isEmpty() || mv.clipCoeff[row].size()>n+1)
                    issue(result,"clip_coeff_arity","clip plane "+QString::number(row+1)+" needs 1 to "+
                          QString::number(n+1)+" values",authorId,"clip_coeff");
                constants(mv.clipCoeff[row],"clip_coeff:"+QString::number(row)+":","clip_coeff");
            }
            if(!mv.sliceCoeff.isEmpty() && mv.sliceCoeff.size()>n+1)
                issue(result,"slice_coeff_arity","slice_coeff needs 1 to "+QString::number(n+1)+" values",
                      authorId,"slice_coeff");
            constants(mv.sliceCoeff,"slice_coeff:","slice_coeff");
            if(!mv.zoomRadius.isEmpty()) checkExpression(mv.zoomRadius,constant,authorId,"zoom_radius","zoom_radius");
            if(!mv.zoomVertex.isEmpty()) {
                bool number=false; mv.zoomVertex.toInt(&number);
                bool found=false;
                for(const auto &vertex:vertices) found|=vertex.sourceLabel==mv.zoomVertex;
                if(!number) issue(result,"zoom_vertex","zoom_vertex needs a vertex number (engine warning 1092)",
                                  authorId,"zoom_vertex");
                else if(!found) result.append({Diagnostic::Warning,"zoom_vertex","zoom_vertex "+mv.zoomVertex+
                    " names no vertex: the engine loads it and its zoom command then reports warning 1640",
                    authorId,"zoom_vertex"});
            }
        }
        if(settings.legacyEnergies.contains("wulff")) {
            const auto file=settings.legacyEnergies.value("wulff");
            if(file.isEmpty() || file.contains('"') || file.contains('\n') || file.contains('\r'))
                issue(result,"wulff_file","Wulff needs one quoted file name without a quote or newline",
                      authorId,"wulff");
        }
        for(const auto &keyword:{"square_gaussian_curvature","mean_curvature_integral","gauss_curvature"})
            if(settings.legacyEnergies.contains(keyword) && settings.representation!="soapfilm")
                issue(result,"legacy_energy_domain",QString(keyword)+" requires the soapfilm representation",
                      authorId,keyword);
        if(!settings.constraintTolerance.trimmed().isEmpty()) {
            const auto tolerance=advisoryValue(settings.constraintTolerance);
            if(tolerance && *tolerance<=0) issue(result,"invalid_constraint_tolerance","constraint_tolerance "+
                settings.constraintTolerance.trimmed()+" must be positive: the engine replaces it with 1e-12 "
                "(warning 2102)",authorId,"constraint_tolerance");
        }
        if(!settings.scaleLimit.trimmed().isEmpty()) {
            const auto limit=advisoryValue(settings.scaleLimit);
            if(limit && *limit<=0) result.append({Diagnostic::Warning,"nonpositive_scale_limit","scale_limit "+
                settings.scaleLimit.trimmed()+" is not positive: the engine takes it, and the iteration's scale "
                "factor can then not be positive",authorId,"scale_limit"});
        }
    }
    // 21o: autochop, diffusion and scale are constant expressions over the
    // parameters.  What the reader takes as written but the manual warns
    // about is a warning; what it cannot read is an error.
    {
        const auto &e=settings.evolution;
        Ex::Context setting=value; setting.parameters=parameterNames;
        checkExpression(e.autochop,setting,authorId,"autochop","autochop length");
        checkExpression(e.diffusion,setting,authorId,"diffusion","diffusion coefficient");
        checkExpression(e.scale,setting,authorId,"scale","scale");
        auto warn=[&](const QString &code,const QString &message,const QString &field) {
            result.append({Diagnostic::Warning,code,message,authorId,field});
        };
        if(e.scaleFixed && e.scale.trimmed().isEmpty()) issue(result,"missing_scale","A fixed scale needs a value: "
            "`scale fixed` is engine warning 1103 and SYNTAX ERROR 1106",authorId,"scale");
        if(!e.scale.trimmed().isEmpty()) {
            const auto scale=advisoryValue(e.scale);
            if(scale && *scale<=0 && e.scaleFixed) warn("nonpositive_scale","Fixed scale "+e.scale.trimmed()+" is not "
                "positive: the engine takes it; a fixed scale of 0 never moves the surface and a negative one moves "
                "it against the force","scale");
        }
        if(scaleFollowsParameter())
            issue(result,"scale_after_parameter","scale "+e.scale.trimmed()+" reads a parameter, so it follows the "
                  "parameter declarations; the engine reads a scale line directly after a parameter declaration as "
                  "that parameter's pscale (SYNTAX ERROR 1106 without =). Give scale a value that reads no "
                  "parameter, or set a tolerance or another evolution setting",authorId,"scale");
        if(!e.autochop.trimmed().isEmpty()) {
            const auto length=advisoryValue(e.autochop);
            if(length && *length<=0) warn("nonpositive_autochop","autochop length "+e.autochop.trimmed()+" is not "
                "positive: the engine takes it, and every edge is then longer than the cutoff","autochop");
            if(settings.representation!="string") warn("autochop_soapfilm","autochop on a "+settings.representation+
                " model: in the 21o measurement the native engine crashed at the first iteration of a soap-film cube "
                "(the runtime autochop toggle too); fe/100grain.fe uses it with the string model","autochop");
        }
        if(!e.diffusion.trimmed().isEmpty()) {
            const auto coefficient=advisoryValue(e.diffusion);
            if(coefficient && *coefficient==0) warn("zero_diffusion","diffusion 0: the engine turns diffusion on with "
                "coefficient 0, so nothing diffuses, and dump drops the line","diffusion");
        }
        if(e.autopop && !e.scaleFixed) warn("autopop_optimizing","autopop with an optimizing scale: its critical "
            "length follows the scale factor, and the manual says to use it only with a fixed scale","scale");
        if(e.autopopQuartic && !e.autopop) warn("quartic_without_autopop","autopop_quartic without autopop: it only "
            "changes autopop's critical length, so it has no effect until autopop is on","autopop_quartic");
        if(e.rungeKutta && !e.scaleFixed) warn("runge_kutta_optimizing","runge_kutta applies to a fixed scale only; "
            "the scale here is optimizing","scale");
    }
    // 21n: warning numbers are integers; the engine keeps at most 100
    // suppressed (warning 4532 refuses the rest).
    {
        QVector<int> list;
        for(const auto &item: warningControls) {
            const QString what=(item.suppress?"suppress_warning ":"unsuppress_warning ")+QString::number(item.number);
            if(item.number<1) result.append({Diagnostic::Warning,"warning_number",what+": no engine warning has a "
                "number below 1; the engine takes it",item.authorId,"number"});
            if(item.suppress) {
                if(list.contains(item.number)) result.append({Diagnostic::Warning,"warning_suppressed",what+
                    ": the warning is already suppressed; the engine lists it twice",item.authorId,"number"});
                if(list.size()>=100) issue(result,"too_many_suppressed",what+": the engine suppresses at most 100 "
                    "warnings (warning 4532)",item.authorId,"number");
                else list.append(item.number);
            } else {
                const int at=list.indexOf(item.number);
                if(at<0) result.append({Diagnostic::Warning,"warning_not_suppressed",what+": the warning is not "
                    "suppressed here, so the line has no effect",item.authorId,"number"});
                else { list[at]=list.last(); list.removeLast(); }
            }
        }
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
    // 21j: energy and content integrands (src/lexinit2.c).  Each component is
    // an exparse(SDIM) expression: coordinates, parameters, no boundary
    // parameter and no equation (measured: the engine reads `e1: p1` and
    // `e1: y = 0` without an error, as P1 and as y).  The engine integrates
    // an integrand only when it has exactly integrandComponents() components
    // (src/cnstrnt.c); any other count is an engine error or is silently
    // ignored, so every other count is refused here.
    auto checkIntegrands=[&](const DeclarationIntegrands &in,const AuthorId &owner,const QString &what,
                             bool boundary) {
        const int wanted=integrandComponents();
        const int n=settings.spaceDimension;
        // MAXCONCOMP = MAXCOORD*(MAXCOORD-1)/2 energy components for a
        // constraint, MAXCOORD for a boundary; content stops at SDIM.
        const int energyLimit=boundary?4:6;
        auto components=[&](const QVector<QString> &list,const QString &block,QChar letter) {
            for(int k=0;k<list.size();++k) {
                const QString field=block+":"+QString::number(k);
                const QString name=what+" "+QString(letter)+QString::number(k+1);
                if(list[k].trimmed().isEmpty()) issue(result,"missing_expression",name+" is empty",owner,field);
                Ex::Context integrand=value;
                integrand.where=Ex::Context::MethodIntegrand;
                integrand.integrandCoordinates=n;
                checkExpression(list[k],integrand,owner,field,name);
            }
        };
        components(in.energy,"energy",'e');
        components(in.content,"content",'c');
        const QString shape=settings.representation=="string"?QString("a string model evaluates one component on "
                                                                     "the vertices on it"):
                            simplex()?QString("this simplex model integrates %1 components").arg(wanted):
                            QString("a soap film in R^%1 integrates a vector field of %1 components over the edges "
                                    "on it").arg(n);
        if(in.energy.size()>energyLimit)
            issue(result,"integrand_components",what+" energy has "+QString::number(in.energy.size())+
                  " components; the engine reads at most e"+QString::number(energyLimit)+" and stops at the next "
                  "(engine error 1106, illegal token)",owner,"energy");
        else if(!in.energy.isEmpty() && in.energy.size()!=wanted)
            issue(result,"integrand_components",what+" energy has "+QString::number(in.energy.size())+
                  " component(s), but "+shape+"; the engine ignores it (warning 1139 on each edge on it, "
                  "measured)",owner,"energy");
        if(in.content.size()>n)
            issue(result,"integrand_components",what+" content has "+QString::number(in.content.size())+
                  " components; the engine reads at most c"+QString::number(n)+" in R^"+QString::number(n)+
                  " (engine error 1106, illegal token)",owner,"content");
        else if(!in.energy.isEmpty() && !in.content.isEmpty() && in.content.size()!=in.energy.size())
            issue(result,"integrand_components",what+" has "+QString::number(in.energy.size())+" energy and "+
                  QString::number(in.content.size())+" content components; the engine warns ("+
                  (boundary?"1381":"1695")+") and evaluates the missing ones as null expressions (warning 1253, "
                  "measured)",owner,"content");
        else if(in.energy.isEmpty() && !in.content.isEmpty() && in.content.size()!=1 && in.content.size()!=n)
            issue(result,"integrand_components",what+" content has "+QString::number(in.content.size())+
                  " components; without energy the engine reads 1 or "+QString::number(n)+" (engine error "+
                  (boundary?"1449":"1696")+")",owner,"content");
        else if(!in.content.isEmpty() && in.content.size()!=wanted)
            issue(result,"integrand_components",what+" content has "+QString::number(in.content.size())+
                  " component(s), but "+shape+"; the engine ignores it (measured)",owner,"content");
        if(!in.contentRank.trimmed().isEmpty()) {
            // read_const(): a constant expression, truncated to an integer
            // (measured: 1.5 reads as 1, angle/20 with angle 45 as 2).
            checkExpression(in.contentRank,value,owner,"content_rank",what+" content_rank");
            bool integer=false;
            in.contentRank.trimmed().toInt(&integer);
            bool number=false;
            in.contentRank.trimmed().toDouble(&number);
            if(number && !integer) result.append({Diagnostic::Warning,"content_rank_fraction",what+" content_rank "+
                in.contentRank.trimmed()+" is not an integer; the engine truncates it (measured: 1.5 reads as 1)",
                owner,"content_rank"});
        }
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
        checkIntegrands(item.integrands,item.authorId,"Constraint "+item.sourceLabel,false);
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
        checkIntegrands(item.integrands,item.authorId,"Boundary "+item.sourceLabel,true);
    }
    // ---- V08-01 named method instances and quantities -----------------------
    // Names share the engine's global symbol table with parameters and named
    // constraints.  Every method rule below is one the engine enforces while
    // reading the datafile (src/lexinit2.c read_instance_attr(),
    // read_named_quantity(), src/quantity.c new_method_instance()); the error
    // numbers are the engine's.
    auto declarationName=[&](const QString &kind,const QString &name,const AuthorId &owner) {
        if(!identifier(name)) {
            issue(result,"invalid_name",kind+" name '"+name+"' is not an Evolver identifier",owner,"name");
            return;
        }
        if(reservedName(name)) issue(result,"reserved_name",kind+" name '"+name+
            "' is an engine token (coordinate, boundary parameter or constant)",owner,"name");
        if(declarationNames.contains(name.toLower())) issue(result,"duplicate_declaration",
            "Declaration name '"+name+"' is duplicated",owner,"name");
        declarationNames.insert(name.toLower());
    };
    const int n=settings.spaceDimension;
    auto checkInstance=[&](const MethodInstance &item,const AuthorId &owner,const QString &what,
                           const QString &prefix) {
        if(item.method.trimmed().isEmpty()) {
            issue(result,"missing_method",what+" needs a method from basic_gen_methods[]",owner,prefix+"method");
            return;
        }
        const auto *info=findMethod(item.method);
        if(!info) {
            issue(result,"unknown_method",what+" uses '"+item.method+"', which is not a compiled method "
                  "(engine error 1559: No method exists)",owner,prefix+"method");
            return;
        }
        checkExpression(item.modulus,value,owner,prefix+"modulus",what+" modulus");
        checkExpression(item.parameter1,value,owner,prefix+"parameter_1",what+" parameter_1");
        auto integrand=value;
        integrand.where=Ex::Context::MethodIntegrand;
        integrand.integrandCoordinates=info->extraDimensions()?2*n:n;
        const bool hasScalar=!item.scalarIntegrand.trimmed().isEmpty();
        if(info->scalarIntegrand() && !hasScalar) issue(result,"missing_integrand",what+": "+info->name+
            " needs a scalar_integrand (engine error 1725)",owner,prefix+"scalar");
        if(!info->scalarIntegrand() && hasScalar) issue(result,"unexpected_integrand",what+": "+info->name+
            " has no scalar integrand (engine error 1714)",owner,prefix+"scalar");
        checkExpression(item.scalarIntegrand,integrand,owner,prefix+"scalar",what+" scalar integrand");

        int vectorWanted=0;
        if(info->vectorIntegrand()) vectorWanted=vectorComponents(n);
        if(info->kVectorIntegrand()) {
            bool ok=false;
            const int order=item.kVectorOrder.trimmed().toInt(&ok);
            if(!ok || order<1 || order>=n) issue(result,"k_vector_order",what+": "+info->name+
                " needs k_vector_order k with 1 <= k < "+QString::number(n)+" (engine errors 1717/2862)",
                owner,prefix+"k_vector_order");
            else vectorWanted=kVectorComponents(n,order);
        } else if(!item.kVectorOrder.trimmed().isEmpty())
            result.append({Diagnostic::Warning,"unused_setting",what+": k_vector_order is read only by "
                "k-vector methods; "+info->name+" ignores it",owner,prefix+"k_vector_order"});
        const bool vectorMethod=info->vectorIntegrand() || info->kVectorIntegrand();
        if(vectorMethod && item.vectorIntegrand.isEmpty()) issue(result,"missing_integrand",what+": "+
            info->name+" needs a vector_integrand (engine error 1726)",owner,prefix+"vector");
        if(!vectorMethod && !item.vectorIntegrand.isEmpty()) issue(result,"unexpected_integrand",what+": "+
            info->name+" has no vector integrand (engine error 1716)",owner,prefix+"vector");
        if(vectorWanted>0 && !item.vectorIntegrand.isEmpty() && item.vectorIntegrand.size()!=vectorWanted)
            issue(result,"component_arity",what+" has "+QString::number(item.vectorIntegrand.size())+
                  " vector components; "+info->name+" in R^"+QString::number(n)+" reads q1..q"+
                  QString::number(vectorWanted)+" (engine error 1719)",owner,prefix+"vector");
        for(int c=0;c<item.vectorIntegrand.size();++c) {
            const QString field=prefix+"vector:"+QString::number(c);
            if(item.vectorIntegrand[c].trimmed().isEmpty()) issue(result,"missing_expression",
                what+" vector component q"+QString::number(c+1)+" is empty",owner,field);
            checkExpression(item.vectorIntegrand[c],integrand,owner,field,
                            what+" vector q"+QString::number(c+1));
        }
        const int formWanted=formComponents(n);
        if(info->formIntegrand() && item.formIntegrand.isEmpty()) issue(result,"missing_integrand",what+": "+
            info->name+" needs a form_integrand",owner,prefix+"form");
        if(!info->formIntegrand() && !item.formIntegrand.isEmpty()) issue(result,"unexpected_integrand",what+": "+
            info->name+" has no 2-form integrand (engine error 1721)",owner,prefix+"form");
        if(info->formIntegrand() && !item.formIntegrand.isEmpty() && item.formIntegrand.size()!=formWanted)
            issue(result,"component_arity",what+" has "+QString::number(item.formIntegrand.size())+
                  " 2-form components; a 2-form in R^"+QString::number(n)+" has q1..q"+
                  QString::number(formWanted)+" (engine error 1723)",owner,prefix+"form");
        for(int c=0;c<item.formIntegrand.size();++c) {
            const QString field=prefix+"form:"+QString::number(c);
            if(item.formIntegrand[c].trimmed().isEmpty()) issue(result,"missing_expression",
                what+" form component q"+QString::number(c+1)+" is empty",owner,field);
            checkExpression(item.formIntegrand[c],integrand,owner,field,what+" form q"+QString::number(c+1));
        }
        // 21p: element_modulus names a real scalar extra attribute of the
        // method's element type (src/lexinit2.c read_instance_attr(); the
        // CLI refuses the datafile with each error below, measured).
        if(!item.elementModulus.trimmed().isEmpty()) {
            const ExtraAttribute *modulus=nullptr;
            for(const auto &attribute: attributes)
                if(attribute.name.compare(item.elementModulus.trimmed(),Qt::CaseInsensitive)==0) modulus=&attribute;
            const QString field=prefix+"element_modulus";
            if(!modulus)
                issue(result,"element_modulus",what+": element_modulus "+item.elementModulus+" is not a declared "
                      "extra attribute; declare it above the method (engine errors 2123 and 2124)",owner,field);
            else if(modulus->element!=info->element)
                issue(result,"element_modulus",what+": element_modulus "+modulus->name+" is a "+modulus->element+
                      " attribute, but "+info->name+" sums over "+info->element+"s (engine error 2124)",owner,field);
            else if(!modulus->sizes.isEmpty())
                issue(result,"element_modulus",what+": element_modulus "+modulus->name+" is an array; the reader "
                      "takes a scalar attribute only (engine error 2123)",owner,field);
            else if(modulus->type!="real")
                issue(result,"element_modulus",what+": element_modulus "+modulus->name+" is "+modulus->type+
                      "; it must be real (engine error 2125)",owner,field);
        }
        // 21p: the knot, curvature and elastic families' measured needs.
        const auto notes=methodNotes(info->name);
        if(!notes.facetsError.isEmpty() && settings.representation=="string")
            issue(result,"method_model",what+": "+info->name+" needs 2-D facets; the engine refuses it in a string "
                  "model (engine error "+notes.facetsError+", measured)",owner,prefix+"method");
        if(notes.soapfilmOnly && settings.representation=="simplex")
            issue(result,"method_model",what+": "+info->name+" requires the soapfilm representation (engine error "+
                  notes.facetsError+")",owner,prefix+"method");
        if(!notes.linearError.isEmpty() && settings.order!="linear")
            issue(result,"method_model",what+": "+info->name+" is only for the linear model; the engine refuses it "
                  "in the "+settings.order+" model (engine error "+notes.linearError+", measured with M 2)",
                  owner,prefix+"method");
        if(notes.maxSpaceDimension>0 && n>notes.maxSpaceDimension)
            issue(result,"method_model",what+": "+info->name+" works in phase space of 2N coordinates, at most "
                  "MAXCOORD 4, so R^"+QString::number(n)+" is too high (engine error "+notes.maxDimensionError+
                  ", measured)",owner,prefix+"method");
        for(const auto &need: notes.attributes) {
            const ExtraAttribute *found=nullptr;
            for(const auto &attribute: attributes)
                if(attribute.name.compare(need.name,Qt::CaseInsensitive)==0) found=&attribute;
            const QString sized=need.sizes.isEmpty()?QString():"["+[&] {
                QStringList s; for(const int size: need.sizes) s<<QString::number(size); return s.join("][");
            }()+"]";
            if(!found || found->element!=need.element) {
                issue(result,"method_attribute",what+": "+info->name+" needs the "+need.element+" extra attribute "+
                      need.name+(need.real?" real"+sized:QString())+"; declare it (engine error "+need.error+
                      ", measured)",owner,prefix+"method");
                continue;
            }
            if(!need.sizes.isEmpty() && found->sizes!=need.sizes)
                issue(result,"method_attribute",what+": "+info->name+" needs "+need.name+sized+" (engine error "+
                      need.sizeError+")",owner,prefix+"method");
            else if(need.real && found->type!="real")
                result.append({Diagnostic::Warning,"method_attribute",what+": "+info->name+" reads "+need.name+
                    " as real, but it is declared "+found->type+"; the engine does not check the type",
                    owner,prefix+"method"});
        }
        // A string model's facets are areas bounded by edges (fe/slidestr.fe);
        // the engine decides what a facet method computes there.
        if(settings.representation=="string" && info->element=="facet")
            result.append({Diagnostic::Warning,"method_representation",what+": "+info->name+" is a facet "
                "method; in a string model it acts only on the model's facets (areas bounded by edges)",
                owner,prefix+"method"});
    };
    QHash<AuthorId,const MethodInstance *> instanceById;
    for(const auto &item: methodInstances) {
        instanceById.insert(item.authorId,&item);
        if(item.name.isEmpty()) issue(result,"invalid_name","A method_instance declaration needs a name",
                                      item.authorId,"name");
        else declarationName("Method instance",item.name,item.authorId);
        checkInstance(item,item.authorId,"Method instance "+item.name,QString());
    }
    QHash<AuthorId,const Quantity *> quantityById;
    QHash<AuthorId,QStringList> quantityElements;   // element types a quantity's methods act on
    for(const auto &item: quantities) {
        quantityById.insert(item.authorId,&item);
        declarationName("Quantity",item.name,item.authorId);
        const QString what="Quantity "+item.name;
        static const QStringList roles={"energy","fixed","conserved","info_only"};
        if(!roles.contains(item.role)) issue(result,"invalid_role",what+" role '"+item.role+
            "' must be energy, fixed, conserved or info_only (engine error 1736)",item.authorId,"role");
        if(item.role=="fixed" && item.target.trimmed().isEmpty()) issue(result,"missing_expression",
            what+" is fixed and needs a target value (engine error 1735)",item.authorId,"target");
        if(item.role!="fixed" && !item.target.trimmed().isEmpty()) issue(result,"unexpected_target",
            what+" is "+item.role+"; only a fixed quantity has a target value",item.authorId,"target");
        checkExpression(item.target,value,item.authorId,"target",what+" target");
        checkExpression(item.modulus,value,item.authorId,"modulus",what+" modulus");
        checkExpression(item.tolerance,value,item.authorId,"tolerance",what+" tolerance");
        checkExpression(item.volconst,value,item.authorId,"volconst",what+" volconst");
        bool numeric=false;
        const double tolerance=item.tolerance.trimmed().toDouble(&numeric);
        if(numeric && tolerance<=0) issue(result,"invalid_tolerance",what+" tolerance must be positive "
            "(engine error 2128)",item.authorId,"tolerance");
        checkExpression(item.lagrangeMultiplier,value,item.authorId,"lagrange_multiplier",what+" lagrange_multiplier");
        // 21p: measured, the reader stores it for every role, but only a fixed
        // or conserved quantity uses it (and dump writes it only for them).
        if(!item.lagrangeMultiplier.trimmed().isEmpty() && item.role!="fixed" && item.role!="conserved")
            result.append({Diagnostic::Warning,"unused_setting",what+" is "+item.role+": the engine takes its "
                "lagrange_multiplier but never uses it, and dump drops it (measured); it is the starting multiplier "
                "of a fixed or conserved quantity",item.authorId,"lagrange_multiplier"});
        const bool compound=!item.function.trimmed().isEmpty();
        if(compound) {
            if(!item.methods.isEmpty()) issue(result,"function_methods",what+" has a function and a method list; "
                "the engine takes one or the other (engine errors 1737 and 1740, measured)",item.authorId,"function");
            // Values of the named instances and of the quantities above this one.
            Ex::Context function=value; function.where=Ex::Context::QuantityFunction;
            for(const auto &instance: methodInstances) function.methodInstances<<instance.name;
            for(const auto &earlier: quantities) {
                if(earlier.authorId==item.authorId) break;
                function.quantities<<earlier.name;
            }
            const auto parsed=Ex::parse(item.function,function);
            checkExpression(item.function,function,item.authorId,"function",what+" function");
            if(parsed.expr) {
                QStringList later;
                bool after=false;
                for(const auto &other: quantities) {
                    if(other.authorId==item.authorId) { after=true; continue; }
                    if(after) later<<other.name;
                }
                std::function<void(const Ex::Expr &)> names=[&](const Ex::Expr &e) {
                    if(e.kind==Ex::Kind::QuantityValue) {
                        const auto name=e.qualifier;
                        if(name.compare(item.name,Qt::CaseInsensitive)==0)
                            issue(result,"function_reference",what+"'s function reads its own value",
                                  item.authorId,"function");
                        else if(later.contains(name,Qt::CaseInsensitive))
                            issue(result,"function_reference",what+"'s function reads quantity "+name+", which is "
                                  "declared below it; the reader knows only names above (engine errors 2381 and "
                                  "1741, measured)",item.authorId,"function");
                        else if(!function.quantities.contains(name,Qt::CaseInsensitive) &&
                                !function.methodInstances.contains(name,Qt::CaseInsensitive))
                            issue(result,"function_reference",what+"'s function reads "+name+", which is no method "
                                  "instance or quantity declared above it (engine errors 2381 and 1741, measured)",
                                  item.authorId,"function");
                    }
                    for(const auto &child: e.children) names(child);
                };
                names(*parsed.expr);
            }
        }
        if(item.methods.isEmpty() && !compound) result.append({Diagnostic::Warning,"no_methods",what+
            " has no method; its value stays 0 until a method is added",item.authorId,"methods"});
        // 21p: a method without a gradient can only be reported.
        if(item.role!="info_only") for(int i=0;i<item.methods.size();++i) {
            const auto &use=item.methods[i];
            const auto *instance=use.inlineInstance?&use.instance:methodInstance(use.reference);
            const auto *info=instance?findMethod(instance->method):nullptr;
            if(info && !info->gradient)
                issue(result,"method_gradient",what+" is "+item.role+", but "+info->name+" has no gradient: the first "
                      "iteration stops with engine error 1578 (measured). Make the quantity info_only",
                      item.authorId,"method:"+QString::number(i)+":method");
        }
        QSet<AuthorId> referenced;
        QStringList elements;
        for(int i=0;i<item.methods.size();++i) {
            const auto &use=item.methods[i];
            const QString prefix="method:"+QString::number(i)+":";
            if(use.inlineInstance) {
                checkInstance(use.instance,item.authorId,what+" method "+QString::number(i+1),prefix);
                if(const auto *info=findMethod(use.instance.method)) elements<<info->element;
                continue;
            }
            const auto *named=instanceById.value(use.reference,nullptr);
            if(!named) {
                issue(result,"missing_reference",what+" references missing method instance "+use.reference,
                      item.authorId,prefix+"method");
                continue;
            }
            if(referenced.contains(use.reference)) issue(result,"duplicate_reference",what+
                " lists method instance "+named->name+" twice",item.authorId,prefix+"method");
            referenced.insert(use.reference);
            if(const auto *info=findMethod(named->method)) elements<<info->element;
        }
        quantityElements.insert(item.authorId,elements);
    }

    // 21p: the default method names resolve, when the datafile is read, to a
    // method_instance of that name or else a compiled method (src/lexinit2.c);
    // an unknown name is refused (engine errors 1559 and 2446, measured).
    for(const auto &[keyword,name]: std::initializer_list<std::pair<QString,QString>>{
            {"length_method_name",settings.lengthMethodName},{"area_method_name",settings.areaMethodName},
            {"volume_method_name",settings.volumeMethodName}}) {
        const auto text=name.trimmed();
        if(text.isEmpty()) continue;
        if(text.contains('"') || text.contains(QRegularExpression("\\s"))) {
            issue(result,"method_name",keyword+" is one quoted method name without spaces or quotes (engine errors "
                  "2485, 2590, 2096)",authorId,keyword);
            continue;
        }
        const MethodInfo *info=nullptr;
        for(const auto &instance: methodInstances)
            if(instance.name.compare(text,Qt::CaseInsensitive)==0) info=findMethod(instance.method);
        if(!info) info=findMethod(text);
        if(!info) {
            issue(result,"method_name",keyword+" \""+text+"\" is no compiled method or method_instance (engine errors "
                  "1559 and 2446: the datafile is refused, measured)",authorId,keyword);
            continue;
        }
        // Which element each default acts on (src/lexinit2.c): the length on
        // edges; the area on facets, or in a string model body areas from
        // edges; the volume on facets.  In R^2 the reader stores
        // volume_method_name as the area method.
        const bool string=settings.representation=="string";
        QString element="edge";
        if(keyword=="area_method_name") element=string?"edge":"facet";
        if(keyword=="volume_method_name") element=string && settings.spaceDimension==2?"edge":"facet";
        if(info->element!=element)
            issue(result,"method_name",keyword+" \""+text+"\" is "+(info->element=="edge"?"an ":"a ")+info->element+" method; the "+
                  keyword.section('_',0,0)+" of this model is summed over "+element+"s (measured: area_method_name "
                  "\"edge_area\" in a soap film loads with area 0)",authorId,keyword);
        if(keyword=="volume_method_name" && settings.spaceDimension==2)
            result.append({Diagnostic::Warning,"method_name","In R^2 the reader stores volume_method_name as the area "
                "method (src/lexinit.c); area_method_name says the same",authorId,keyword});
        if(keyword=="length_method_name" && !string)
            result.append({Diagnostic::Warning,"method_name","length_method_name in a "+settings.representation+
                " model: the default length is info_only there, so it changes no energy (measured: default_length)",
                authorId,keyword});
    }
    if(!settings.hessianNormal.isEmpty()) {
        const int n=settings.spaceDimension;
        if(settings.hessianNormal.size()!=n)
            issue(result,"hessian_normal","hessian_special_normal_vector lists "+
                  QString::number(settings.hessianNormal.size())+" component(s); R^"+QString::number(n)+" needs c1..c"+
                  QString::number(n)+" (measured: a missing one is engine warning 1253 at each use, one too many is "
                  "SYNTAX ERROR 1106)",authorId,"hessian_normal");
        Ex::Context normal=value; normal.where=Ex::Context::MethodIntegrand; normal.integrandCoordinates=n;
        for(int k=0;k<settings.hessianNormal.size();++k) {
            const QString field="hessian_normal_formula:"+QString::number(k);
            if(settings.hessianNormal[k].trimmed().isEmpty())
                issue(result,"missing_expression","hessian_special_normal_vector c"+QString::number(k+1)+" is empty "
                      "(engine error 2095)",authorId,field);
            checkExpression(settings.hessianNormal[k],normal,authorId,field,
                            "hessian_special_normal_vector c"+QString::number(k+1));
        }
    }

    // 21e: a load_library name is one quoted string (src/lexinit.c error 2098).
    for(int i=0;i<settings.loadLibraries.size();++i) {
        const auto &name=settings.loadLibraries[i];
        if(name.trimmed().isEmpty() || name.contains('"') || name.contains('\n') || name.contains('\r'))
            issue(result,"invalid_file_name","load_library "+QString::number(i+1)+" needs a file name without "
                  "a quote or a line break",authorId,"load_library:"+QString::number(i));
    }
    // ---- V08-03 periodic and symmetry settings ------------------------------
    // src/lexinit.c: TORUS_/TORUS_FILLED_ install the torus wrap, SYMMETRY_GROUP_
    // looks the name up in sym_register[] (error 1073), and read_periods()
    // parses exactly SDIM x SDIM expressions (error 3903 otherwise).
    const bool torusModel=!settings.periodic.isEmpty();
    const SymmetryGroupInfo *group=nullptr;
    if(torusModel && settings.periodic!="torus" && settings.periodic!="torus_filled")
        issue(result,"invalid_periodic","Periodic setting '"+settings.periodic+"' must be torus or torus_filled",
              authorId,"periodic");
    if(!settings.symmetryGroup.isEmpty()) {
        group=findSymmetryGroup(settings.symmetryGroup);
        if(!group) issue(result,"unknown_symmetry_group","Symmetry group '"+settings.symmetryGroup+
            "' is not registered in src/registry.c sym_register[] (engine error 1073)",authorId,"symmetry_group");
        if(torusModel) issue(result,"quotient_conflict","A model is either a torus or a symmetry-group quotient: "
            "symmetry_group \""+settings.symmetryGroup+"\" would replace the "+settings.periodic+" wrap; use "
            "symmetry_group \"torus\" or clear one of them",authorId,"symmetry_group");
    }
    // 21t1: the startup display mode (src/evalmore.c RAW_CELLS_,
    // CLIPPED_CELLS_, CONNECTED_CELLS_).  `connected` with no body leaves the
    // mode unchanged (warning 1234), so it is refused; the no-effect cases
    // the engine accepts are warnings.
    if(!settings.torusDisplay.isEmpty()) {
        const auto &mode=settings.torusDisplay;
        const bool cell=torusModel || !settings.displayPeriods.isEmpty();
        if(mode!="raw_cells" && mode!="clipped" && mode!="connected")
            issue(result,"torus_display","Torus display mode '"+mode+"' is not raw_cells, clipped or connected",
                  authorId,"torus_display");
        else if(mode=="connected" && bodies.isEmpty())
            issue(result,"torus_display","connected display needs a body: with none the engine keeps its "
                  "current mode (engine warning 1234)",authorId,"torus_display");
        else if(mode=="clipped" && !cell)
            result.append({Diagnostic::Warning,"torus_display","clipped display has no effect without a torus "
                  "or display_periods (engine warning 1254)",authorId,"torus_display"});
        else if(mode=="connected" && !torusModel && settings.symmetryGroup.isEmpty())
            result.append({Diagnostic::Warning,"torus_display","connected display has no effect without a "
                  "torus or symmetry group (src/graphgen.c draws raw cells)",authorId,"torus_display"});
    }
    auto periodMatrix=[&](const QVector<QVector<QString>> &rows,const QString &keyword,const QString &field) {
        if(rows.isEmpty()) return;
        bool shaped=rows.size()==n;
        for(const auto &row: rows) shaped&=row.size()==n;
        if(!shaped) {
            QStringList sizes;
            for(const auto &row: rows) sizes<<QString::number(row.size());
            issue(result,"period_count",keyword+" has "+QString::number(rows.size())+" row(s) of "+
                  sizes.join("/")+" value(s); a "+QString::number(n)+"-dimensional model reads exactly "+
                  QString::number(n)+" period vectors of "+QString::number(n)+" values (engine error "+
                  (keyword=="periods"?"3903":"1670")+")",authorId,field);
        }
        for(int i=0;i<rows.size();++i) for(int j=0;j<rows[i].size();++j) {
            const QString where=field+":"+QString::number(i)+":"+QString::number(j);
            if(rows[i][j].trimmed().isEmpty()) issue(result,"missing_expression",keyword+" row "+
                QString::number(i+1)+" value "+QString::number(j+1)+" is empty",authorId,where);
            checkExpression(rows[i][j],value,authorId,where,keyword+" ["+QString::number(i+1)+"]["+
                            QString::number(j+1)+"]");
        }
    };
    periodMatrix(settings.periods,"periods","period");
    periodMatrix(settings.displayPeriods,"display_periods","display_period");
    if(!settings.viewTransforms.isEmpty()) {
        if(settings.viewTransformKind!="view_transforms" &&
           settings.viewTransformKind!="view_transform_generators")
            issue(result,"view_transform_kind","Choose view_transforms or view_transform_generators",
                  authorId,"view_transform_kind");
        if(settings.viewTransforms.size()!=settings.viewSwapColors.size() ||
           settings.viewTransforms.size()!=settings.viewTransformColors.size())
            issue(result,"view_transform_count","Each view matrix needs its own color choice",
                  authorId,"view_transform_kind");
        for(int k=0;k<settings.viewTransforms.size();++k) {
            const auto &matrix=settings.viewTransforms[k];
            if(matrix.size()!=n+1) issue(result,"view_transform_shape","View matrix "+
                QString::number(k+1)+" needs "+QString::number(n+1)+" rows",authorId,"view_transform_kind");
            if(settings.viewSwapColors.value(k) && !settings.viewTransformColors.value(k).isEmpty())
                issue(result,"view_transform_color","A view matrix cannot have COLOR and SWAP_COLORS together",
                      authorId,"view_transform_kind");
            if(settings.viewTransformKind=="view_transform_generators" &&
               !settings.viewTransformColors.value(k).isEmpty())
                issue(result,"view_transform_color","View transform generators only accept SWAP_COLORS",
                      authorId,"view_transform_kind");
            if(!settings.viewTransformColors.value(k).isEmpty() &&
               settings.viewTransformColors.value(k).trimmed().isEmpty())
                issue(result,"view_transform_color","Choose a color for view matrix "+
                      QString::number(k+1),authorId,"view_transform_color:"+QString::number(k));
            // 21t2: src/lexinit2.c stores the color in the same slot as its
            // markers (src/extern.h SAME_COLOR 0, SWAP_COLORS 1), so color
            // black is no color and color blue is swap_colors (measured).
            const auto color=settings.viewTransformColors.value(k).trimmed().toLower();
            if(color=="black" || color=="0")
                result.append({Diagnostic::Warning,"view_transform_color","View matrix "+QString::number(k+1)+
                    ": color "+color+" is 0, which the engine reads as no color (SAME_COLOR, src/extern.h); "
                    "choose Keep front/back",authorId,"view_transform_color:"+QString::number(k)});
            if(color=="blue" || color=="1")
                result.append({Diagnostic::Warning,"view_transform_color","View matrix "+QString::number(k+1)+
                    ": color "+color+" is 1, which the engine reads as swap_colors (SWAP_COLORS, src/extern.h); "
                    "choose Swap front/back, or another color",authorId,"view_transform_color:"+QString::number(k)});
            for(int i=0;i<matrix.size();++i) {
                if(matrix[i].size()!=n+1) issue(result,"view_transform_shape","View matrix "+
                    QString::number(k+1)+" row "+QString::number(i+1)+" needs "+QString::number(n+1)+
                    " values",authorId,"view_transform_kind");
                for(int j=0;j<matrix[i].size();++j)
                    checkExpression(matrix[i][j],value,authorId,"view_transform:"+QString::number(k)+":"+
                        QString::number(i)+":"+QString::number(j),"View matrix entry");
            }
        }
    }
    // A torus or a declared group: the model is a quotient space.
    const bool quotient=torusModel || !settings.symmetryGroup.isEmpty();
    const bool periodsRead=torusModel || (group && group->usesPeriods);
    if(!settings.periods.isEmpty() && !periodsRead)
        result.append({Diagnostic::Warning,"unused_periods","periods are read, but only a torus model or the "
            "torus symmetry group uses them",authorId,"period"});
    if(!settings.displayPeriods.isEmpty() && !torusModel)
        result.append({Diagnostic::Warning,"unused_periods","display_periods only affects the display of a torus "
            "model",authorId,"display_period"});
    if(group) {
        // A group's parameters are the globals its wrap function looks up.
        auto parameterValue=[&](const QString &name) -> const Parameter * {
            for(const auto &item: parameters) if(item.name.compare(name,Qt::CaseInsensitive)==0) return &item;
            return nullptr;
        };
        for(const auto &needed: group->parameters) {
            const auto *declared=parameterValue(needed.name);
            if(!declared && needed.engineDefault.isEmpty())
                issue(result,"missing_group_parameter","Symmetry group "+group->name+" needs the parameter "+
                      needed.name+" ("+needed.meaning+")",authorId,"symmetry_group");
            else if(!declared)
                result.append({Diagnostic::Warning,"group_parameter_default","Symmetry group "+group->name+
                    " uses "+needed.name+" = "+needed.engineDefault+" (engine default); declare the parameter to "
                    "choose it",authorId,"symmetry_group"});
        }
        if(group->name=="flip_rotate")
            if(const auto *order=parameterValue("rotation_order"))
                if(const auto number=plainNumber(order->value); number && (int(*number)%2)!=0)
                    issue(result,"odd_rotation_order","flip_rotate needs an even rotation_order, not "+order->value+
                          " (engine error 1618)",authorId,"symmetry_group");
    }

    checkLabels(vertices,"vertex",result);
    checkLabels(edges,"edge",result);
    checkLabels(facets,"facet",result);
    checkLabels(bodies,"body",result);

    QHash<AuthorId,const Vertex *> vertexById;
    vertexById.reserve(vertices.size());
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
            // Numeric coordinates have no context rules. Avoid constructing
            // the diagnostic's owner/axis strings for every valid literal.
            if(plainNumber(coordinate)) continue;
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
    auto properties=[&](const ElementProperties &value, const AuthorId &owner,
                        const char *kind,const QString &label) {
        if(value.constraints.isEmpty() && value.quantities.isEmpty() && value.boundary.isEmpty()) return;
        const QString what=QLatin1String(kind)+label;
        QSet<AuthorId> seen;
        for(const auto &reference: value.constraints) {
            if(!constraintIds.contains(reference)) issue(result,"missing_reference",
                what+" references missing constraint "+reference,owner,"constraints");
            if(seen.contains(reference)) issue(result,"duplicate_reference",
                what+" repeats constraint "+reference,owner,"constraints");
            seen.insert(reference);
        }
        // V08-01: the engine applies a quantity's methods of this element's
        // type; a name whose methods all act on other elements does nothing.
        const auto element=what.section(' ',0,0).toLower();
        QSet<AuthorId> named;
        for(const auto &reference: value.quantities) {
            if(named.contains(reference)) issue(result,"duplicate_reference",
                what+" names the same quantity or method instance twice",owner,"quantities");
            named.insert(reference);
            if(quantityById.contains(reference)) {
                const auto *item=quantityById.value(reference);
                const auto elements=quantityElements.value(reference);
                if(!elements.isEmpty() && !elements.contains(element))
                    result.append({Diagnostic::Warning,"quantity_element",what+" names quantity "+item->name+
                        ", whose methods act on "+QStringList(elements).join("/")+" elements; nothing is "
                        "applied to a "+element,owner,"quantities"});
            } else if(instanceById.contains(reference)) {
                const auto *item=instanceById.value(reference);
                const auto *info=findMethod(item->method);
                // apply_method_num() records it without a type check; the
                // method's own element loop never reaches this element.
                if(info && info->element!=element)
                    result.append({Diagnostic::Warning,"method_element",what+" names method instance "+
                        item->name+", but "+info->name+" is a "+info->element+" method; it does not act on a "+
                        element,owner,"quantities"});
            } else issue(result,"missing_reference",what+" references missing quantity or method instance "+
                         reference,owner,"quantities");
        }
        if(value.boundary.isEmpty()) return;
        if(!boundaryById.contains(value.boundary)) issue(result,"missing_reference",
            what+" references missing boundary "+value.boundary,owner,"boundary");
        // src/lexinit.c errors 1126 (vertex), edge and facet equivalents.
        if(!value.constraints.isEmpty()) issue(result,"constraint_boundary_conflict",
            what+" cannot be on both a constraint and a boundary",owner,"boundary");
    };
    for(const auto &vertex: vertices)
        properties(vertex.properties,vertex.authorId,"Vertex ",vertex.sourceLabel);

    QHash<AuthorId,const Edge *> edgeById;
    QSet<AuthorId> endpoints;
    QHash<AuthorId,AuthorId> midpointOwner;
    edgeById.reserve(edges.size());
    if(std::any_of(edges.cbegin(),edges.cend(),[](const Edge &edge) { return !edge.midpoint.isEmpty(); })) {
        endpoints.reserve(vertices.size());
        for(const auto &edge: edges) endpoints<<edge.tail<<edge.head;
    }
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
        properties(edge.properties,edge.authorId,"Edge ",edge.sourceLabel);
        if(!edge.lagrangePoints.isEmpty()) {
            if(settings.order!="lagrange" || edge.lagrangePoints.size()!=settings.lagrangeOrder-1)
                issue(result,"lagrange_edge_count","Edge "+edge.sourceLabel+" needs "+
                      QString::number(settings.lagrangeOrder-1)+" interior Lagrange points",edge.authorId,"lagrange_points");
            for(const auto &point:edge.lagrangePoints)
                if(!vertexById.contains(point)) issue(result,"missing_reference","Edge "+edge.sourceLabel+
                    " references a missing Lagrange point",edge.authorId,"lagrange_points");
        }
        // V08-02: a quadratic edge lists its midpoint as a third vertex
        // (src/lexinit.c read_edges, error 1131 when it is missing).
        if(!edge.midpoint.isEmpty() && !quadratic)
            issue(result,"midpoint_order","Edge "+edge.sourceLabel+" has a midpoint vertex, but only a "
                  "quadratic model lists edge midpoints (order is "+settings.order+")",edge.authorId,"midpoint");
        if(!edge.midpoint.isEmpty() && quadratic) {
            if(!vertexById.contains(edge.midpoint)) issue(result,"missing_reference","Edge "+edge.sourceLabel+
                " midpoint references missing vertex "+edge.midpoint,edge.authorId,"midpoint");
            else if(endpoints.contains(edge.midpoint)) issue(result,"midpoint_endpoint","Edge "+
                edge.sourceLabel+" midpoint vertex "+vertexById.value(edge.midpoint)->sourceLabel+
                " is also an edge endpoint; a midpoint belongs to its edge only",edge.authorId,"midpoint");
            if(midpointOwner.contains(edge.midpoint) && midpointOwner.value(edge.midpoint)!=edge.authorId)
                issue(result,"duplicate_midpoint","Edge "+edge.sourceLabel+" shares its midpoint vertex with "
                      "another edge",edge.authorId,"midpoint");
            midpointOwner.insert(edge.midpoint,edge.authorId);
        }
        // V08-03: a torus edge's crossing of the cell, or a group element.
        // read_edges() reads the `* + -` symbols only when torus_flag is set
        // and a `wrap` value only with a torus or symmetry group (error 1134).
        const QString edgeName="Edge "+edge.sourceLabel;
        if(!edge.wrap.isEmpty()) {
            if(!torusModel) issue(result,"wrap_without_torus",edgeName+" crosses a period, but the model is not a "
                "torus; wraps need torus or torus_filled (engine errors 1133/1134)",edge.authorId,"wrap");
            else if(edge.wrap.size()!=n) issue(result,"wrap_count",edgeName+" lists "+QString::number(edge.wrap.size())+
                " wrap entries; a "+QString::number(n)+"-dimensional torus reads one per axis",edge.authorId,"wrap");
            for(const int entry: edge.wrap) if(entry<-1 || entry>1) {
                issue(result,"wrap_value",edgeName+" wrap entry "+QString::number(entry)+" must be -1, 0 or +1 "
                      "(the - * + symbols)",edge.authorId,"wrap");
                break;
            }
            if(!edge.wrapCode.isEmpty()) issue(result,"wrap_conflict",edgeName+" has both torus wrap symbols and "
                "a wrap code; the engine reads one",edge.authorId,"wrap");
        }
        if(!edge.wrapCode.isEmpty()) {
            if(!torusModel && !group) issue(result,"wrap_without_torus",edgeName+" has wrap "+edge.wrapCode+
                ", but the model has no torus or symmetry group (engine error 1134)",edge.authorId,"wrap_code");
            checkExpression(edge.wrapCode,value,edge.authorId,"wrap_code",edgeName+" wrap");
            if(quadratic && edge.midpoint.isEmpty()) issue(result,"midpoint_wrap_code",edgeName+" is wrapped by a "
                "group element; a quadratic edge with a wrap code needs an explicit midpoint vertex",
                edge.authorId,"midpoint");
        }
        if(quadratic && edge.midpoint.isEmpty() && !edge.properties.boundary.isEmpty())
            issue(result,"midpoint_boundary","Edge "+edge.sourceLabel+" is on a boundary; a quadratic boundary "
                  "edge needs an explicit midpoint vertex with its boundary parameter",edge.authorId,"midpoint");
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
    // V08-03: in a periodic model two edges may join the same vertices by
    // different crossings; the same pair with the same crossing is one edge
    // twice.  A reversed edge crosses by the negated wrap.
    if(torusModel || group) {
        QHash<QString,const Edge *> seen;
        for(const auto &edge: edges) {
            QVector<int> wrap=edge.wrap;
            wrap.resize(n);
            AuthorId a=edge.tail,b=edge.head;
            if(b<a && edge.wrapCode.isEmpty()) { std::swap(a,b); for(auto &entry: wrap) entry=-entry; }
            QStringList key{a,b,edge.wrapCode};
            for(const int entry: wrap) key<<QString::number(entry);
            const auto text=key.join('|');
            if(const auto *other=seen.value(text,nullptr))
                issue(result,"duplicate_edge","Edge "+edge.sourceLabel+" joins the same vertices as edge "+
                      other->sourceLabel+" with the same crossing; give it a different wrap",edge.authorId,"wrap");
            else seen.insert(text,&edge);
        }
    }
    // V08-03: advisory cell check.  With plain-number coordinates and
    // periods, an edge's head displacement in period coordinates c plus its
    // wrap w should satisfy |c_i + w_i| <= 1/2: the wrap then picks the copy
    // of the head nearest the tail, as an edge crossing one cell face does.
    if(torusModel) if(const auto cell=numericPeriods()) {
        QVector<QVector<double>> columns(n,QVector<double>(n));
        for(int i=0;i<n;++i) for(int k=0;k<n;++k) columns[k][i]=(*cell)[i][k];
        auto point=[&](const AuthorId &id) -> std::optional<QVector<double>> {
            const auto *vertex=vertexById.value(id,nullptr);
            if(!vertex || !vertex->properties.boundary.isEmpty() || vertex->coordinates.size()!=n) return std::nullopt;
            QVector<double> x;
            for(const auto &text: vertex->coordinates) {
                const auto number=plainNumber(text);
                if(!number) return std::nullopt;
                x.append(*number);
            }
            return x;
        };
        for(const auto &edge: edges) {
            if(!edge.wrapCode.isEmpty() || (!edge.wrap.isEmpty() && edge.wrap.size()!=n)) continue;
            const auto a=point(edge.tail),b=point(edge.head);
            if(!a || !b) continue;
            QVector<double> delta(n);
            for(int k=0;k<n;++k) delta[k]=(*b)[k]-(*a)[k];
            const auto c=solve(columns,delta);
            if(!c) continue;
            for(int i=0;i<n;++i) {
                const double crossing=(*c)[i]+edge.wrap.value(i,0);
                if(std::fabs(crossing)>0.5+1e-9) {
                    result.append({Diagnostic::Warning,"wrap_cell","Edge "+edge.sourceLabel+" spans "+
                        QString::number(crossing,'g',6)+" of period "+QString::number(i+1)+" with wrap "+
                        wrapSymbol(edge.wrap.value(i,0))+"; a wrap of "+wrapSymbol(-int(std::lround((*c)[i])))+
                        " would join the nearest copy of its head",edge.authorId,"wrap"});
                    break;
                }
            }
        }
    }

    QHash<AuthorId,const Facet *> facetById;
    facetById.reserve(facets.size());
    for(const auto &facet: facets) {
        facetById.insert(facet.authorId,&facet);
        properties(facet.properties,facet.authorId,"Facet ",facet.sourceLabel);
        if(settings.order!="lagrange" && !facet.lagrangePoints.isEmpty())
            issue(result,"lagrange_facet_order","Facet "+facet.sourceLabel+
                  " has Lagrange points in a non-Lagrange model",facet.authorId,"lagrange_points");
        if(settings.order=="lagrange" && !stringModel && !simplexModel) {
            if(facet.boundary.size()!=3)
                issue(result,"lagrange_triangle","A Lagrange film facet needs exactly three edges",
                      facet.authorId,"boundary");
            if(!facet.lagrangePoints.isEmpty()) {
                const int wanted=(settings.lagrangeOrder+1)*(settings.lagrangeOrder+2)/2;
                if(facet.lagrangePoints.size()!=wanted)
                    issue(result,"lagrange_facet_count","Facet "+facet.sourceLabel+" needs "+
                          QString::number(wanted)+" lattice points",facet.authorId,"lagrange_points");
                for(const auto &point:facet.lagrangePoints)
                    if(!vertexById.contains(point)) issue(result,"missing_reference","Facet "+facet.sourceLabel+
                        " references a missing Lagrange point",facet.authorId,"lagrange_points");
            }
        }
        // V08-04: a simplex facet is an ordered list of surface_dimension + 1
        // distinct vertices.  The engine reads too few without an error and
        // accepts a repeated vertex (measured), so both are refused here.
        if(simplexModel || !facet.vertices.isEmpty()) {
            const QString facetName="Facet "+facet.sourceLabel;
            if(!simplexModel) {
                issue(result,"facet_vertices",facetName+" is a vertex list, which only a simplex model reads; a "+
                      settings.representation+" facet is an oriented edge loop",facet.authorId,"vertices");
                continue;
            }
            if(!facet.boundary.isEmpty())
                issue(result,"simplex_facet_edges",facetName+" lists edges; a simplex facet lists its vertices",
                      facet.authorId,"boundary");
            const int wanted=settings.surfaceDimension+1;
            if(facet.vertices.size()!=wanted)
                issue(result,"simplex_vertex_count",facetName+" lists "+QString::number(facet.vertices.size())+
                      " vertices; a "+QString::number(settings.surfaceDimension)+"-simplex has exactly "+
                      QString::number(wanted)+" (engine errors 1153/1155)",facet.authorId,"vertices");
            QSet<AuthorId> used;
            for(int k=0;k<facet.vertices.size();++k) {
                const auto &vertex=facet.vertices[k];
                if(!vertexById.contains(vertex)) issue(result,"missing_reference",facetName+
                    " vertex "+QString::number(k+1)+" references missing vertex "+vertex,facet.authorId,
                    "vertex:"+QString::number(k));
                else if(used.contains(vertex)) issue(result,"simplex_repeated_vertex",facetName+
                    " repeats vertex "+vertexById.value(vertex)->sourceLabel+"; a simplex's vertices are distinct",
                    facet.authorId,"vertex:"+QString::number(k));
                used.insert(vertex);
            }
            continue;
        }
        // A string model's facet is an area bounded by one or more edges and
        // need not close (src/lexinit.c errors 1158/1159 are soapfilm only).
        if(stringModel && facet.boundary.isEmpty()) issue(result,"invalid_incidence",
            "Facet "+facet.sourceLabel+" needs at least one oriented edge (engine error 1158)",
            facet.authorId,"boundary");
        if(!stringModel && facet.boundary.size()<3) issue(result,"invalid_incidence",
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
        // V08-03: a torus facet closes in the covering space only when its
        // edges' crossings cancel; otherwise its last edge ends at a copy of
        // its first vertex one or more periods away.
        if(torusModel && !stringModel && directed.size()==facet.boundary.size()) {
            QVector<int> net(n,0);
            bool coded=false;
            for(const auto &reference: facet.boundary) {
                const auto *edge=edgeById.value(reference.target);
                coded|=!edge->wrapCode.isEmpty();
                for(int k=0;k<n;++k) net[k]+=(reference.reversed?-1:1)*edge->wrap.value(k,0);
            }
            QStringList crossing;
            for(int k=0;k<n;++k) if(net[k]) crossing<<QString("%1%2 x period %3").arg(net[k]>0?"+":"").arg(net[k]).arg(k+1);
            if(!coded && !crossing.isEmpty()) issue(result,"facet_wrap","Facet "+facet.sourceLabel+"'s edge wraps "
                "do not cancel ("+crossing.join(", ")+"); the loop does not close in the cell",facet.authorId,"boundary");
        }
        if(!stringModel && directed.size()==facet.boundary.size() && directed.size()>=3)
            for(int n=0;n<directed.size();++n)
                if(directed[n].second!=directed[(n+1)%directed.size()].first) {
                    issue(result,"open_facet_loop","Facet "+facet.sourceLabel+
                        " is not a closed oriented edge loop at boundary position "+
                        QString::number(n+1),facet.authorId,"boundary");
                    break;
                }
    }

    for(const auto &body: bodies) {
        // V08-04: a simplex body is bounded by (N-1)-simplices, and it is
        // closed when every ridge (a facet with one vertex left out) is used
        // with both induced orientations equally often.  Removing vertex i
        // of an oriented facet induces the sign (-1)^i times the permutation
        // sign of the remaining vertices relative to ascending labels.
        if(simplexModel) {
            const QString bodyName="Body "+body.sourceLabel;
            if(settings.surfaceDimension!=n-1)
                issue(result,"simplex_body_dimension",bodyName+" needs hypersurface facets: surface_dimension "+
                      QString::number(settings.surfaceDimension)+" bounds no volume in R^"+QString::number(n)+
                      " (it must be "+QString::number(n-1)+")",body.authorId,"boundary");
            if(body.boundary.size()<settings.surfaceDimension+2)
                issue(result,"invalid_incidence",bodyName+" needs at least "+
                      QString::number(settings.surfaceDimension+2)+" oriented facets, as the boundary of one "
                      "simplex has",body.authorId,"boundary");
            QMap<QString,int> ridges;
            QSet<AuthorId> seen;
            bool complete=true;
            for(const auto &reference: body.boundary) {
                const auto *facet=facetById.value(reference.target,nullptr);
                if(!facet) {
                    issue(result,"missing_reference",bodyName+" references missing facet "+reference.target,
                          body.authorId,"boundary");
                    complete=false; continue;
                }
                if(seen.contains(reference.target)) issue(result,"duplicate_reference",bodyName+" repeats facet "+
                    facet->sourceLabel,body.authorId,"boundary");
                seen.insert(reference.target);
                QVector<QString> labels;
                for(const auto &vertex: facet->vertices) {
                    const auto *item=vertexById.value(vertex,nullptr);
                    labels<<(item?item->sourceLabel:vertex);
                }
                if(labels.size()!=settings.surfaceDimension+1) { complete=false; continue; }
                for(int i=0;i<labels.size();++i) {
                    auto ridge=labels; ridge.removeAt(i);
                    const int sign=(reference.reversed?-1:1)*(i%2?-1:1)*permutationSign(ridge);
                    std::sort(ridge.begin(),ridge.end(),labelLess);
                    ridges[QStringList(ridge.cbegin(),ridge.cend()).join(' ')]+=sign;
                }
            }
            if(complete)
                for(auto it=ridges.cbegin();it!=ridges.cend();++it) if(it.value()) {
                    issue(result,"invalid_body_orientation",bodyName+" uses ridge ("+it.key()+") "+
                          QString::number(qAbs(it.value()))+" more time(s) with one orientation than the other; "
                          "its facets do not close one consistently oriented hypersurface",body.authorId,"boundary");
                    break;
                }
            if(body.targetVolume && body.targetVolume->trimmed().isEmpty()) issue(result,
                "missing_expression",bodyName+" has an empty target volume",body.authorId,"target_volume");
            if(body.targetVolume) checkExpression(*body.targetVolume,value,body.authorId,"target_volume",
                                                  bodyName+" target volume");
            if(body.density) checkExpression(*body.density,value,body.authorId,"density",bodyName+" density");
            continue;
        }
        // 21d: the engine reads a soap film body of any number of facets; one
        // closed by constraint content lists fewer than four (fe/sphere.fe:
        // one).  Such a body is open, which is the open_body warning below.
        // The Author dock's Make body still asks for four (a closed surface).
        if(body.boundary.isEmpty()) issue(result,"invalid_incidence",
            "Body "+body.sourceLabel+" needs at least one oriented facet",body.authorId,"boundary");
        QHash<AuthorId,QVector<bool>> seen;
        QHash<AuthorId,QVector<QPair<AuthorId,AuthorId>>> edgeUses;
        QHash<AuthorId,int> edgeBalance;   // V08-03: forward minus backward uses
        bool missing=false;
        for(const auto &reference: body.boundary) {
            if(!facetById.contains(reference.target)) {
                issue(result,"missing_reference","Body "+body.sourceLabel+
                    " references missing facet "+reference.target,body.authorId,"boundary");
                missing=true; continue;
            }
            // V08-03: in a torus or symmetry-group quotient a body can lie on
            // both sides of one facet (fe/twointor.fe body 1 lists 9 and -9),
            // so a facet may appear twice with opposite orientations.
            const auto &uses=seen[reference.target];
            const bool bothSides=quotient && uses.size()==1 && uses[0]!=reference.reversed;
            if(!uses.isEmpty() && !bothSides) issue(result,"duplicate_reference",
                "Body "+body.sourceLabel+" repeats facet "+facetById.value(reference.target)->sourceLabel+
                (quotient?" with the same orientation":""),body.authorId,"boundary");
            seen[reference.target].append(reference.reversed);
            const auto facet=facetById.value(reference.target);
            for(const auto &edgeReference: facet->boundary) {
                if(!edgeById.contains(edgeReference.target)) { missing=true; continue; }
                const auto edge=edgeById.value(edgeReference.target);
                bool reversed=edgeReference.reversed != reference.reversed;
                edgeUses[edgeReference.target].append(reversed ? qMakePair(edge->head,edge->tail)
                                                               : qMakePair(edge->tail,edge->head));
                edgeBalance[edgeReference.target]+=reversed?-1:1;
            }
        }
        // V08-03: a quotient body is closed when every edge is used as often
        // forward as backward (a facet on both sides of the body adds a
        // cancelling pair); elsewhere each edge is used exactly twice.
        if(!missing && !stringModel && quotient)
            for(auto it=edgeBalance.cbegin();it!=edgeBalance.cend();++it) {
                if(it.value()==0) continue;
                issue(result,"invalid_body_orientation","Body "+body.sourceLabel+" uses edge "+
                      edgeById.value(it.key())->sourceLabel+" "+QString::number(qAbs(it.value()))+" more time(s) "+
                      (it.value()>0?"forward than backward":"backward than forward"),body.authorId,"boundary");
            }
        // A string body is a set of facet areas; its edges bound it once.
        // 21c: an edge used once is a rim of an open body.  The engine
        // accepts it and computes the volume from the listed facets only
        // (fe/mound.fe: the drop's open face lies on z = 0, where it adds
        // nothing), so it is a warning; an edge used twice the same way or
        // more than twice is still an orientation error.
        QStringList rims;
        if(!missing && !stringModel && !quotient)
            for(auto it=edgeUses.cbegin();it!=edgeUses.cend();++it) {
                const auto uses=it.value();
                if(uses.size()==1) { rims<<edgeById.value(it.key())->sourceLabel; continue; }
                if(uses.size()!=2 || uses[0].first!=uses[1].second ||
                        uses[0].second!=uses[1].first) {
                    issue(result,"invalid_body_orientation","Body "+body.sourceLabel+
                        " does not use edge "+edgeById.value(it.key())->sourceLabel+
                        " exactly twice in opposite directions",body.authorId,"boundary");
                }
            }
        // 21j: a rim edge on a constraint or boundary with a content
        // integrand is closed by that integral: the engine adds it to the
        // body's volume along the edge (src/calcforc.c calc_content(), fixed
        // edges included).  Only rims without one leave the body open.
        auto closedByContent=[&](const QString &label) -> QString {
            for(const auto &edge: edges) if(edge.sourceLabel==label) {
                for(const auto &id: edge.properties.constraints)
                    if(const auto *on=constraint(id); on && !on->integrands.content.isEmpty())
                        return "constraint "+on->sourceLabel;
                if(const auto *on=boundary(edge.properties.boundary); on && !on->integrands.content.isEmpty())
                    return "boundary "+on->sourceLabel;
                return {};
            }
            return {};
        };
        QStringList open,closers;
        for(const auto &rim: rims) {
            const auto by=closedByContent(rim);
            if(by.isEmpty()) open<<rim;
            else if(!closers.contains(by)) closers<<by;
        }
        if(!open.isEmpty()) {
            std::sort(open.begin(),open.end(),[](const QString &a,const QString &b) {
                return a.size()!=b.size()?a.size()<b.size():a<b; });
            result.append({Diagnostic::Warning,"open_body","Body "+body.sourceLabel+" is open: edge(s) "+
                open.join(", ")+" bound only one of its facets"+
                (closers.isEmpty()?QString():" (its other rims are closed by the content integral of "+
                 closers.join(", ")+")")+". The engine accepts it and computes the "
                "volume from these facets alone, so the open side must add nothing (the plane z = 0 "
                "for the default volume integral, as in fe/mound.fe) or be closed by constraint content integrals: "
                "put the rim edges on a constraint or boundary with a content integrand",
                body.authorId,"boundary"});
        }
        if(body.targetVolume && body.targetVolume->trimmed().isEmpty()) issue(result,
            "missing_expression","Body "+body.sourceLabel+" has an empty target volume",
            body.authorId,"target_volume");
        if(body.targetVolume) checkExpression(*body.targetVolume,value,body.authorId,"target_volume",
                                              "Body "+body.sourceLabel+" target volume");
        if(body.density) checkExpression(*body.density,value,body.authorId,"density",
                                         "Body "+body.sourceLabel+" density");
    }

    // ---- 21m: extra attribute declarations and values ----------------------
    // Header arrays use the same brace shape reader as extra attribute values.
    {
        QSet<QString> names;
        for(const auto &item: headerArrays) {
            const QString what="Header array "+item.name;
            const auto key=item.name.toLower();
            if(!identifier(item.name) || item.name.size()==1 || item.name.size()>31 ||
               !attributeNameClash(item.name).isEmpty() || declarationNames.contains(key) ||
               names.contains(key) || std::any_of(attributes.cbegin(),attributes.cend(),
                   [&](const ExtraAttribute &other) { return other.name.compare(item.name,Qt::CaseInsensitive)==0; }))
                issue(result,"header_array_name",what+": choose a new identifier of 2 to 31 characters",
                      item.authorId,"name");
            names.insert(key);
            if(item.type!="real" && item.type!="integer")
                issue(result,"header_array_type",what+": header arrays use real or integer",
                      item.authorId,"type");
            if(item.sizes.isEmpty() || item.sizes.size()>8 ||
               std::any_of(item.sizes.cbegin(),item.sizes.cend(),[](int n) { return n<0; }))
                issue(result,"header_array_sizes",what+": give 1 to 8 nonnegative dimensions",
                      item.authorId,"sizes");
            if(item.initializer.trimmed().isEmpty())
                issue(result,"header_array_initializer",what+": enter at least one value",
                      item.authorId,"initializer");
            else if(!item.sizes.isEmpty()) {
                const auto parsed=parseAttributeInitializer(item.initializer,item.sizes);
                if(!parsed.error.isEmpty())
                    issue(result,"header_array_initializer",what+": "+parsed.error,
                          item.authorId,"initializer");
            }
        }
    }
    // Measured on the CLI (src/lexinit.c DEFINE_, read_attribute_value()).
    // The name must be a new identifier: a datafile keyword, a math function,
    // an internal variable, a color, a predefined attribute or any declared
    // name is DATAFILE ERROR 1067; a command keyword draws warning 2328 and
    // the attribute cannot be read back (ERROR 3574); a single letter draws
    // warning 2329 (it is a one-letter command); a longer name than 31
    // characters is cut to 31 (ATTR_NAME_SIZE) and no longer reads back.
    {
        QSet<QString> attributeNames;
        for(const auto &item: attributes) {
            const QString what="Extra attribute "+item.name;
            const auto key=item.name.toLower();
            static const QStringList elementTypes={"vertex","edge","facet","body","facetedge"};
            if(!elementTypes.contains(item.element))
                issue(result,"attribute_element",what+" is declared for '"+item.element+"'; the element type is "
                      "vertex, edge, facet, body or facetedge (engine error 1065)",item.authorId,"element");
            if(!identifier(item.name))
                issue(result,"invalid_name",what+": the name is not an Evolver identifier (engine error 1067)",
                      item.authorId,"name");
            else if(item.name.size()>31)
                issue(result,"attribute_name_length",what+": the name is longer than 31 characters; the engine keeps "
                      "only the first 31 (ATTR_NAME_SIZE) and the full name does not read it back (ERROR 3573, "
                      "measured)",item.authorId,"name");
            else if(item.name.size()==1)
                issue(result,"attribute_single_letter",what+": a one-letter name is a single-letter command "
                      "(engine warning 2329); choose a longer name",item.authorId,"name");
            else if(const auto clash=attributeNameClash(item.name); !clash.isEmpty())
                issue(result,"reserved_name",what+": the name is "+clash,item.authorId,"name");
            else if(declarationNames.contains(key) || attributeNames.contains(key))
                issue(result,"duplicate_declaration",what+": the name is already declared; the reader needs a new "
                      "identifier, across every element type (DATAFILE ERROR 1067)",item.authorId,"name");
            attributeNames.insert(key);
            if(!attributeDatatypes().contains(item.type))
                issue(result,"attribute_type",what+": '"+item.type+"' is not a numeric datatype ("+
                      attributeDatatypes().join(", ")+(item.type=="string" || item.type=="procedure"?
                      "; the reader refuses it: DATAFILE ERROR 1068)":")"),item.authorId,"type");
            if(item.sizes.size()>8)
                issue(result,"attribute_dimensions",what+" has "+QString::number(item.sizes.size())+
                      " dimensions; the engine allows 8 (MAXARRAYDIMS, error 2566)",item.authorId,"sizes");
            for(const int size: item.sizes) if(size<0) {
                issue(result,"attribute_size",what+": a size is an integer of at least 0 (engine error 1069)",
                      item.authorId,"sizes");
                break;
            }
        }
    }
    auto extraValues=[&](const QVector<AttributeValue> &extras,const char *elementKind,const QString &label,
                         const AuthorId &owner) {
        if(extras.isEmpty()) return;
        const QString kind=QLatin1String(elementKind);
        const QString what=kind.left(1).toUpper()+kind.mid(1)+" "+label;
        QSet<AuthorId> seen;
        for(const auto &extra: extras) {
            const auto *item=attribute(extra.attribute);
            const QString field="extra:"+extra.attribute;
            if(!item) {
                issue(result,"missing_attribute",what+" gives a value to an extra attribute the document does not "
                      "declare",owner,field);
                continue;
            }
            const QString name=what+" "+item->name;
            if(item->element!=kind) {
                issue(result,"attribute_element",name+": "+item->name+" is a "+item->element+" attribute; the "+kind+
                      " reader misreads its name (measured: the value is ignored with a warning on an edge "
                      "line, or the line fails with DATAFILE ERROR 2511 on a vertex line)",owner,field);
                continue;
            }
            if(seen.contains(extra.attribute))
                issue(result,"attribute_twice",name+" is given twice on one line; the reader keeps the last",
                      owner,field);
            seen.insert(extra.attribute);
            // src/lexinit.c read_single_value() has no case for uint and
            // long_int: the reader skips the value with warning 2105 (measured).
            if(item->type=="uint" || item->type=="long_int") {
                issue(result,"attribute_value_type",name+": the datafile reader does not read "+item->type+
                      " values (it ignores them with warning 2105, measured); declare the attribute integer, or set "
                      "it with a command",owner,field);
                continue;
            }
            const auto parsed=parseAttributeInitializer(extra.value,item->sizes);
            if(!parsed.error.isEmpty()) { issue(result,"attribute_value",name+": "+parsed.error,owner,field); continue; }
            for(const auto &entry: parsed.entries)
                checkExpression(entry,value,owner,field,name+" value");
        }
    };
    for(const auto &item: vertices) extraValues(item.properties.extras,"vertex",item.sourceLabel,item.authorId);
    for(const auto &item: edges) extraValues(item.properties.extras,"edge",item.sourceLabel,item.authorId);
    for(const auto &item: facets) extraValues(item.properties.extras,"facet",item.sourceLabel,item.authorId);
    for(const auto &item: bodies) extraValues(item.extras,"body",item.sourceLabel,item.authorId);

    // ---- 21k: element values, measured on the CLI (src/lexinit.c) -----------
    // A color is one integer token or a color name (gettok(INTEGER_)): `1+2`
    // and `2.5` are refused by the reader (warning 2115 or an invalid
    // datafile).  A value on an element type whose reader does not take it
    // is ignored with warning 2105 (vertex) or 2110 (edge).
    static const QRegularExpression integer("^[-+]?[0-9]+$");
    auto colorValue=[&](const QString &text,const AuthorId &owner,const QString &field,const QString &what) {
        const auto t=text.trimmed();
        if(t.isEmpty()) { issue(result,"missing_value",what+" is empty",owner,field); return; }
        if(integer.match(t).hasMatch()) {
            const int number=t.toInt();
            if(number<-1 || number>15)
                result.append({Diagnostic::Warning,"color_range",what+" "+t+" is not one of the 16 colors "
                    "(0-15) or clear (-1); the engine stores the number as given",owner,field});
            return;
        }
        if(!Ex::findColor(t)) issue(result,"invalid_color",what+" '"+t+"' must be an integer or a color name; "
            "the reader takes one integer token (engine error 1136/1169-1171 or warning 2115)",owner,field);
    };
    auto integerValue=[&](const QString &text,const AuthorId &owner,const QString &field,const QString &what,
                          bool positive,const QString &engine) {
        const auto t=text.trimmed();
        const bool ok=integer.match(t).hasMatch() && (!positive || t.toLongLong()>0);
        if(!ok) issue(result,"invalid_integer",what+" '"+text+"' must be "+(positive?"a positive":"an")+
                      " integer ("+engine+")",owner,field);
    };
    auto elementValues=[&](const ElementProperties &p,const char *elementKind,const QString &label,const AuthorId &owner) {
        // Fixed is allowed on every element; absent values and flags need no
        // diagnostics. Reference and extra-attribute checks run separately.
        if(p.color.isEmpty() && p.frontColor.isEmpty() && p.backColor.isEmpty() &&
           p.density.isEmpty() && p.tag.isEmpty() && p.original.isEmpty() &&
           !p.efixed && !p.noRefine && !p.bare && !p.hitPartner && !p.noncontent &&
           !p.noDisplay && !p.axialPoint) return;
        const QString kind=QLatin1String(elementKind);
        const QString what=kind+" "+label;
        const bool edge=kind=="Edge",facet=kind=="Facet";
        const QString ignored=kind=="Vertex"?"2105":kind=="Edge"?"2110":"2115";
        auto refuse=[&](const QString &keyword,const QString &text) {
            if(text.isEmpty()) return false;
            issue(result,"value_not_read",what+": the datafile reader does not take "+keyword+" on a "+
                  kind.toLower()+" line; it ignores it with warning "+ignored,owner,keyword);
            return true;
        };
        if(!edge && !facet) { refuse("color",p.color); refuse("density",p.density); }
        if(!facet) { refuse("frontcolor",p.frontColor); refuse("backcolor",p.backColor); refuse("tag",p.tag); }
        if((edge || facet) && !p.color.isEmpty()) colorValue(p.color,owner,"color",what+" color");
        if(facet && !p.frontColor.isEmpty()) colorValue(p.frontColor,owner,"frontcolor",what+" frontcolor");
        if(facet && !p.backColor.isEmpty()) colorValue(p.backColor,owner,"backcolor",what+" backcolor");
        if((edge || facet) && !p.density.isEmpty()) {
            if(p.density.trimmed().isEmpty()) issue(result,"missing_value",what+" density is empty",owner,"density");
            checkExpression(p.density,value,owner,"density",what+" density");
        }
        if(facet && !p.tag.isEmpty()) integerValue(p.tag,owner,"tag",what+" tag",false,"engine error 1172");
        if(!p.original.isEmpty()) integerValue(p.original,owner,"original",what+" original",true,
            "the reader takes one integer token; a negative number is stored as a meaningless id, measured");
        // 21l: element flags.  Vertices take fixed, bare and hit_partner;
        // edges fixed/efixed, no_refine, bare and noncontent; facets fixed,
        // no_refine, noncontent and no_display (nodisplay).  Any other flag
        // is ignored by the reader with the element type's warning.
        const bool vertex=kind=="Vertex";
        auto refuseFlag=[&](const QString &keyword,bool on) {
            if(!on) return;
            issue(result,"flag_not_read",what+": the datafile reader does not take "+keyword+" on a "+
                  kind.toLower()+" line; it ignores it with warning "+ignored,owner,keyword);
        };
        refuseFlag("efixed",p.efixed && !edge);
        refuseFlag("no_refine",p.noRefine && vertex);
        refuseFlag("bare",p.bare && facet);
        refuseFlag("hit_partner",p.hitPartner && !vertex);
        refuseFlag("noncontent",p.noncontent && vertex);
        refuseFlag("no_display",p.noDisplay && !facet);
        refuseFlag("axial_point",p.axialPoint && !vertex);
        if(edge && p.efixed && !p.fixed) issue(result,"flag_spelling",what+" is spelled efixed but is not fixed",
                                               owner,"efixed");
    };
    for(const auto &item: vertices) elementValues(item.properties,"Vertex",item.sourceLabel,item.authorId);
    for(const auto &item: edges) elementValues(item.properties,"Edge",item.sourceLabel,item.authorId);
    for(const auto &item: facets) elementValues(item.properties,"Facet",item.sourceLabel,item.authorId);
    for(const auto &body: bodies) {
        const QString what="Body "+body.sourceLabel;
        if(!body.pressure.isEmpty()) {
            if(body.targetVolume) issue(result,"pressure_and_volume",what+" has both a target volume and a "
                "prescribed pressure; the engine refuses the datafile (error 1203: Body can't have fixed volume "
                "and fixed pressure)",body.authorId,"pressure");
            if(body.pressure.trimmed().isEmpty()) issue(result,"missing_value",what+" pressure is empty",
                                                        body.authorId,"pressure");
            checkExpression(body.pressure,value,body.authorId,"pressure",what+" pressure");
        }
        if(!body.volconst.isEmpty()) {
            if(body.volconst.trimmed().isEmpty()) issue(result,"missing_value",what+" volconst is empty",
                                                        body.authorId,"volconst");
            checkExpression(body.volconst,value,body.authorId,"volconst",what+" volconst");
        }
        if(!body.original.isEmpty()) integerValue(body.original,body.authorId,"original",what+" original",true,
            "the reader takes one integer token (engine error 2117)");
        // The orientation preview: a closed body whose facets enclose a
        // negative volume faces inward, and the engine loads it so (V14:
        // volume -1 against target 1, then the surface turns inside out).
        if(const auto volume=advisoryBodyVolume(body); volume && *volume<0)
            result.append({Diagnostic::Warning,"inward_body",what+" faces inward: its oriented facets enclose "
                "volume "+QString::number(*volume,'g',6)+" (coordinates evaluated with the declared parameter "
                "values). The engine would load it with that sign"+
                (body.targetVolume?QString(" and drive it toward target "+*body.targetVolume+
                                           " by turning the surface inside out"):QString())+
                ". Reverse body makes its normals point out",body.authorId,"boundary"});
    }
    return result;
}

Emission ModelDocument::emitCanonical() const
{
    Emission result;
    appendLine(result,authorId,"document","// Generated by Surface Evolver GUI authoring document v1");
    appendLine(result,authorId,"identity","// @author "+authorId);
    if(settings.spaceDimension!=3)
        appendParts(result,authorId,"setting",{{"space_dimension ",{}},
            {QString::number(settings.spaceDimension),"space_dimension"}});
    // V08-02: the representation precedes the order, because the header's
    // lagrange_order converts according to the representation already read.
    // V08-04: simplex_representation, then its surface_dimension.
    if(simplex()) {
        appendParts(result,authorId,"setting",{{"simplex_representation","representation"}});
        appendParts(result,authorId,"setting",{{"surface_dimension ",{}},
            {QString::number(settings.surfaceDimension),"surface_dimension"}});
    } else appendParts(result,authorId,"setting",{{settings.representation,"representation"}});
    if(settings.order=="lagrange")
        appendParts(result,authorId,"setting",{{"lagrange_order ",{}},
            {QString::number(settings.lagrangeOrder),"lagrange_order"}});
    else appendParts(result,authorId,"setting",{{settings.order,"order"}});
    for(const auto &[keyword,value]: std::initializer_list<std::pair<QString,QString>>{{"integral_order",settings.integralOrder},
                                      {"integral_order_1d",settings.integralOrder1D},
                                      {"integral_order_2d",settings.integralOrder2D}})
        if(!value.isEmpty()) appendParts(result,authorId,"setting",{{keyword+" ",{}},{value,keyword}});
    // V08-03: the quotient, then the period vectors one per line, each value
    // its own mapped field (period:i:j); space_dimension is already set.
    if(!settings.periodic.isEmpty()) appendParts(result,authorId,"setting",{{settings.periodic,"periodic"}});
    if(!settings.symmetryGroup.isEmpty())
        appendParts(result,authorId,"setting",{{"symmetry_group \"",{}},{settings.symmetryGroup,"symmetry_group"},
                                               {"\"",{}}});
    auto matrix=[&](const QString &keyword,const QString &field,const QVector<QVector<QString>> &rows) {
        if(rows.isEmpty()) return;
        appendLine(result,authorId,"setting",keyword);
        for(int i=0;i<rows.size();++i) {
            QVector<Part> parts;
            for(int j=0;j<rows[i].size();++j) {
                if(j) parts.append(Part{"  ",{}});
                parts.append(Part{listValue(rows[i][j]),field+":"+QString::number(i)+":"+QString::number(j)});
            }
            appendParts(result,authorId,keyword+":"+QString::number(i),parts);
        }
    };
    matrix("periods","period",settings.periods);
    matrix("display_periods","display_period",settings.displayPeriods);
    if(!settings.viewTransforms.isEmpty()) {
        appendParts(result,authorId,"setting",{{settings.viewTransformKind,"view_transform_kind"},
            {" "+QString::number(settings.viewTransforms.size()),"view_transform_count"}});
        for(int k=0;k<settings.viewTransforms.size();++k) {
            if(settings.viewSwapColors.value(k)) appendLine(result,authorId,"view_transform_color","swap_colors");
            else if(!settings.viewTransformColors.value(k).isEmpty())
                appendParts(result,authorId,"view_transform_color",{{"color ",{}},
                    {settings.viewTransformColors[k],"view_transform_color:"+QString::number(k)}});
            for(int i=0;i<settings.viewTransforms[k].size();++i) {
                QVector<Part> parts;
                for(int j=0;j<settings.viewTransforms[k][i].size();++j) {
                    if(j) parts.append(Part{"  ",{}});
                    parts.append(Part{listValue(settings.viewTransforms[k][i][j]),"view_transform:"+
                        QString::number(k)+":"+QString::number(i)+":"+QString::number(j)});
                }
                appendParts(result,authorId,"view_transform_row",parts);
            }
        }
    }
    // 21e: the two load switches, each its own header line.
    if(settings.keepMacros) appendLine(result,authorId,"setting","keep_macros");
    if(settings.keepOriginals) appendLine(result,authorId,"setting","keep_originals");
    for(int i=0;i<settings.loadLibraries.size();++i)
        appendParts(result,authorId,"setting",{{"load_library \"",{}},
            {settings.loadLibraries[i],"load_library:"+QString::number(i)},{"\"",{}}});
    // 21l: the symmetric content switch, its own header line.
    if(settings.symmetricContent) appendLine(result,authorId,"setting","symmetric_content");
    if(settings.everythingQuantities) appendLine(result,authorId,"setting","everything_quantities");
    // 21p: the default method names, each a quoted name on its own line; the
    // reader resolves them when the whole datafile is read.
    for(const auto &[keyword,value]: std::initializer_list<std::pair<QString,QString>>{
            {"length_method_name",settings.lengthMethodName},{"area_method_name",settings.areaMethodName},
            {"volume_method_name",settings.volumeMethodName}})
        if(!value.isEmpty()) appendParts(result,authorId,"setting",{{keyword+" \"",{}},{value,keyword},{"\"",{}}});
    // 21o: a scale that would be the only line after the parameters goes
    // here instead (a scale line directly after a parameter is its pscale).
    const auto &evolution=settings.evolution;
    auto scaleLine=[&] {
        QVector<Part> parts{{"scale ",{}},{evolution.scale,"scale"}};
        if(evolution.scaleFixed) parts<<Part{" ",{}}<<Part{"fixed","scale_fixed"};
        appendParts(result,authorId,"setting",parts);
    };
    const bool scaleFirst=scaleLeadsHeader();
    if(scaleFirst) scaleLine();
    result.source.append('\n');

    // 21n: warning controls come before every declaration, so a suppressed
    // warning is silent for the whole datafile.
    for(const auto &item: warningControls)
        appendParts(result,item.authorId,"declaration",{{item.suppress?"suppress_warning ":"unsuppress_warning ",{}},
            {QString::number(item.number),"number"},{"  // @author "+item.authorId,{}}});
    if(!warningControls.isEmpty()) result.source.append('\n');

    // 21m: extra attribute declarations come first, so every formula,
    // integrand and element line below may read them.
    QHash<AuthorId,QString> attributeNames;
    for(const auto &attribute: attributes) {
        attributeNames.insert(attribute.authorId,attribute.name);
        appendParts(result,attribute.authorId,"declaration",{{"define ",{}},{attribute.element,"element"},
            {" attribute ",{}},{attribute.name,"name"},{" ",{}},{attribute.type,"type"},
            {attributeSizesText(attribute.sizes),"sizes"},{"  // @author "+attribute.authorId,{}}});
    }
    if(!attributes.isEmpty()) result.source.append('\n');

    for(const auto &item: headerArrays)
        appendParts(result,item.authorId,"declaration",{{"define ",{}},{item.name,"name"},{" ",{}},
            {item.type,"type"},{attributeSizesText(item.sizes),"sizes"},{" = ",{}},
            {item.initializer,"initializer"},{"  // @author "+item.authorId,{}}});
    if(!headerArrays.isEmpty()) result.source.append('\n');

    for(const auto &parameter: parameters) {
        QVector<Part> parts{{(parameter.optimizing ? "optimizing_parameter " : "parameter ")+
                             parameter.name+" = ",{}},{parameter.value,"value"}};
        // 21e: a parameter whose values come from a file.
        if(!parameter.valueFile.isEmpty())
            parts={{(parameter.optimizing ? "optimizing_parameter " : "parameter ")+parameter.name+
                     " parameter_file \"",{}},{parameter.valueFile,"value_file"},{"\"",{}}};
        // 21n: pdelta and pscale only when given; empty is the engine default.
        if(!parameter.delta.isEmpty()) parts<<Part{" pdelta = ",{}}<<Part{parameter.delta,"delta"};
        if(!parameter.scale.isEmpty()) parts<<Part{" pscale = ",{}}<<Part{parameter.scale,"scale"};
        parts.append(Part{"  // @author "+parameter.authorId,{}});
        appendParts(result,parameter.authorId,"declaration",parts);
    }
    if(!parameters.isEmpty()) result.source.append('\n');
    // 21n: the tolerances, each its own header line after the parameters
    // their constant expressions may read (the header is read in order).
    if(!settings.constraintTolerance.isEmpty())
        appendParts(result,authorId,"setting",{{"constraint_tolerance ",{}},
            {settings.constraintTolerance,"constraint_tolerance"}});
    if(!settings.scaleLimit.isEmpty())
        appendParts(result,authorId,"setting",{{"scale_limit ",{}},{settings.scaleLimit,"scale_limit"}});
    if(!settings.gravityConstant.isEmpty())
        appendParts(result,authorId,"setting",{{"gravity_constant ",{}},
            {settings.gravityConstant,"gravity_constant"}});
    for(auto it=settings.legacyEnergies.cbegin();it!=settings.legacyEnergies.cend();++it) {
        const auto value=it.key()=="wulff"?"\""+it.value()+"\"":it.value();
        appendParts(result,authorId,"setting",{{it.key()+(value.isEmpty()?QString():" "),{}},
            {value,it.key()}});
    }
    for(auto it=settings.physicalSettings.cbegin();it!=settings.physicalSettings.cend();++it)
        appendParts(result,authorId,"setting",{{it.key()+(it.value().isEmpty()?QString():" "),{}},
            {it.value(),it.key()}});
    if(!settings.mobilityTensor.isEmpty()) {
        appendLine(result,authorId,"setting","mobility_tensor");
        for(const auto &row:settings.mobilityTensor) {
            QStringList cells;
            for(const auto &cell:row) cells.append(cell);
            appendLine(result,authorId,"setting",cells.join(" "));
        }
    }
    for(auto it=settings.identityMetadata.cbegin();it!=settings.identityMetadata.cend();++it)
        appendParts(result,authorId,"setting",{{it.key()+" ",{}},{it.value(),it.key()}});
    if(!settings.constraintTolerance.isEmpty() || !settings.scaleLimit.isEmpty()) result.source.append('\n');
    // 21o: the evolution settings, each its own header line after the
    // parameters their constant expressions may read; scale last, so it
    // never directly follows a parameter declaration while another line can
    // stand between.
    {
        bool any=false;
        auto flag=[&](bool on,const QString &keyword) {
            if(on) { appendParts(result,authorId,"setting",{{keyword,keyword}}); any=true; }
        };
        auto valued=[&](const QString &text,const QString &keyword) {
            if(text.isEmpty()) return;
            appendParts(result,authorId,"setting",{{keyword+" ",{}},{text,keyword}});
            any=true;
        };
        flag(evolution.autopop,"autopop");
        flag(evolution.autopopQuartic,"autopop_quartic");
        valued(evolution.autochop,"autochop");
        flag(evolution.areaNormalization,"area_normalization");
        flag(evolution.effectiveArea,"effective_area");
        flag(evolution.jiggle,"jiggle");
        flag(evolution.rungeKutta,"runge_kutta");
        valued(evolution.diffusion,"diffusion");
        if(!evolution.scale.isEmpty() && !scaleFirst) { scaleLine(); any=true; }
        if(any) result.source.append('\n');
    }
    // 21p: hessian_special_normal_vector, one cK line per coordinate, after
    // the parameters and attributes its expressions may read.
    if(!settings.hessianNormal.isEmpty()) {
        appendLine(result,authorId,"setting","hessian_special_normal_vector");
        for(int k=0;k<settings.hessianNormal.size();++k)
            appendParts(result,authorId,"hessian_normal:"+QString::number(k),
                {{"c"+QString::number(k+1)+": ",{}},{settings.hessianNormal[k],"hessian_normal_formula:"+QString::number(k)}});
        result.source.append('\n');
    }
    // 21u: the metric, view and display defaults, each its own header
    // line (a matrix one row per line), after the parameters their
    // expressions may read.  Each value is a field span.
    {
        const auto &mv=settings.metricView;
        const auto before=result.source.size();
        if(mv.kleinMetric) appendParts(result,authorId,"setting",{{"klein_metric","klein_metric"}});
        if(mv.metricKind=="conformal_metric")
            appendParts(result,authorId,"setting",{{"conformal_metric ",{}},{mv.conformalMetric,"conformal_metric"}});
        else if(mv.metricKind=="metric") matrix("metric","metric",mv.metric);
        matrix("view_matrix","view_matrix",mv.viewMatrix);
        auto row=[&](QVector<Part> &parts,const QVector<QString> &values,const QString &field,
                     const QString &separator) {
            for(int k=0;k<values.size();++k) {
                if(k) parts.append(Part{separator,{}});
                parts.append(Part{separator==" "?listValue(values[k]):values[k].trimmed(),field+QString::number(k)});
            }
        };
        if(!mv.displayOrigin.isEmpty()) {
            QVector<Part> parts{{"display_origin ",{}}};
            row(parts,mv.displayOrigin,"display_origin:"," ");
            appendParts(result,authorId,"setting",parts);
        }
        if(!mv.clipCoeff.isEmpty()) {
            QVector<Part> parts{{"clip_coeff = {",{}}};
            for(int i=0;i<mv.clipCoeff.size();++i) {
                parts.append(Part{i?",{":"{",{}});
                row(parts,mv.clipCoeff[i],"clip_coeff:"+QString::number(i)+":",",");
                parts.append(Part{"}",{}});
            }
            parts.append(Part{"}",{}});
            appendParts(result,authorId,"setting",parts);
        }
        if(!mv.sliceCoeff.isEmpty()) {
            QVector<Part> parts{{"slice_coeff = {",{}}};
            row(parts,mv.sliceCoeff,"slice_coeff:",",");
            parts.append(Part{"}",{}});
            appendParts(result,authorId,"setting",parts);
        }
        if(mv.interpBdryParam) appendParts(result,authorId,"setting",{{"interp_bdry_param","interp_bdry_param"}});
        if(!mv.zoomVertex.isEmpty())
            appendParts(result,authorId,"setting",{{"zoom_vertex ",{}},{mv.zoomVertex,"zoom_vertex"}});
        if(!mv.zoomRadius.isEmpty())
            appendParts(result,authorId,"setting",{{"zoom_radius ",{}},{mv.zoomRadius,"zoom_radius"}});
        if(result.source.size()!=before) result.source.append('\n');
    }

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
        QVector<Part> parts{{head,{}}};
        // 21j: content_rank is read with the flags, before the formula.
        if(!constraint.integrands.contentRank.trimmed().isEmpty())
            parts<<Part{" content_rank ",{}}<<Part{constraint.integrands.contentRank.trimmed(),"content_rank"};
        parts<<Part{" formula: ",{}}<<Part{constraint.formula,"formula"}<<Part{"  // @author "+constraint.authorId,{}};
        appendParts(result,constraint.authorId,"declaration",parts);
        appendIntegrands(result,constraint.authorId,constraint.integrands);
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
        if(boundary.partnerHitting) head += " partner_hitting";   // 21j
        QVector<Part> parts{{head,{}}};
        if(!boundary.integrands.contentRank.trimmed().isEmpty())
            parts<<Part{" content_rank ",{}}<<Part{boundary.integrands.contentRank.trimmed(),"content_rank"};
        parts<<Part{"  // @author "+boundary.authorId,{}};
        appendParts(result,boundary.authorId,"declaration",parts);
        for(int axis=0;axis<boundary.components.size();++axis)
            appendParts(result,boundary.authorId,"component:"+QString::number(axis),
                {{"  x"+QString::number(axis+1)+": ",{}},
                 {boundary.components[axis],"component_formula:"+QString::number(axis)}});
        appendIntegrands(result,boundary.authorId,boundary.integrands);
    }
    if(!boundaries.isEmpty()) result.source.append('\n');

    // V08-01: named method instances first (a quantity can only reference
    // an instance declared above it), then quantities.  An instance's flags
    // follow its method name on the head line; each integrand is its own
    // line, and each vector or form component is one `qK:` line with its own
    // mapped span, as doc/quants.htm writes them.
    QHash<AuthorId,QString> quantityWords;
    auto instanceParts=[&](const MethodInstance &item,const QString &prefix,QVector<Part> &parts) {
        parts.append(Part{" method ",{}});
        parts.append(Part{item.method,prefix+"method"});
        if(item.global) parts.append(Part{" global",{}});
        if(!item.modulus.isEmpty()) {
            parts.append(Part{" modulus ",{}}); parts.append(Part{item.modulus,prefix+"modulus"});
        }
        if(item.ignoreFixed) parts.append(Part{" ignore_fixed",{}});
        if(item.ignoreConstraints) parts.append(Part{" ignore_constraints",{}});
        if(!item.parameter1.isEmpty()) {
            parts.append(Part{" parameter_1 ",{}}); parts.append(Part{item.parameter1,prefix+"parameter_1"});
        }
        if(!item.kVectorOrder.isEmpty()) {
            parts.append(Part{" k_vector_order ",{}}); parts.append(Part{item.kVectorOrder,prefix+"k_vector_order"});
        }
        // 21p: the per-element modulus attribute, as dump writes it.
        if(!item.elementModulus.isEmpty()) {
            parts.append(Part{" element_modulus ",{}}); parts.append(Part{item.elementModulus,prefix+"element_modulus"});
        }
    };
    auto integrandLines=[&](const MethodInstance &item,const AuthorId &owner,const QString &prefix) {
        if(!item.scalarIntegrand.isEmpty())
            appendParts(result,owner,prefix+"scalar",{{"scalar_integrand: ",{}},
                                                       {item.scalarIntegrand,prefix+"scalar_formula"}});
        auto components=[&](const QString &keyword,const QString &kind,const QVector<QString> &values) {
            if(values.isEmpty()) return;
            appendLine(result,owner,prefix+kind+"_head",keyword+":");
            for(int c=0;c<values.size();++c)
                appendParts(result,owner,prefix+kind+":"+QString::number(c),
                    {{"q"+QString::number(c+1)+": ",{}},{values[c],prefix+kind+"_formula:"+QString::number(c)}});
        };
        components("vector_integrand","vector",item.vectorIntegrand);
        components("form_integrand","form",item.formIntegrand);
    };
    for(const auto &item: methodInstances) {
        quantityWords.insert(item.authorId,"method "+item.name);
        QVector<Part> parts{{"method_instance ",{}},{item.name,"name"}};
        instanceParts(item,QString(),parts);
        parts.append(Part{"  // @author "+item.authorId,{}});
        appendParts(result,item.authorId,"declaration",parts);
        integrandLines(item,item.authorId,QString());
    }
    if(!methodInstances.isEmpty()) result.source.append('\n');
    QHash<AuthorId,QString> instanceNames;
    for(const auto &item: methodInstances) instanceNames.insert(item.authorId,item.name);
    for(const auto &item: quantities) {
        quantityWords.insert(item.authorId,item.name);
        QVector<Part> parts{{"quantity ",{}},{item.name,"name"},{" ",{}},{item.role,"role"}};
        if(item.role=="fixed") { parts.append(Part{" = ",{}}); parts.append(Part{item.target,"target"}); }
        auto setting=[&](const QString &keyword,const QString &text) {
            if(text.isEmpty()) return;
            parts.append(Part{" "+keyword+" ",{}}); parts.append(Part{text,keyword});
        };
        setting("modulus",item.modulus);
        setting("tolerance",item.tolerance);
        setting("volconst",item.volconst);
        setting("lagrange_multiplier",item.lagrangeMultiplier);   // 21p
        // 21p: a compound quantity's function ends the head line; the reader
        // takes the rest of it as one expression.
        if(!item.function.isEmpty()) { parts.append(Part{" function ",{}}); parts.append(Part{item.function,"function"}); }
        // The first method shares the head line; each further method starts
        // its own line.  Integrand lines follow the method they belong to.
        for(int i=0;i<item.methods.size();++i) {
            const auto &use=item.methods[i];
            const QString prefix="method:"+QString::number(i)+":";
            QVector<Part> methodParts;
            if(use.inlineInstance) instanceParts(use.instance,prefix,methodParts);
            else {
                methodParts.append(Part{use.globalMethod?" global_method ":" method ",{}});
                methodParts.append(Part{instanceNames.value(use.reference,"<missing>"),prefix+"method"});
            }
            if(i==0) {
                parts.append(methodParts);
                parts.append(Part{"  // @author "+item.authorId,{}});
                appendParts(result,item.authorId,"declaration",parts);
            } else {
                methodParts.prepend(Part{" ",{}});
                appendParts(result,item.authorId,prefix+"line",methodParts);
            }
            if(use.inlineInstance) integrandLines(use.instance,item.authorId,prefix);
        }
        if(item.methods.isEmpty()) {
            parts.append(Part{"  // @author "+item.authorId,{}});
            appendParts(result,item.authorId,"declaration",parts);
        }
    }
    if(!quantities.isEmpty()) result.source.append('\n');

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
        parts.append(Part{propertyText(vertex.properties,constraintLabels,boundaryLabels,quantityWords,attributeNames),"properties"});
        parts.append(Part{"  // @author "+vertex.authorId,{}});
        appendParts(result,vertex.authorId,"geometry",parts);
    }
    // V08-02: a quadratic edge without an author midpoint gets a generated
    // midpoint vertex, owned by the edge, on the chord as linear_to_quad()
    // places it, with the edge's fixed flag and level-set constraints.
    const auto midpoints=quadraticMidpoints();
    QHash<AuthorId,QString> midpointLabels;
    for(const auto &midpoint: midpoints) {
        midpointLabels.insert(midpoint.edge,midpoint.label);
        if(!midpoint.generated) continue;
        const Edge *edge=nullptr;
        for(const auto &item: edges) if(item.authorId==midpoint.edge) edge=&item;
        ElementProperties inherited;
        if(edge) { inherited.fixed=edge->properties.fixed; inherited.constraints=edge->properties.constraints; }
        QVector<Part> parts{{midpoint.label,{}}};
        for(int axis=0;axis<midpoint.coordinates.size();++axis) {
            parts.append(Part{"  ",{}});
            parts.append(Part{midpoint.coordinates[axis],"midpoint_coordinate:"+QString::number(axis)});
        }
        parts.append(Part{propertyText(inherited,constraintLabels,boundaryLabels),{}});
        parts.append(Part{"  // midpoint of edge "+(edge?edge->sourceLabel:QString("?"))+" @author "+midpoint.edge,{}});
        appendParts(result,midpoint.edge,"midpoint",parts);
    }
    // 21s: one shared list per edge. The engine's Lagrange order is tail,
    // interior chord points, head; facet edge points refer to these labels.
    QHash<AuthorId,QVector<QString>> lagrangeEdges;
    QHash<AuthorId,const Edge *> lagrangeEdgeById;
    QHash<AuthorId,QVector<QString>> lagrangeInteriors;
    if(settings.order=="lagrange" && settings.lagrangeOrder>0) {
        int next=0;
        for(const auto &vertex:vertices) next=qMax(next,vertex.sourceLabel.toInt());
        QHash<AuthorId,const Vertex *> vertexById;
        for(const auto &vertex:vertices) vertexById.insert(vertex.authorId,&vertex);
        const int k=settings.lagrangeOrder;
        auto weighted=[&](const QVector<AuthorId> &corners,const QVector<int> &weights,int axis,bool parameter) {
            QStringList terms;
            for(int c=0;c<corners.size();++c) {
                if(!weights[c]) continue;
                const auto *v=vertexById.value(corners[c],nullptr);
                const auto coordinates=v?(parameter?v->coordinates:vertexPosition(*v)):QVector<QString>();
                const QString value=coordinates.value(axis,"0");
                terms << QString::number(weights[c])+"*("+value+")";
            }
            return "("+terms.join(" + ")+")/"+QString::number(k);
        };
        auto generated=[&](const AuthorId &owner,const QString &kind,const QVector<AuthorId> &corners,
                           const QVector<int> &weights,const ElementProperties &properties) {
            const QString label=QString::number(++next);
            QVector<Part> parts{{label,{}}};
            const bool parameter=!properties.boundary.isEmpty();
            const auto *onBoundary=parameter?this->boundary(properties.boundary):nullptr;
            const int count=onBoundary?onBoundary->parameterCount:settings.spaceDimension;
            for(int axis=0;axis<count;++axis)
                parts<<Part{"  ",{}}<<Part{weighted(corners,weights,axis,parameter),
                    kind+"_coordinate:"+QString::number(axis)};
            parts<<Part{propertyText(properties,constraintLabels,boundaryLabels),{}};
            parts<<Part{"  // "+kind+" @author "+owner,{}};
            appendParts(result,owner,kind,parts);
            return label;
        };
        for(const auto &edge:edges) {
            lagrangeEdgeById.insert(edge.authorId,&edge);
            QVector<QString> labels{vertexLabels.value(edge.tail,"<missing>")};
            ElementProperties inherited;
            inherited.fixed=edge.properties.fixed; inherited.constraints=edge.properties.constraints;
            inherited.boundary=edge.properties.boundary;
            for(int i=1;i<k;++i) {
                if(edge.lagrangePoints.size()==k-1)
                    labels.append(vertexLabels.value(edge.lagrangePoints[i-1],"<missing>"));
                else labels.append(generated(edge.authorId,"lagrange_edge_point",{edge.tail,edge.head},
                                             {k-i,i},inherited));
            }
            labels.append(vertexLabels.value(edge.head,"<missing>"));
            lagrangeEdges.insert(edge.authorId,labels);
        }
        if(settings.representation=="soapfilm") for(const auto &facet:facets) {
            if(!facet.lagrangePoints.isEmpty()) continue;
            if(facet.boundary.size()!=3) continue;
            QVector<AuthorId> corners;
            for(const auto &ref:facet.boundary) {
                const auto *edge=lagrangeEdgeById.value(ref.target,nullptr);
                if(!edge) { corners.clear(); break; }
                corners.append(ref.reversed?edge->head:edge->tail);
            }
            if(corners.size()!=3) continue;
            // Generate only strictly interior points; boundary lattice
            // points reuse the edge vertices emitted above.
            ElementProperties inherited;
            inherited.fixed=facet.properties.fixed; inherited.constraints=facet.properties.constraints;
            inherited.boundary=facet.properties.boundary;
            for(int i2=1;i2<k;++i2)
                for(int i1=1;i1<k-i2;++i1)
                    lagrangeInteriors[facet.authorId].append(generated(facet.authorId,
                        "lagrange_facet_point",corners,{k-i1-i2,i1,i2},inherited));
        }
        // The facet list below needs the labels of interior points in the
        // same lattice walk. They are the last generated labels, per facet.
    }
    result.source.append('\n');
    // V08-04: a simplex model has no edges section; the engine derives them.
    if(!simplex() || !edges.isEmpty()) appendLine(result,authorId,"section","edges");
    // V08-03: a torus edge's wrap symbols immediately follow its vertices,
    // one per axis (`*` for no crossing), and each is a mapped field; a wrap
    // code is `wrap VALUE` in the same place.
    for(const auto &edge: edges) {
        QStringList edgePoints;
        if(settings.order=="lagrange")
            for(const auto &label:lagrangeEdges.value(edge.authorId)) edgePoints<<label;
        const QString head=settings.order=="lagrange"?edge.sourceLabel+"  "+edgePoints.join("  "):
            edge.sourceLabel+"  "+vertexLabels.value(edge.tail,"<missing>")+"  "+
            vertexLabels.value(edge.head,"<missing>")+
            (midpointLabels.contains(edge.authorId)?"  "+midpointLabels.value(edge.authorId):QString());
        QVector<Part> parts{{head,{}}};
        if(!edge.wrapCode.isEmpty()) {
            parts.append(Part{"  wrap ",{}});
            parts.append(Part{listValue(edge.wrapCode),"wrap_code"});
        } else if(torus()) {
            parts.append(Part{"  ",{}});
            for(int axis=0;axis<settings.spaceDimension;++axis) {
                if(axis) parts.append(Part{" ",{}});
                parts.append(Part{wrapSymbol(edge.wrap.value(axis,0)),"wrap:"+QString::number(axis)});
            }
        }
        parts.append(Part{propertyText(edge.properties,constraintLabels,boundaryLabels,quantityWords,attributeNames),{}});
        parts.append(Part{"  // @author "+edge.authorId,{}});
        appendParts(result,edge.authorId,"geometry",parts);
    }
    result.source.append('\n');
    // A string model's faces are areas bounded by edges; its bodies are sets
    // of faces (fe/slidestr.fe).  Empty sections are omitted for strings.
    if(settings.representation!="string" || !facets.isEmpty()) {
        appendLine(result,authorId,"section","faces");
        for(const auto &facet: facets) {
            // V08-04: a simplex facet lists its vertices in order, each a
            // mapped field (vertex:k); the order is its orientation.
            if(!facet.vertices.isEmpty()) {
                QVector<Part> parts{{facet.sourceLabel,{}}};
                for(int k=0;k<facet.vertices.size();++k) {
                    parts.append(Part{"  ",{}});
                    parts.append(Part{vertexLabels.value(facet.vertices[k],"<missing>"),"vertex:"+QString::number(k)});
                }
                parts.append(Part{propertyText(facet.properties,constraintLabels,boundaryLabels,quantityWords,attributeNames),{}});
                parts.append(Part{"  // @author "+facet.authorId,{}});
                appendParts(result,facet.authorId,"geometry",parts);
                continue;
            }
            QStringList references;
            for(const auto &reference: facet.boundary)
                references << (reference.reversed?"-":"")+
                    edgeLabels.value(reference.target,"<missing>");
            QString line=facet.sourceLabel+"  "+references.join("  ");
            if(settings.order=="lagrange" && settings.representation=="soapfilm") {
                QStringList points;
                if(!facet.lagrangePoints.isEmpty()) {
                    for(const auto &id:facet.lagrangePoints) points<<vertexLabels.value(id,"<missing>");
                } else if(facet.boundary.size()==3) {
                    QVector<AuthorId> corners;
                    for(const auto &ref:facet.boundary) {
                        const auto *edge=lagrangeEdgeById.value(ref.target,nullptr);
                        if(edge) corners.append(ref.reversed?edge->head:edge->tail);
                    }
                    const int k=settings.lagrangeOrder;
                    int interior=0;
                    auto side=[&](const AuthorId &from,const AuthorId &to,int step) {
                        for(const auto &ref:facet.boundary) {
                            const auto *edge=lagrangeEdgeById.value(ref.target,nullptr);
                            if(!edge) continue;
                            if(edge->tail==from && edge->head==to)
                                return lagrangeEdges.value(edge->authorId).value(step,"<missing>");
                            if(edge->tail==to && edge->head==from)
                                return lagrangeEdges.value(edge->authorId).value(k-step,"<missing>");
                        }
                        return QString("<missing>");
                    };
                    if(corners.size()==3) for(int i2=0;i2<=k;++i2) for(int i1=0;i1<=k-i2;++i1) {
                        const int i0=k-i1-i2;
                        if(i2==0) points<<side(corners[0],corners[1],i1);
                        else if(i0==0) points<<side(corners[1],corners[2],i2);
                        else if(i1==0) points<<side(corners[2],corners[0],i0);
                        else points<<lagrangeInteriors.value(facet.authorId).value(interior++,"<missing>");
                    }
                }
                line+="  vertices  "+points.join("  ");
            }
            appendLine(result,facet.authorId,"geometry",line+
                propertyText(facet.properties,constraintLabels,boundaryLabels,quantityWords,attributeNames)+
                "  // @author "+facet.authorId);
        }
        result.source.append('\n');
    }
    if(settings.representation=="soapfilm" || !bodies.isEmpty()) {
        appendLine(result,authorId,"section","bodies");
        for(const auto &body: bodies) {
            QStringList references;
            for(const auto &reference: body.boundary)
                references << (reference.reversed?"-":"")+
                    facetLabels.value(reference.target,"<missing>");
            QString line=body.sourceLabel+"  "+references.join("  ");
            if(body.targetVolume) line += "  volume "+*body.targetVolume;
            // 21k: pressure, volconst and original after the volume.
            if(!body.pressure.isEmpty()) line += "  pressure "+body.pressure.trimmed();
            if(!body.volconst.isEmpty()) line += "  volconst "+body.volconst.trimmed();
            if(body.density) line += "  density "+*body.density;
            if(!body.original.isEmpty()) line += "  original "+body.original;
            for(const auto &extra: body.extras)   // 21m
                line += "  "+attributeNames.value(extra.attribute,"<missing>")+" "+extra.value.trimmed();
            appendLine(result,body.authorId,"geometry",line+"  // @author "+body.authorId);
        }
    }
    result.source.append("\nread\n");
    // 21t1: the startup display mode is a command, so it opens the read
    // section; a program the Program dock appends runs after it.
    if(!settings.torusDisplay.isEmpty())
        appendParts(result,authorId,"startup_display",{{settings.torusDisplay,"torus_display"}});
    return result;
}

QJsonObject ModelDocument::toJson() const
{
    QJsonArray parameterArray,constraintArray,vertexArray,edgeArray,facetArray,bodyArray;
    for(const auto &item: parameters) {
        QJsonObject object{{"author_id",item.authorId},
            {"name",item.name},{"value",item.value},{"optimizing",item.optimizing},
            {"delta",item.delta},{"scale",item.scale}};
        // 21e, additive: optional field; format_version stays 1.
        if(!item.valueFile.isEmpty()) object.insert("value_file",item.valueFile);
        parameterArray.append(object);
    }
    for(const auto &item: constraints) {
        QJsonObject object{{"author_id",item.authorId},
            {"source_label",item.sourceLabel},{"formula",item.formula},{"convex",item.convex},
            {"nonnegative",item.nonnegative},{"nonpositive",item.nonpositive},{"nonwall",item.nonwall}};
        if(item.global) object.insert("global",true);
        integrandsJson(object,item.integrands);
        constraintArray.append(object);
    }
    QJsonArray boundaryArray;
    for(const auto &item: boundaries) {
        QJsonObject object{{"author_id",item.authorId},
            {"source_label",item.sourceLabel},{"parameter_count",item.parameterCount},
            {"components",stringsJson(item.components)},{"convex",item.convex},{"nonwall",item.nonwall}};
        integrandsJson(object,item.integrands);
        if(item.partnerHitting) object.insert("partner_hitting",true);
        boundaryArray.append(object);
    }
    QJsonObject declarationObject{{"parameters",parameterArray},{"constraints",constraintArray}};
    // 21m, additive: format_version stays 1.
    if(!attributes.isEmpty()) {
        QJsonArray attributeArray;
        for(const auto &item: attributes) {
            QJsonArray sizes;
            for(const int size: item.sizes) sizes.append(size);
            attributeArray.append(QJsonObject{{"author_id",item.authorId},{"element",item.element},
                                              {"name",item.name},{"type",item.type},{"sizes",sizes}});
        }
        declarationObject.insert("attributes",attributeArray);
    }
    if(!headerArrays.isEmpty()) {
        QJsonArray array;
        for(const auto &item: headerArrays) {
            QJsonArray sizes;
            for(const int size:item.sizes) sizes.append(size);
            array.append(QJsonObject{{"author_id",item.authorId},{"name",item.name},{"type",item.type},
                                     {"sizes",sizes},{"initializer",item.initializer}});
        }
        declarationObject.insert("header_arrays",array);
    }
    if(!boundaries.isEmpty()) declarationObject.insert("boundaries",boundaryArray);
    // 21n, additive: format_version stays 1.
    if(!warningControls.isEmpty()) {
        QJsonArray warningArray;
        for(const auto &item: warningControls)
            warningArray.append(QJsonObject{{"author_id",item.authorId},{"suppress",item.suppress},
                                            {"number",item.number}});
        declarationObject.insert("warning_controls",warningArray);
    }
    // V08-01, additive: format_version stays 1.
    if(!methodInstances.isEmpty()) {
        QJsonArray instanceArray;
        for(const auto &item: methodInstances) instanceArray.append(instanceJson(item));
        declarationObject.insert("method_instances",instanceArray);
    }
    if(!quantities.isEmpty()) {
        QJsonArray quantityArray;
        for(const auto &item: quantities) {
            QJsonArray methodArray;
            for(const auto &use: item.methods) {
                QJsonObject method;
                if(use.inlineInstance) method.insert("inline",instanceJson(use.instance));
                else method.insert("reference",use.reference);
                if(use.globalMethod) method.insert("global_method",true);
                methodArray.append(method);
            }
            QJsonObject object{{"author_id",item.authorId},{"name",item.name},{"role",item.role},
                               {"methods",methodArray}};
            if(!item.target.isEmpty()) object.insert("target",item.target);
            if(!item.modulus.isEmpty()) object.insert("modulus",item.modulus);
            if(!item.tolerance.isEmpty()) object.insert("tolerance",item.tolerance);
            if(!item.volconst.isEmpty()) object.insert("volconst",item.volconst);
            // 21p, additive: format_version stays 1.
            if(!item.lagrangeMultiplier.isEmpty()) object.insert("lagrange_multiplier",item.lagrangeMultiplier);
            if(!item.function.isEmpty()) object.insert("function",item.function);
            quantityArray.append(object);
        }
        declarationObject.insert("quantities",quantityArray);
    }
    for(const auto &item: vertices) vertexArray.append(QJsonObject{{"author_id",item.authorId},
        {"source_label",item.sourceLabel},{"coordinates",stringsJson(item.coordinates)},
        {"properties",propertiesJson(item.properties)}});
    for(const auto &item: edges) {
        QJsonObject object{{"author_id",item.authorId},
            {"source_label",item.sourceLabel},{"tail",item.tail},{"head",item.head},
            {"properties",propertiesJson(item.properties)}};
        if(!item.midpoint.isEmpty()) object.insert("midpoint",item.midpoint);   // V08-02, additive
        if(!item.lagrangePoints.isEmpty()) object.insert("lagrange_points",stringsJson(item.lagrangePoints));
        if(!item.wrap.isEmpty()) {                                               // V08-03, additive
            QJsonArray wrap;
            for(const int entry: item.wrap) wrap.append(entry);
            object.insert("wrap",wrap);
        }
        if(!item.wrapCode.isEmpty()) object.insert("wrap_code",item.wrapCode);
        edgeArray.append(object);
    }
    for(const auto &item: facets) {
        QJsonObject object{{"author_id",item.authorId},
            {"source_label",item.sourceLabel},{"boundary",refsJson(item.boundary)},
            {"properties",propertiesJson(item.properties)}};
        if(!item.vertices.isEmpty()) object.insert("vertices",stringsJson(item.vertices));   // V08-04, additive
        if(!item.lagrangePoints.isEmpty()) object.insert("lagrange_points",stringsJson(item.lagrangePoints));
        facetArray.append(object);
    }
    for(const auto &item: bodies) {
        QJsonObject object{{"author_id",item.authorId},{"source_label",item.sourceLabel},
                           {"boundary",refsJson(item.boundary)}};
        if(item.targetVolume) object.insert("target_volume",*item.targetVolume);
        if(item.density) object.insert("density",*item.density);
        // 21k, additive: optional fields; format_version stays 1.
        if(!item.pressure.isEmpty()) object.insert("pressure",item.pressure);
        if(!item.volconst.isEmpty()) object.insert("volconst",item.volconst);
        if(!item.original.isEmpty()) object.insert("original",item.original);
        if(!item.extras.isEmpty()) object.insert("extras",extrasJson(item.extras));   // 21m, additive
        bodyArray.append(object);
    }
    QJsonObject settingsObject{{"representation",settings.representation},
                               {"order",settings.order},
                               {"space_dimension",settings.spaceDimension}};
    // V08-02, additive: optional fields; format_version stays 1.
    if(settings.lagrangeOrder!=0) settingsObject.insert("lagrange_order",settings.lagrangeOrder);
    if(!settings.integralOrder.isEmpty()) settingsObject.insert("integral_order",settings.integralOrder);
    if(!settings.integralOrder1D.isEmpty()) settingsObject.insert("integral_order_1d",settings.integralOrder1D);
    if(!settings.integralOrder2D.isEmpty()) settingsObject.insert("integral_order_2d",settings.integralOrder2D);
    // V08-03, additive: optional fields; format_version stays 1.
    if(!settings.periodic.isEmpty()) settingsObject.insert("periodic",settings.periodic);
    if(!settings.periods.isEmpty()) settingsObject.insert("periods",matrixJson(settings.periods));
    if(!settings.displayPeriods.isEmpty()) settingsObject.insert("display_periods",matrixJson(settings.displayPeriods));
    if(!settings.symmetryGroup.isEmpty()) settingsObject.insert("symmetry_group",settings.symmetryGroup);
    if(!settings.torusDisplay.isEmpty()) settingsObject.insert("torus_display",settings.torusDisplay);   // 21t1
    if(!settings.viewTransforms.isEmpty()) {
        settingsObject.insert("view_transform_kind",settings.viewTransformKind);
        QJsonArray transforms,swaps,colors;
        for(const auto &matrix:settings.viewTransforms) transforms.append(matrixJson(matrix));
        for(bool swap:settings.viewSwapColors) swaps.append(swap);
        for(const auto &color:settings.viewTransformColors) colors.append(color);
        settingsObject.insert("view_transforms",transforms);
        settingsObject.insert("view_swap_colors",swaps);
        settingsObject.insert("view_transform_colors",colors);
    }
    // V08-04, additive: optional field; format_version stays 1.
    if(settings.surfaceDimension!=2) settingsObject.insert("surface_dimension",settings.surfaceDimension);
    // 21e, additive: optional fields; format_version stays 1.
    if(settings.keepMacros) settingsObject.insert("keep_macros",true);
    if(settings.keepOriginals) settingsObject.insert("keep_originals",true);
    if(settings.symmetricContent) settingsObject.insert("symmetric_content",true);
    if(settings.everythingQuantities) settingsObject.insert("everything_quantities",true);
    // 21n, additive: optional fields; format_version stays 1.
    if(!settings.constraintTolerance.isEmpty()) settingsObject.insert("constraint_tolerance",settings.constraintTolerance);
    if(!settings.scaleLimit.isEmpty()) settingsObject.insert("scale_limit",settings.scaleLimit);
    if(!settings.gravityConstant.isEmpty()) settingsObject.insert("gravity_constant",settings.gravityConstant);
    if(!settings.legacyEnergies.isEmpty()) {
        QJsonObject energies;
        for(auto it=settings.legacyEnergies.cbegin();it!=settings.legacyEnergies.cend();++it)
            energies.insert(it.key(),it.value());
        settingsObject.insert("legacy_energies",energies);
    }
    if(!settings.physicalSettings.isEmpty()) {
        QJsonObject physical;
        for(auto it=settings.physicalSettings.cbegin();it!=settings.physicalSettings.cend();++it)
            physical.insert(it.key(),it.value());
        settingsObject.insert("physical_settings",physical);
    }
    if(!settings.mobilityTensor.isEmpty()) {
        QJsonArray rows;
        for(const auto &row:settings.mobilityTensor) {
            QJsonArray cells; for(const auto &cell:row) cells.append(cell);
            rows.append(cells);
        }
        settingsObject.insert("mobility_tensor",rows);
    }
    if(!settings.identityMetadata.isEmpty()) {
        QJsonObject metadata;
        for(auto it=settings.identityMetadata.cbegin();it!=settings.identityMetadata.cend();++it)
            metadata.insert(it.key(),it.value());
        settingsObject.insert("identity_metadata",metadata);
    }
    // 21o, additive: an `evolution` object with the settings that are set.
    {
        const auto &e=settings.evolution;
        QJsonObject evolution;
        for(const auto &[key,on]: std::initializer_list<std::pair<const char *,bool>>{
                {"autopop",e.autopop},{"autopop_quartic",e.autopopQuartic},{"area_normalization",e.areaNormalization},
                {"effective_area",e.effectiveArea},{"jiggle",e.jiggle},{"runge_kutta",e.rungeKutta},
                {"scale_fixed",e.scaleFixed}})
            if(on) evolution.insert(key,true);
        if(!e.autochop.isEmpty()) evolution.insert("autochop",e.autochop);
        if(!e.diffusion.isEmpty()) evolution.insert("diffusion",e.diffusion);
        if(!e.scale.isEmpty()) evolution.insert("scale",e.scale);
        if(!evolution.isEmpty()) settingsObject.insert("evolution",evolution);
    }
    // 21p, additive: the default method names and the special normal.
    if(!settings.lengthMethodName.isEmpty()) settingsObject.insert("length_method_name",settings.lengthMethodName);
    if(!settings.areaMethodName.isEmpty()) settingsObject.insert("area_method_name",settings.areaMethodName);
    if(!settings.volumeMethodName.isEmpty()) settingsObject.insert("volume_method_name",settings.volumeMethodName);
    if(!settings.hessianNormal.isEmpty())
        settingsObject.insert("hessian_special_normal_vector",QJsonArray::fromStringList(settings.hessianNormal));
    if(!settings.loadLibraries.isEmpty())
        settingsObject.insert("load_libraries",QJsonArray::fromStringList(settings.loadLibraries));
    // 21u, additive: a `metric_view` object with the values that are set.
    {
        const auto &mv=settings.metricView;
        QJsonObject object;
        if(!mv.metricKind.isEmpty()) object.insert("metric_kind",mv.metricKind);
        if(!mv.metric.isEmpty()) object.insert("metric",matrixJson(mv.metric));
        if(!mv.conformalMetric.isEmpty()) object.insert("conformal_metric",mv.conformalMetric);
        if(mv.kleinMetric) object.insert("klein_metric",true);
        if(!mv.viewMatrix.isEmpty()) object.insert("view_matrix",matrixJson(mv.viewMatrix));
        if(!mv.displayOrigin.isEmpty()) object.insert("display_origin",QJsonArray::fromStringList(mv.displayOrigin));
        if(!mv.clipCoeff.isEmpty()) object.insert("clip_coeff",matrixJson(mv.clipCoeff));
        if(!mv.sliceCoeff.isEmpty()) object.insert("slice_coeff",QJsonArray::fromStringList(mv.sliceCoeff));
        if(mv.interpBdryParam) object.insert("interp_bdry_param",true);
        if(!mv.zoomVertex.isEmpty()) object.insert("zoom_vertex",mv.zoomVertex);
        if(!mv.zoomRadius.isEmpty()) object.insert("zoom_radius",mv.zoomRadius);
        if(!object.isEmpty()) settingsObject.insert("metric_view",object);
    }
    return {{"format_version",FormatVersion},{"author_id",authorId},
        {"settings",settingsObject},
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
    document.settings.lagrangeOrder=settings.value("lagrange_order").toInt();
    document.settings.integralOrder=settings.value("integral_order").toString();
    document.settings.integralOrder1D=settings.value("integral_order_1d").toString();
    document.settings.integralOrder2D=settings.value("integral_order_2d").toString();
    document.settings.periodic=settings.value("periodic").toString();
    document.settings.periods=readMatrix(settings.value("periods"));
    document.settings.displayPeriods=readMatrix(settings.value("display_periods"));
    document.settings.symmetryGroup=settings.value("symmetry_group").toString();
    document.settings.torusDisplay=settings.value("torus_display").toString();
    document.settings.viewTransformKind=settings.value("view_transform_kind").toString();
    for(const auto &matrix:settings.value("view_transforms").toArray())
        document.settings.viewTransforms.append(readMatrix(matrix));
    for(const auto &swap:settings.value("view_swap_colors").toArray())
        document.settings.viewSwapColors.append(swap.toBool());
    for(const auto &color:settings.value("view_transform_colors").toArray())
        document.settings.viewTransformColors.append(color.toString());
    document.settings.surfaceDimension=settings.value("surface_dimension").toInt(2);
    document.settings.keepMacros=settings.value("keep_macros").toBool();
    document.settings.keepOriginals=settings.value("keep_originals").toBool();
    document.settings.symmetricContent=settings.value("symmetric_content").toBool();
    document.settings.everythingQuantities=settings.value("everything_quantities").toBool();
    document.settings.constraintTolerance=settings.value("constraint_tolerance").toString();
    document.settings.scaleLimit=settings.value("scale_limit").toString();
    document.settings.gravityConstant=settings.value("gravity_constant").toString();
    const auto energies=settings.value("legacy_energies").toObject();
    for(auto it=energies.begin();it!=energies.end();++it)
        document.settings.legacyEnergies.insert(it.key(),it.value().toString());
    const auto physical=settings.value("physical_settings").toObject();
    for(auto it=physical.begin();it!=physical.end();++it)
        document.settings.physicalSettings.insert(it.key(),it.value().toString());
    for(const auto &row:settings.value("mobility_tensor").toArray()) {
        QVector<QString> cells;
        for(const auto &cell:row.toArray()) cells.append(cell.toString());
        document.settings.mobilityTensor.append(cells);
    }
    const auto metadata=settings.value("identity_metadata").toObject();
    for(auto it=metadata.begin();it!=metadata.end();++it)
        document.settings.identityMetadata.insert(it.key(),it.value().toString());
    {
        const auto evolution=settings.value("evolution").toObject();
        auto &e=document.settings.evolution;
        e.autopop=evolution.value("autopop").toBool();
        e.autopopQuartic=evolution.value("autopop_quartic").toBool();
        e.areaNormalization=evolution.value("area_normalization").toBool();
        e.effectiveArea=evolution.value("effective_area").toBool();
        e.jiggle=evolution.value("jiggle").toBool();
        e.rungeKutta=evolution.value("runge_kutta").toBool();
        e.scaleFixed=evolution.value("scale_fixed").toBool();
        e.autochop=evolution.value("autochop").toString();
        e.diffusion=evolution.value("diffusion").toString();
        e.scale=evolution.value("scale").toString();
    }
    document.settings.lengthMethodName=settings.value("length_method_name").toString();
    document.settings.areaMethodName=settings.value("area_method_name").toString();
    document.settings.volumeMethodName=settings.value("volume_method_name").toString();
    {   // 21u
        const auto object=settings.value("metric_view").toObject();
        auto &mv=document.settings.metricView;
        auto strings=[](const QJsonValue &v) {
            QVector<QString> out; for(const auto &item:v.toArray()) out.append(item.toString()); return out;
        };
        mv.metricKind=object.value("metric_kind").toString();
        mv.metric=readMatrix(object.value("metric"));
        mv.conformalMetric=object.value("conformal_metric").toString();
        mv.kleinMetric=object.value("klein_metric").toBool();
        mv.viewMatrix=readMatrix(object.value("view_matrix"));
        mv.displayOrigin=strings(object.value("display_origin"));
        mv.clipCoeff=readMatrix(object.value("clip_coeff"));
        mv.sliceCoeff=strings(object.value("slice_coeff"));
        mv.interpBdryParam=object.value("interp_bdry_param").toBool();
        mv.zoomVertex=object.value("zoom_vertex").toString();
        mv.zoomRadius=object.value("zoom_radius").toString();
    }
    for(const auto &entry: settings.value("hessian_special_normal_vector").toArray())
        document.settings.hessianNormal.append(entry.toString());
    for(const auto &entry: settings.value("load_libraries").toArray())
        document.settings.loadLibraries.append(entry.toString());
    const auto declarations=root.value("declarations").toObject();
    for(const auto &entry: declarations.value("warning_controls").toArray()) {
        const auto item=entry.toObject();
        document.warningControls.append({item.value("author_id").toString(),item.value("suppress").toBool(true),
                                         item.value("number").toInt()});
    }
    for(const auto &entry: declarations.value("attributes").toArray()) {
        const auto item=entry.toObject(); ExtraAttribute attribute;
        attribute.authorId=item.value("author_id").toString();
        attribute.element=item.value("element").toString();
        attribute.name=item.value("name").toString();
        attribute.type=item.value("type").toString();
        for(const auto &size: item.value("sizes").toArray()) attribute.sizes.append(size.toInt());
        document.attributes.append(attribute);
    }
    for(const auto &entry: declarations.value("header_arrays").toArray()) {
        const auto item=entry.toObject(); HeaderArray array;
        array.authorId=item.value("author_id").toString();
        array.name=item.value("name").toString(); array.type=item.value("type").toString();
        array.initializer=item.value("initializer").toString();
        for(const auto &size:item.value("sizes").toArray()) array.sizes.append(size.toInt());
        document.headerArrays.append(array);
    }
    for(const auto &entry: declarations.value("parameters").toArray()) {
        const auto item=entry.toObject();
        document.parameters.append({item.value("author_id").toString(),item.value("name").toString(),
            item.value("value").toString(),item.value("optimizing").toBool(),
            item.value("delta").toString(),item.value("scale").toString(),
            item.value("value_file").toString()});
    }
    for(const auto &entry: declarations.value("constraints").toArray()) {
        const auto item=entry.toObject();
        document.constraints.append({item.value("author_id").toString(),
            item.value("source_label").toString(),item.value("formula").toString(),
            item.value("convex").toBool(),item.value("nonnegative").toBool(),
            item.value("nonpositive").toBool(),item.value("nonwall").toBool(),
            item.value("global").toBool(),readIntegrands(item)});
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
        boundary.integrands=readIntegrands(item);
        boundary.partnerHitting=item.value("partner_hitting").toBool();
        document.boundaries.append(boundary);
    }
    for(const auto &entry: declarations.value("method_instances").toArray())
        document.methodInstances.append(readInstance(entry.toObject()));
    for(const auto &entry: declarations.value("quantities").toArray()) {
        const auto item=entry.toObject(); Quantity quantity;
        quantity.authorId=item.value("author_id").toString();
        quantity.name=item.value("name").toString();
        quantity.role=item.value("role").toString();
        quantity.target=item.value("target").toString();
        quantity.modulus=item.value("modulus").toString();
        quantity.tolerance=item.value("tolerance").toString();
        quantity.volconst=item.value("volconst").toString();
        quantity.lagrangeMultiplier=item.value("lagrange_multiplier").toString();
        quantity.function=item.value("function").toString();
        for(const auto &methodEntry: item.value("methods").toArray()) {
            const auto method=methodEntry.toObject(); QuantityMethod use;
            use.inlineInstance=method.contains("inline");
            if(use.inlineInstance) use.instance=readInstance(method.value("inline").toObject());
            else use.reference=method.value("reference").toString();
            use.globalMethod=method.value("global_method").toBool();
            quantity.methods.append(use);
        }
        document.quantities.append(quantity);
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
        QVector<int> wrap;
        for(const auto &value: item.value("wrap").toArray()) wrap.append(value.toInt());
        document.edges.append({item.value("author_id").toString(),
            item.value("source_label").toString(),item.value("tail").toString(),
            item.value("head").toString(),readProperties(item.value("properties")),
            item.value("midpoint").toString(),wrap,item.value("wrap_code").toString()});
        for(const auto &point:item.value("lagrange_points").toArray())
            document.edges.last().lagrangePoints.append(point.toString());
    }
    for(const auto &entry: geometry.value("facets").toArray()) {
        const auto item=entry.toObject();
        QVector<AuthorId> facetVertices;
        for(const auto &vertex: item.value("vertices").toArray()) facetVertices.append(vertex.toString());
        document.facets.append({item.value("author_id").toString(),
            item.value("source_label").toString(),readRefs(item.value("boundary")),
            readProperties(item.value("properties")),facetVertices});
        for(const auto &point:item.value("lagrange_points").toArray())
            document.facets.last().lagrangePoints.append(point.toString());
    }
    for(const auto &entry: geometry.value("bodies").toArray()) {
        const auto item=entry.toObject(); Body body;
        body.authorId=item.value("author_id").toString();
        body.sourceLabel=item.value("source_label").toString();
        body.boundary=readRefs(item.value("boundary"));
        if(item.contains("target_volume")) body.targetVolume=item.value("target_volume").toString();
        if(item.contains("density")) body.density=item.value("density").toString();
        body.pressure=item.value("pressure").toString();
        body.volconst=item.value("volconst").toString();
        body.original=item.value("original").toString();
        body.extras=readExtras(item.value("extras"));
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

const Quantity *ModelDocument::quantity(const AuthorId &id) const
{
    for(const auto &item: quantities) if(item.authorId==id) return &item;
    return nullptr;
}

const MethodInstance *ModelDocument::methodInstance(const AuthorId &id) const
{
    for(const auto &item: methodInstances) if(item.authorId==id) return &item;
    return nullptr;
}

QString ModelDocument::quantityTargetName(const AuthorId &id) const
{
    if(const auto *item=quantity(id)) return item->name;
    if(const auto *item=methodInstance(id)) return "method "+item->name;
    return {};
}

namespace {

QString roleSentence(const Quantity &item)
{
    if(item.role=="energy") return "energy: modulus x value is added to the total energy";
    if(item.role=="fixed") return "fixed: held at "+item.target+" by a Lagrange multiplier";
    if(item.role=="conserved") return "conserved: its gradient is projected out of the motion; no target";
    if(item.role=="info_only") return "info_only: computed and reported, no effect on the motion";
    return "unknown role "+item.role;
}

} // namespace

QString ModelDocument::instanceDomain(const MethodInstance &item) const
{
    const auto *info=findMethod(item.method);
    if(!info) return "method '"+item.method+"' is not compiled";
    return "sum over "+QString(item.global?"every ":"assigned ")+info->element+" ("+info->name+
           "): "+info->integrandSummary(settings.spaceDimension)+
           (info->orientable()?"; orientable: a reversed element subtracts":"");
}

QString ModelDocument::quantityDomain(const Quantity &item) const
{
    QStringList methods;
    for(const auto &use: item.methods) {
        if(use.inlineInstance) methods<<instanceDomain(use.instance);
        else if(const auto *named=methodInstance(use.reference))
            methods<<named->name+": "+instanceDomain(*named)+(use.globalMethod?" (global_method)":"");
        else methods<<"missing method instance";
    }
    // 21p: a compound quantity is its function of global values.
    if(!item.function.isEmpty() && methods.isEmpty())
        return roleSentence(item)+"; compound: function "+item.function+" of method instance and quantity values";
    return roleSentence(item)+(methods.isEmpty()?QString("; no method"):"; "+methods.join("; "));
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

int ModelDocument::integrandComponents() const
{
    // src/cnstrnt.c: the string model's vertex integrals need compcount 1,
    // the soap film's edge integrals SDIM; src/lexinit.c read_edges() and
    // src/simplex.c use C(SDIM, k-1) for a k-dimensional simplex model.
    const int n=settings.spaceDimension;
    if(settings.representation=="string") return 1;
    if(!simplex()) return n;
    const int k=settings.surfaceDimension-1;
    long long value=1;
    for(int i=1;i<=k;++i) value=value*(n-k+i)/i;
    return int(value);
}

QString ModelDocument::integrandDomain(const DeclarationIntegrands &integrands) const
{
    const int n=settings.spaceDimension,wanted=integrandComponents();
    const bool string=settings.representation=="string";
    QString where=string?QString("evaluated at each vertex on it (one component, e1 / c1)"):
                  QString("a vector field of %1 components over x1..x%2, integrated along each edge on "
                          "it").arg(wanted).arg(n);
    QStringList parts;
    if(!integrands.energy.isEmpty()) parts<<"energy: "+where+", added to the total energy";
    if(!integrands.content.isEmpty()) parts<<"content: "+where+", added to the volume of each body whose facets "
        "contain those edges (the edge's and facet's orientations give the sign)";
    if(parts.isEmpty()) parts<<"no integrands; an energy or content integrand is "+where;
    if(!integrands.contentRank.trimmed().isEmpty()) parts<<"content_rank "+integrands.contentRank.trimmed()+
        " decides which content counts where two constraints with content meet";
    return parts.join("; ");
}

const DeclarationIntegrands *ModelDocument::integrands(const AuthorId &id) const
{
    if(const auto *item=constraint(id)) return &item->integrands;
    if(const auto *item=boundary(id)) return &item->integrands;
    return nullptr;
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

QVector<EmittedMidpoint> ModelDocument::quadraticMidpoints() const
{
    QVector<EmittedMidpoint> result;
    if(settings.order!="quadratic") return result;
    QHash<AuthorId,const Vertex *> vertexById;
    int next=0;
    for(const auto &vertex: vertices) {
        vertexById.insert(vertex.authorId,&vertex);
        bool ok=false; const int label=vertex.sourceLabel.toInt(&ok);
        if(ok) next=qMax(next,label);
    }
    // A value is one whitespace-separated datafile item; a sum is
    // parenthesized so the vertex line cannot split it.
    auto item=[](const QString &text) {
        static const QRegularExpression plain("^[A-Za-z0-9_.]+$");
        return plain.match(text.trimmed()).hasMatch()?text.trimmed():"("+text.trimmed()+")";
    };
    for(const auto &edge: edges) {
        EmittedMidpoint midpoint; midpoint.edge=edge.authorId;
        if(!edge.midpoint.isEmpty()) {
            midpoint.vertex=edge.midpoint;
            if(const auto *vertex=vertexById.value(edge.midpoint,nullptr)) {
                midpoint.label=vertex->sourceLabel; midpoint.coordinates=vertexPosition(*vertex);
            }
            result.append(midpoint);
            continue;
        }
        midpoint.generated=true;
        midpoint.label=QString::number(++next);
        const auto *tail=vertexById.value(edge.tail,nullptr),*head=vertexById.value(edge.head,nullptr);
        const auto a=tail?vertexPosition(*tail):QVector<QString>(),b=head?vertexPosition(*head):QVector<QString>();
        // V08-03: a torus edge's midpoint lies halfway to the wrapped head,
        // x = (t + wrap(h))/2 as read_edges() adjusts it.
        for(int axis=0;axis<qMin(a.size(),b.size());++axis) {
            QString head=item(b[axis]);
            for(int i=0;torus() && i<edge.wrap.size();++i) {
                if(!edge.wrap[i]) continue;
                const QString period=settings.periods.isEmpty()?QString(i==axis?"1":"0")
                                                               :settings.periods.value(i).value(axis);
                if(period.trimmed()!="0") head+=(edge.wrap[i]>0?" + ":" - ")+item(period);
            }
            midpoint.coordinates.append("("+item(a[axis])+" + "+head+")/2");
        }
        result.append(midpoint);
    }
    return result;
}

QString ModelDocument::settingsDomain() const
{
    const int n=settings.spaceDimension;
    const bool film=settings.representation=="soapfilm";
    QString text=film?"Soap film: 2-dimensional facets bounded by closed edge loops in R^"+QString::number(n):
        settings.representation=="string"?"String: 1-dimensional edges in R^"+QString::number(n)+
            "; facets are optional areas bounded by edges":
        simplex()?"Simplex: "+QString::number(settings.surfaceDimension)+"-dimensional simplex facets in R^"+
            QString::number(n)+", each an ordered list of "+QString::number(settings.surfaceDimension+1)+
            " vertices whose permutation sign is its orientation; the engine derives the edges"+
            (settings.surfaceDimension==n-1?QString("; bodies are bounded by these hypersurface facets"):
                                            QString("; no body volume (facets are not hypersurfaces)")):
        "Representation "+settings.representation;
    if(simplex()) text+="; linear";
    else if(settings.order=="linear") text+="; linear: 2 points per edge"+QString(film?", 3 per facet":"");
    else if(settings.order=="quadratic") {
        int generated=0;
        for(const auto &edge: edges) generated+=edge.midpoint.isEmpty();
        text+="; quadratic: 3 points per edge (tail, head, midpoint)"+QString(film?", 6 per facet":"")+
              "; "+QString::number(edges.size()-generated)+" author midpoint(s), "+QString::number(generated)+
              " generated on the chord";
    } else if(settings.order=="lagrange") {
        const int k=settings.lagrangeOrder;
        text+="; Lagrange order "+QString::number(k)+": "+QString::number(k+1)+" points per edge"+
              (film?", "+QString::number((k+1)*(k+2)/2)+" per facet":QString());
    }
    QStringList orders;
    if(!settings.integralOrder.isEmpty()) orders<<"integral_order "+settings.integralOrder;
    if(!settings.integralOrder1D.isEmpty()) orders<<"integral_order_1d "+settings.integralOrder1D;
    if(!settings.integralOrder2D.isEmpty()) orders<<"integral_order_2d "+settings.integralOrder2D;
    text+="; integration: "+(orders.isEmpty()?QString("engine default"):orders.join(", "));
    if(torus() || !settings.symmetryGroup.isEmpty()) text+="; "+periodicDomain();
    return text;
}

QString ModelDocument::dimensionDomain() const
{
    const int n=settings.spaceDimension;
    QStringList axes;
    for(int axis=0;axis<n;++axis) axes<<"x"+QString::number(axis+1);
    QString text="R^"+QString::number(n)+": every vertex has "+QString::number(n)+" exact coordinates ("+
        axes.join(", ")+")";
    if(simplex()) text+="; facets are "+QString::number(settings.surfaceDimension)+"-simplices of "+
        QString::number(settings.surfaceDimension+1)+" vertices";
    else text+="; "+settings.representation+" facets are "+QString(settings.representation=="string"?"areas":
        "2-dimensional")+" and edges 1-dimensional";
    if(n>3) text+="; a 3D view shows a projection, and the table holds every coordinate";
    return text;
}

QString ModelDocument::simplexVertexText(const Facet &facet) const
{
    QStringList labels;
    for(const auto &id: facet.vertices) {
        QString label="?";
        for(const auto &vertex: vertices) if(vertex.authorId==id) label=vertex.sourceLabel;
        labels<<label;
    }
    return labels.join(' ');
}

int ModelDocument::simplexPermutationSign(const Facet &facet) const
{
    return permutationSign(simplexVertexText(facet).split(' ',Qt::SkipEmptyParts).toVector());
}

QString ModelDocument::simplexOrientationText(const Facet &facet) const
{
    const int sign=simplexPermutationSign(facet);
    auto sorted=simplexVertexText(facet).split(' ',Qt::SkipEmptyParts);
    std::sort(sorted.begin(),sorted.end(),labelLess);
    if(sign==0) return "no orientation (a vertex repeats)";
    return QString(sign>0?"+ even":"- odd")+" permutation of ("+sorted.join(' ')+")";
}

std::optional<double> ModelDocument::simplexContent(const Facet &facet) const
{
    const int n=settings.spaceDimension;
    if(!simplex() || settings.surfaceDimension!=n-1 || facet.vertices.size()!=n) return std::nullopt;
    QVector<QVector<double>> rows;
    for(const auto &id: facet.vertices) {
        const Vertex *vertex=nullptr;
        for(const auto &item: vertices) if(item.authorId==id) vertex=&item;
        if(!vertex || !vertex->properties.boundary.isEmpty() || vertex->coordinates.size()!=n) return std::nullopt;
        QVector<double> row;
        for(const auto &text: vertex->coordinates) {
            const auto number=plainNumber(text);
            if(!number) return std::nullopt;
            row<<*number;
        }
        rows<<row;
    }
    double factorial=1;
    for(int k=2;k<=n;++k) factorial*=k;
    return determinant(rows)/factorial;
}

std::optional<double> ModelDocument::bodyContent(const Body &body) const
{
    double total=0;
    for(const auto &reference: body.boundary) {
        const Facet *facet=nullptr;
        for(const auto &item: facets) if(item.authorId==reference.target) facet=&item;
        const auto content=facet?simplexContent(*facet):std::nullopt;
        if(!content) return std::nullopt;
        total+=(reference.reversed?-1:1)**content;
    }
    return body.boundary.isEmpty()?std::nullopt:std::optional<double>(total);
}

std::optional<QVector<QVector<double>>> ModelDocument::numericPeriods() const
{
    const int n=settings.spaceDimension;
    QVector<QVector<double>> result(n,QVector<double>(n,0.0));
    if(settings.periods.isEmpty()) {
        for(int i=0;i<n;++i) result[i][i]=1.0;
        return result;
    }
    if(settings.periods.size()!=n) return std::nullopt;
    for(int i=0;i<n;++i) {
        if(settings.periods[i].size()!=n) return std::nullopt;
        for(int j=0;j<n;++j) {
            const auto number=plainNumber(settings.periods[i][j]);
            if(!number) return std::nullopt;
            result[i][j]=*number;
        }
    }
    return result;
}

QString ModelDocument::edgeWrapText(const Edge &edge) const
{
    if(!edge.wrapCode.isEmpty()) return "wrap "+edge.wrapCode+" (group element code)";
    if(!torus()) return edge.wrap.isEmpty()?QString("no wrap"):"wrap on a non-periodic model";
    QStringList symbols,crossings;
    for(int axis=0;axis<settings.spaceDimension;++axis) {
        const int value=edge.wrap.value(axis,0);
        symbols<<wrapSymbol(value);
        if(value) crossings<<QString(value>0?"+":"-")+"period "+QString::number(axis+1);
    }
    return symbols.join(' ')+(crossings.isEmpty()?QString(" - inside the cell"):
                              " - head is the copy at "+crossings.join(", "));
}

QString ModelDocument::periodicDomain() const
{
    const int n=settings.spaceDimension;
    if(!torus() && settings.symmetryGroup.isEmpty()) return "Not periodic: no torus and no symmetry group";
    QStringList parts;
    if(torus()) {
        QString cell;
        if(settings.periods.isEmpty()) cell="the unit cell (no periods listed; the engine uses the identity)";
        else {
            QStringList vectors;
            for(int i=0;i<settings.periods.size();++i)
                vectors<<"a"+QString::number(i+1)+" = ("+settings.periods[i].toList().join(", ")+")";
            cell="the cell spanned by "+vectors.join(", ");
        }
        int crossing=0;
        for(const auto &edge: edges) {
            bool any=!edge.wrapCode.isEmpty();
            for(const int value: edge.wrap) any|=value!=0;
            crossing+=any;
        }
        parts<<QString(settings.periodic=="torus_filled"?"Torus, filled (bodies fill the cell)":"Torus")+
               ": R^"+QString::number(n)+" modulo "+cell+"; "+QString::number(crossing)+" of "+
               QString::number(edges.size())+" edge(s) cross a cell face";
    }
    if(!settings.symmetryGroup.isEmpty()) {
        const auto *group=findSymmetryGroup(settings.symmetryGroup);
        QString text="Symmetry group "+settings.symmetryGroup+": "+(group?group->summary:QString("not registered"));
        if(group) for(const auto &needed: group->parameters) {
            QString value;
            for(const auto &item: parameters) if(item.name.compare(needed.name,Qt::CaseInsensitive)==0) value=item.value;
            text+="; "+needed.name+" = "+(value.isEmpty()?(needed.engineDefault.isEmpty()?QString("undeclared (required)"):
                                                          needed.engineDefault+" (engine default)"):value);
        }
        parts<<text;
    }
    if(!settings.displayPeriods.isEmpty()) parts<<"display_periods set";
    parts<<(settings.torusDisplay.isEmpty()?QString("display starts in the engine default mode"):
            "display starts in "+settings.torusDisplay+" mode (first read-section command)");
    return parts.join("; ");
}

// ---- 21k advisory values and orientation --------------------------------------

namespace {

static double ellipticKValue(double m) { if(!std::isfinite(m)||!(m<1)) return NAN; double a=1,b=std::sqrt(1-m); for(int i=0;i<40&&std::fabs(a-b)>1e-16*a;++i){const double t=(a+b)/2;b=std::sqrt(a*b);a=t;} return M_PI/(2*a); }
static double ellipticEValue(double m) { if(m==1) return 1; if(!std::isfinite(m)||!(m<1)) return NAN; double a=1,b=std::sqrt(1-m),c=1,sum=m/2,p=0.5; for(int i=0;i<40&&std::fabs(c)>1e-16;++i){const double t=(a+b)/2;c=(a-b)/2;b=std::sqrt(a*b);a=t;p*=2;sum+=p*c*c;} return ellipticKValue(m)*(1-sum); }

std::optional<double> evaluateTree(const Ex::Expr &e,const QHash<QString,QString> &parameters,int depth)
{
    using Ex::Kind;
    if(depth>32) return std::nullopt;
    auto child=[&](int k) { return evaluateTree(e.children[k],parameters,depth+1); };
    switch(e.kind) {
    case Kind::Number: {
        if(e.numberClass!="integer" && e.numberClass!="real") return std::nullopt;
        bool ok=false;
        auto text=e.text; text.replace('d','e').replace('D','e');
        const double v=QLocale::c().toDouble(text,&ok);
        return ok?std::optional<double>(v):std::nullopt;
    }
    case Kind::Constant: {
        const auto name=e.text.toLower();
        if(name=="pi") return 3.14159265358979323846;
        if(name=="e") return 2.71828182845904523536;
        return std::nullopt;
    }
    case Kind::Symbol: {
        const auto it=parameters.constFind(e.text.toLower());
        if(it==parameters.cend()) return std::nullopt;
        const auto parsed=Ex::parse(it.value());
        return parsed.expr?evaluateTree(*parsed.expr,parameters,depth+1):std::nullopt;
    }
    case Kind::Unary: {
        if(e.children.size()!=1) return std::nullopt;
        const auto a=child(0);
        if(!a) return std::nullopt;
        if(e.text=="-") return -*a;
        if(e.text=="+") return *a;
        return std::nullopt;
    }
    case Kind::Binary: {
        if(e.children.size()!=2) return std::nullopt;
        const auto a=child(0),b=child(1);
        if(!a || !b) return std::nullopt;
        if(e.text=="+") return *a+*b;
        if(e.text=="-") return *a-*b;
        if(e.text=="*") return *a**b;
        if(e.text=="/") return *b==0?std::nullopt:std::optional<double>(*a / *b);
        if(e.text=="^" || e.text=="**") return std::pow(*a,*b);
        if(e.text=="<" && std::isfinite(*a) && std::isfinite(*b)) return *a<*b?1.0:0.0;
        return std::nullopt;
    }
    case Kind::Conditional: {
        // Walk the chosen branch lazily, without spending the recursion
        // budget on a flat right-nested sector table. Parameter recursion
        // and expression operands retain the existing guard above.
        const Ex::Expr *node=&e;
        while(node->kind==Kind::Conditional) {
            if(node->children.size()!=3) return std::nullopt;
            const auto test=evaluateTree(node->children[0],parameters,depth+1);
            if(!test || !std::isfinite(*test)) return std::nullopt;
            node=&node->children[*test!=0?1:2];
        }
        return evaluateTree(*node,parameters,depth+1);
    }
    case Kind::Call: {
        QVector<double> args;
        for(int k=0;k<e.children.size();++k) {
            const auto v=child(k);
            if(!v) return std::nullopt;
            args<<*v;
        }
        const auto f=e.text.toLower();
        if(args.size()==1) {
            const double x=args[0];
            static const QHash<QString,double(*)(double)> unary={
                {"abs",[](double v) { return std::fabs(v); }},{"sqr",[](double v) { return v*v; }},
                {"sqrt",[](double v) { return std::sqrt(v); }},{"sin",[](double v) { return std::sin(v); }},
                {"cos",[](double v) { return std::cos(v); }},{"tan",[](double v) { return std::tan(v); }},
                {"asin",[](double v) { return std::asin(v); }},{"acos",[](double v) { return std::acos(v); }},
                {"atan",[](double v) { return std::atan(v); }},{"sinh",[](double v) { return std::sinh(v); }},
                {"cosh",[](double v) { return std::cosh(v); }},{"tanh",[](double v) { return std::tanh(v); }},
                {"asinh",[](double v) { return std::asinh(v); }},{"acosh",[](double v) { return std::acosh(v); }},
                {"atanh",[](double v) { return std::atanh(v); }},{"log",[](double v) { return std::log(v); }},
                {"exp",[](double v) { return std::exp(v); }},{"ceil",[](double v) { return std::ceil(v); }},
                {"floor",[](double v) { return std::floor(v); }},
                {"elliptick",ellipticKValue},{"elliptice",ellipticEValue}};
            const auto fn=unary.value(f,nullptr);
            if(!fn) return std::nullopt;
            const double v=fn(x);
            return std::isfinite(v)?std::optional<double>(v):std::nullopt;
        }
        if(args.size()==2) {
            if(f=="atan2") return std::atan2(args[0],args[1]);
            if(f=="pow") return std::pow(args[0],args[1]);
            if(f=="minimum") return qMin(args[0],args[1]);
            if(f=="maximum") return qMax(args[0],args[1]);
        }
        return std::nullopt;
    }
    default:
        return std::nullopt;
    }
}

}

QVector<int> ModelDocument::suppressedWarnings() const
{
    QVector<int> list;
    for(const auto &item: warningControls) {
        if(item.suppress) { if(list.size()<100) list.append(item.number); continue; }
        const int at=list.indexOf(item.number);
        if(at>=0) { list[at]=list.last(); list.removeLast(); }
    }
    return list;
}

QString ModelDocument::optimizationText(const Parameter &parameter) const
{
    const QString delta=parameter.delta.trimmed().isEmpty()?QString("0.0001 (default)"):parameter.delta.trimmed();
    const QString scale=parameter.scale.trimmed().isEmpty()?QString("1 (default)"):parameter.scale.trimmed();
    if(!parameter.optimizing)
        return parameter.delta.trimmed().isEmpty() && parameter.scale.trimmed().isEmpty()?QString("fixed")
            :"fixed; pdelta "+delta+", pscale "+scale+" if made optimizing";
    return "optimizing; pdelta "+delta+", pscale "+scale;
}

bool ModelDocument::evolutionReadsParameter(const QString &text) const
{
    for(const auto &item: parameters) {
        const QRegularExpression word("(^|[^A-Za-z0-9_.])"+QRegularExpression::escape(item.name)+"($|[^A-Za-z0-9_])",
                                      QRegularExpression::CaseInsensitiveOption);
        if(word.match(text).hasMatch()) return true;
    }
    return false;
}

bool ModelDocument::scaleLeadsHeader() const
{
    const auto &e=settings.evolution;
    if(e.scale.trimmed().isEmpty() || parameters.isEmpty() || evolutionReadsParameter(e.scale)) return false;
    auto rest=e; rest.scale.clear(); rest.scaleFixed=false;
    return rest.empty() && settings.constraintTolerance.isEmpty() && settings.scaleLimit.isEmpty();
}

bool ModelDocument::scaleFollowsParameter() const
{
    const auto &e=settings.evolution;
    if(e.scale.trimmed().isEmpty() || parameters.isEmpty() || !evolutionReadsParameter(e.scale)) return false;
    auto rest=e; rest.scale.clear(); rest.scaleFixed=false;
    return rest.empty() && settings.constraintTolerance.isEmpty() && settings.scaleLimit.isEmpty();
}

std::optional<double> ModelDocument::advisoryValue(const QString &text) const
{
    QHash<QString,QString> values;
    for(const auto &item: parameters) if(item.valueFile.isEmpty()) values.insert(item.name.toLower(),item.value);
    const auto parsed=Ex::parse(text);
    if(!parsed.expr) return std::nullopt;
    const auto v=evaluateTree(*parsed.expr,values,0);
    return v && std::isfinite(*v)?v:std::nullopt;
}

std::optional<QVector<double>> ModelDocument::advisoryPosition(const Vertex &vertex) const
{
    const auto position=vertexPosition(vertex);
    if(position.size()<3) return std::nullopt;
    QVector<double> result;
    for(const auto &text: position) {
        const auto v=advisoryValue(text);
        if(!v) return std::nullopt;
        result<<*v;
    }
    return result;
}

std::optional<double> ModelDocument::advisoryBodyVolume(const Body &body) const
{
    if(settings.representation!="soapfilm" || settings.spaceDimension!=3 || torus() ||
       !settings.symmetryGroup.isEmpty() || body.boundary.isEmpty())
        return std::nullopt;
    QHash<AuthorId,const Vertex *> vertexById;
    QHash<AuthorId,const Edge *> edgeById;
    QHash<AuthorId,const Facet *> facetById;
    for(const auto &item: vertices) vertexById.insert(item.authorId,&item);
    for(const auto &item: edges) edgeById.insert(item.authorId,&item);
    for(const auto &item: facets) facetById.insert(item.authorId,&item);
    QHash<AuthorId,int> uses;
    QHash<AuthorId,std::optional<QVector<double>>> positions;
    double total=0;
    for(const auto &reference: body.boundary) {
        const auto *facet=facetById.value(reference.target,nullptr);
        if(!facet || facet->boundary.size()<3) return std::nullopt;
        QVector<QVector<double>> loop;
        for(const auto &edgeReference: facet->boundary) {
            const auto *edge=edgeById.value(edgeReference.target,nullptr);
            if(!edge) return std::nullopt;
            ++uses[edge->authorId];
            const auto id=edgeReference.reversed?edge->head:edge->tail;
            if(!positions.contains(id)) {
                const auto *vertex=vertexById.value(id,nullptr);
                positions.insert(id,vertex?advisoryPosition(*vertex):std::nullopt);
            }
            const auto &p=positions.value(id);
            if(!p) return std::nullopt;
            loop<<*p;
        }
        // A fan from the loop's centroid: the sum of the cone volumes
        // (origin, centroid, a, b) / 6 over the loop's edges.
        QVector<double> c(3,0.0);
        for(const auto &p: loop) for(int i=0;i<3;++i) c[i]+=p[i]/loop.size();
        double facetVolume=0;
        for(int k=0;k<loop.size();++k) {
            const auto &a=loop[k],&b=loop[(k+1)%loop.size()];
            facetVolume+=c[0]*(a[1]*b[2]-a[2]*b[1])+c[1]*(a[2]*b[0]-a[0]*b[2])+c[2]*(a[0]*b[1]-a[1]*b[0]);
        }
        total+=(reference.reversed?-1:1)*facetVolume/6;
    }
    for(const int count: uses) if(count!=2) return std::nullopt;   // open: content integrals decide
    return total;
}

QString ModelDocument::propertySummary(const ElementProperties &properties) const
{
    QStringList parts;
    if(properties.fixed) parts<<(properties.efixed?"efixed":"fixed");
    // 21l: element flags.
    if(properties.noRefine) parts<<"no_refine";
    if(properties.bare) parts<<"bare";
    if(properties.hitPartner) parts<<"hit_partner";
    if(properties.axialPoint) parts<<"axial_point";
    if(properties.noncontent) parts<<"noncontent";
    if(properties.noDisplay) parts<<"no_display";
    for(const auto &id: properties.constraints)
        if(const auto *item=constraint(id)) parts<<"constraint "+item->sourceLabel;
    if(const auto *on=boundary(properties.boundary)) parts<<"boundary "+on->sourceLabel;
    for(const auto &id: properties.quantities) {
        const auto name=quantityTargetName(id);
        if(!name.isEmpty()) parts<<(name.startsWith("method ")?name:"quantity "+name);
    }
    // 21k: valued properties.
    if(!properties.color.isEmpty()) parts<<"color "+properties.color;
    if(!properties.frontColor.isEmpty()) parts<<"frontcolor "+properties.frontColor;
    if(!properties.backColor.isEmpty()) parts<<"backcolor "+properties.backColor;
    if(!properties.density.isEmpty()) parts<<"density "+properties.density;
    if(!properties.tag.isEmpty()) parts<<"tag "+properties.tag;
    if(!properties.original.isEmpty()) parts<<"original "+properties.original;
    // 21m: extra attribute values.
    for(const auto &extra: properties.extras) {
        const auto *item=attribute(extra.attribute);
        parts<<(item?item->name:QString("<missing attribute>"))+" "+extra.value;
    }
    return parts.join(", ");
}

// ---- 21m extra attributes -------------------------------------------------

const QStringList &attributeDatatypes()
{
    // src/skeleton.c datatype_name[], the numeric types (REAL_TYPE ..
    // SHORT_TYPE); each is accepted by `define` and stores the value
    // converted to that type (measured: integer 2.7 is 2).
    static const QStringList types={"real","integer","ulong_int","uchar","ushort_int","uint","long_int","char",
                                    "short_int"};
    return types;
}

QString attributeSizesText(const QVector<int> &sizes)
{
    QString text;
    for(const int size: sizes) text+="["+QString::number(size)+"]";
    return text;
}

namespace {

// One structural token of an initializer, or one value expression.
struct InitToken { enum Kind { Open, Close, Comma, Value } kind=Value; QString text; };

// The reader's tokens: braces and commas are structure; the words between
// them join into one constant expression as read_const() reads it across
// words (`1 - 2` is -1 and `2 * pp` one value), while a sign that starts a
// word after a space starts a new value (`1 -2 3` is three, measured).
QVector<InitToken> initializerTokens(const QString &text)
{
    QVector<InitToken> tokens;
    QVector<QString> atoms;
    auto flushAtoms=[&]() {
        QString current;
        int depth=0;
        auto endsWithOperator=[](const QString &t) {
            return !t.isEmpty() && QString("+-*/^(").contains(t.back());
        };
        for(const auto &atom: atoms) {
            bool join=!current.isEmpty() && (depth>0 || endsWithOperator(current) ||
                                              QString("*/^)").contains(atom.front()) || atom=="+" || atom=="-");
            if(!current.isEmpty() && !join) { tokens.append({InitToken::Value,current}); current.clear(); }
            current+=(current.isEmpty()?QString():QString(" "))+atom;
            for(const QChar ch: atom) { if(ch=='(') ++depth; else if(ch==')') --depth; }
        }
        if(!current.isEmpty()) tokens.append({InitToken::Value,current});
        atoms.clear();
    };
    int at=0,depth=0;
    while(at<text.size()) {
        const QChar ch=text[at];
        if(ch.isSpace()) { ++at; continue; }
        if(depth==0 && (ch=='{' || ch=='}' || ch==',')) {
            flushAtoms();
            tokens.append({ch=='{'?InitToken::Open:ch=='}'?InitToken::Close:InitToken::Comma,QString(ch)});
            ++at;
            continue;
        }
        const int begin=at;
        while(at<text.size()) {
            const QChar c=text[at];
            if(c=='(') ++depth; else if(c==')') --depth;
            else if(depth<=0 && (c.isSpace() || c=='{' || c=='}' || c==',')) break;
            ++at;
        }
        atoms.append(text.mid(begin,at-begin));
        if(depth<0) depth=0;
    }
    flushAtoms();
    return tokens;
}

} // namespace

AttributeInitializer parseAttributeInitializer(const QString &text,const QVector<int> &sizes)
{
    AttributeInitializer result;
    const auto tokens=initializerTokens(text);
    int total=1;
    for(const int size: sizes) total*=qMax(0,size);
    if(sizes.isEmpty()) {
        if(tokens.isEmpty()) { result.error="the value is missing (engine error 2587)"; return result; }
        if(tokens.first().kind!=InitToken::Value)
            { result.error="a scalar takes one value, not braces (engine error 2587)"; return result; }
        if(tokens.size()>1)
            { result.error="a scalar takes one value; the reader reads '"+tokens[1].text+
                           "' as an unexpected token"; return result; }
        result.entries={tokens.first().text};
        return result;
    }
    result.entries=QVector<QString>(total);
    if(tokens.isEmpty()) { result.error="the value is missing (engine error 2587)"; return result; }
    if(tokens.first().kind!=InitToken::Open) {
        if(sizes.size()>1) {
            result.error=QString("a %1-dimensional attribute needs its values in nested braces; the reader ignores "
                                 "values without them with a warning (2105, measured)").arg(sizes.size());
            return result;
        }
        int count=0; bool comma=true;
        for(const auto &token: tokens) {
            if(token.kind==InitToken::Comma) {
                if(comma) { result.error="an empty value between commas"; return result; }
                comma=true; continue;
            }
            if(token.kind!=InitToken::Value) { result.error="illegal token '"+token.text+
                "' in the values (engine error 2134)"; return result; }
            if(count>=total) { result.error=QString("too many values: the attribute holds %1 (engine error 2511)")
                                            .arg(total); return result; }
            result.entries[count++]=token.text; comma=false;
        }
        return result;
    }
    int at=0;
    // One brace group at `depth`, whose first entry is `base`.
    std::function<bool(int,int)> group=[&](int depth,int base) -> bool {
        if(at>=tokens.size() || tokens[at].kind!=InitToken::Open) {
            result.error="a '{' is missing (engine error 2134)"; return false;
        }
        ++at;
        int stride=1;
        for(int k=depth+1;k<sizes.size();++k) stride*=qMax(0,sizes[k]);
        int count=0;
        const bool innermost=depth==sizes.size()-1;
        while(true) {
            if(at>=tokens.size()) { result.error="a '}' is missing"; return false; }
            const auto &token=tokens[at];
            if(token.kind==InitToken::Close) { ++at; return true; }
            if(token.kind==InitToken::Comma) { ++at; continue; }
            if(count>=sizes[depth]) {
                result.error=innermost?QString("too many values in a row: it holds %1 (engine error 2511)").arg(sizes[depth])
                                      :QString("too many rows: the dimension holds %1 (engine error 2133)").arg(sizes[depth]);
                return false;
            }
            if(innermost) {
                if(token.kind!=InitToken::Value) {
                    result.error="illegal token '"+token.text+"' in the values (engine error 2134)"; return false;
                }
                result.entries[base+count]=token.text; ++at;
            } else {
                if(token.kind!=InitToken::Open) {
                    result.error="a value where the reader needs '{' for the next dimension (engine error 2134)";
                    return false;
                }
                if(!group(depth+1,base+count*stride)) return false;
            }
            ++count;
        }
    };
    if(!group(0,0)) return result;
    if(at<tokens.size()) result.error="text after the closing '}': '"+tokens[at].text+"'";
    return result;
}

QString attributeInitializerText(const QVector<int> &sizes,const QVector<QString> &entries)
{
    auto entry=[&](int k) {
        const auto text=entries.value(k).trimmed();
        return text.isEmpty()?QString("0"):text;
    };
    if(sizes.isEmpty()) return entry(0);
    std::function<QString(int,int)> build=[&](int depth,int base) {
        int stride=1;
        for(int k=depth+1;k<sizes.size();++k) stride*=qMax(0,sizes[k]);
        QStringList parts;
        for(int i=0;i<qMax(0,sizes[depth]);++i)
            parts<<(depth==sizes.size()-1?entry(base+i):build(depth+1,base+i*stride));
        return "{"+parts.join(", ")+"}";
    };
    return build(0,0);
}

const ExtraAttribute *ModelDocument::attribute(const AuthorId &id) const
{
    for(const auto &item: attributes) if(item.authorId==id) return &item;
    return nullptr;
}

const HeaderArray *ModelDocument::headerArray(const AuthorId &id) const
{
    for(const auto &item: headerArrays) if(item.authorId==id) return &item;
    return nullptr;
}

QVector<ModelDocument::AttributeUse> ModelDocument::attributeUses(const AuthorId &id) const
{
    QVector<AttributeUse> uses;
    auto scan=[&](const QVector<AttributeValue> &extras,const QString &kind,const QString &label,const AuthorId &element) {
        for(const auto &extra: extras) if(extra.attribute==id) uses.append({kind,label,element,extra.value});
    };
    for(const auto &item: vertices) scan(item.properties.extras,"vertex",item.sourceLabel,item.authorId);
    for(const auto &item: edges) scan(item.properties.extras,"edge",item.sourceLabel,item.authorId);
    for(const auto &item: facets) scan(item.properties.extras,"facet",item.sourceLabel,item.authorId);
    for(const auto &item: bodies) scan(item.extras,"body",item.sourceLabel,item.authorId);
    return uses;
}

QString ModelDocument::attributeDomain(const ExtraAttribute &item) const
{
    QString shape;
    if(item.sizes.isEmpty()) shape="one "+item.type+" value";
    else {
        QStringList sizes;
        for(const int size: item.sizes) sizes<<QString::number(size);
        shape=QString("an array of %1 %2 value(s) (%3)").arg(item.count()).arg(item.type,sizes.join(" x "));
    }
    const auto uses=attributeUses(item.authorId).size();
    QString given=item.element=="facetedge"?QString("facet-edges have no datafile lines, so only commands set it"):
        QString("%1 %2(s) give an initial value; the others start at 0").arg(uses).arg(item.element);
    return "Each "+item.element+" holds "+shape+"; "+given+". Elements made by refining inherit it.";
}

} // namespace Authoring
