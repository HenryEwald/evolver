#include "sourceimport.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>
#include <algorithm>
#include <limits>

namespace Authoring {
namespace {

struct Line {
    qsizetype begin=0;
    qsizetype end=0;
    qsizetype contentEnd=0;
    QByteArray code;
};

struct ParseResult {
    ModelDocument document;
    QHash<AuthorId,QVector<SourceLink>> links;
    QVector<IncludeReference> includes;
    QVector<OpaqueRegion> opaque;
    QList<SourceDiagnostic> diagnostics;
};

bool isSpace(char ch)
{
    return ch==' ' || ch=='\t' || ch=='\r' || ch=='\n' || ch=='\f';
}

QVector<SourceToken> tokenize(const QByteArray &bytes)
{
    QVector<SourceToken> result;
    qsizetype at=0;
    auto add=[&](SourceToken::Kind kind,qsizetype begin,qsizetype end) {
        result.append({kind,begin,end});
    };
    while(at<bytes.size()) {
        const auto begin=at;
        const unsigned char ch=static_cast<unsigned char>(bytes[at]);
        if(isSpace(bytes[at])) {
            while(at<bytes.size() && isSpace(bytes[at])) ++at;
            add(SourceToken::Whitespace,begin,at);
        } else if(bytes[at]=='/' && at+1<bytes.size() && bytes[at+1]=='/') {
            at+=2; while(at<bytes.size() && bytes[at]!='\n') ++at;
            add(SourceToken::Comment,begin,at);
        } else if(bytes[at]=='/' && at+1<bytes.size() && bytes[at+1]=='*') {
            at+=2;
            while(at+1<bytes.size() && !(bytes[at]=='*' && bytes[at+1]=='/')) ++at;
            if(at+1<bytes.size()) at+=2;
            add(SourceToken::Comment,begin,at);
        } else if(bytes[at]=='"') {
            ++at;
            while(at<bytes.size()) {
                if(bytes[at]=='\\' && at+1<bytes.size()) { at+=2; continue; }
                if(bytes[at++]=='"') break;
            }
            add(SourceToken::String,begin,at);
        } else if((ch>='A' && ch<='Z') || (ch>='a' && ch<='z') || ch=='_') {
            while(at<bytes.size()) {
                const unsigned char value=static_cast<unsigned char>(bytes[at]);
                if(!((value>='A'&&value<='Z') || (value>='a'&&value<='z') ||
                     (value>='0'&&value<='9') || value=='_')) break;
                ++at;
            }
            add(SourceToken::Identifier,begin,at);
        } else if(ch>='0' && ch<='9') {
            while(at<bytes.size()) {
                const unsigned char value=static_cast<unsigned char>(bytes[at]);
                if(!((value>='A'&&value<='Z') || (value>='a'&&value<='z') ||
                     (value>='0'&&value<='9') || value=='.' || value=='_')) break;
                ++at;
            }
            add(SourceToken::Number,begin,at);
        } else {
            ++at; add(SourceToken::Punctuation,begin,at);
        }
    }
    return result;
}

QVector<Line> lines(const QByteArray &bytes, QList<SourceDiagnostic> &diagnostics,
                    const AuthorId &fileId)
{
    QVector<Line> result;
    bool block=false,quote=false,escape=false;
    qsizetype begin=0;
    int lineNumber=1;
    while(begin<bytes.size() || (begin==0 && bytes.isEmpty())) {
        qsizetype end=bytes.indexOf('\n',begin);
        if(end<0) end=bytes.size(); else ++end;
        qsizetype contentEnd=end;
        if(contentEnd>begin && bytes[contentEnd-1]=='\n') --contentEnd;
        if(contentEnd>begin && bytes[contentEnd-1]=='\r') --contentEnd;
        QByteArray code=bytes.mid(begin,contentEnd-begin);
        for(qsizetype n=0;n<code.size();++n) {
            const char ch=code[n];
            const char next=n+1<code.size()?code[n+1]:'\0';
            if(block) {
                code[n]=' ';
                if(ch=='*' && next=='/') { code[n+1]=' '; ++n; block=false; }
                continue;
            }
            if(quote) {
                if(escape) escape=false;
                else if(ch=='\\') escape=true;
                else if(ch=='"') quote=false;
                continue;
            }
            if(ch=='"') { quote=true; continue; }
            if(ch=='/' && next=='/') {
                for(qsizetype k=n;k<code.size();++k) code[k]=' ';
                break;
            }
            if(ch=='/' && next=='*') {
                code[n]=code[n+1]=' '; ++n; block=true;
            }
        }
        result.append({begin,end,contentEnd,code});
        if(end==bytes.size()) break;
        begin=end; ++lineNumber;
    }
    if(block) diagnostics.append({Diagnostic::Error,"unterminated_comment",
        "Unterminated block comment",fileId,{},bytes.size(),lineNumber,1,false});
    if(quote) diagnostics.append({Diagnostic::Error,"unterminated_string",
        "Unterminated string literal",fileId,{},bytes.size(),lineNumber,1,false});
    return result;
}

int tokenAtOrAfter(const QVector<SourceToken> &tokens, qsizetype byte)
{
    for(int n=0;n<tokens.size();++n) if(tokens[n].byteEnd>byte) return n;
    return tokens.size();
}

SourceLink link(const SourceFile &file, qsizetype begin, qsizetype end,
                const QString &role)
{
    return {file.authorId,begin,end,tokenAtOrAfter(file.tokens,begin),
        tokenAtOrAfter(file.tokens,end),role,file.generation};
}

void addLink(ParseResult &result, const SourceFile &file, const AuthorId &id,
             qsizetype begin, qsizetype end, const QString &role)
{
    result.links[id].append(link(file,begin,end,role));
}

QPair<int,int> lineColumn(const QByteArray &bytes, qsizetype offset)
{
    offset=qBound<qsizetype>(0,offset,bytes.size());
    int line=1,column=1;
    for(qsizetype n=0;n<offset;++n) {
        if(bytes[n]=='\n') { ++line; column=1; } else ++column;
    }
    return {line,column};
}

void issue(ParseResult &result, const SourceFile &file, const QString &code,
           const QString &message, qsizetype offset, const AuthorId &authorId={})
{
    const auto position=lineColumn(file.bytes,offset);
    result.diagnostics.append({Diagnostic::Error,code,message,file.authorId,authorId,
                               offset,position.first,position.second,false});
}

AuthorId retainedId(const ModelDocument *previous, const QString &kind,
                    const QString &label)
{
    if(!previous) return newAuthorId();
    if(kind=="parameter") for(const auto &item:previous->parameters)
        if(item.name==label) return item.authorId;
    if(kind=="constraint") for(const auto &item:previous->constraints)
        if(item.sourceLabel==label) return item.authorId;
    if(kind=="boundary") for(const auto &item:previous->boundaries)
        if(item.sourceLabel==label) return item.authorId;
    if(kind=="vertex") for(const auto &item:previous->vertices)
        if(item.sourceLabel==label) return item.authorId;
    if(kind=="edge") for(const auto &item:previous->edges)
        if(item.sourceLabel==label) return item.authorId;
    if(kind=="facet") for(const auto &item:previous->facets)
        if(item.sourceLabel==label) return item.authorId;
    if(kind=="body") for(const auto &item:previous->bodies)
        if(item.sourceLabel==label) return item.authorId;
    if(kind=="quantity") for(const auto &item:previous->quantities)
        if(item.name==label) return item.authorId;
    if(kind=="method_instance") for(const auto &item:previous->methodInstances)
        if(item.name==label) return item.authorId;
    // An inline instance keeps its ID by quantity name and method position.
    if(kind=="inline") for(const auto &item:previous->quantities)
        if(item.name==label.section(':',0,0)) {
            const int index=label.section(':',1).toInt();
            if(index>=0 && index<item.methods.size() && item.methods[index].inlineInstance)
                return item.methods[index].instance.authorId;
        }
    return newAuthorId();
}

QVector<QPair<QByteArray,QPair<qsizetype,qsizetype>>> words(const Line &line)
{
    QVector<QPair<QByteArray,QPair<qsizetype,qsizetype>>> result;
    qsizetype at=0;
    while(at<line.code.size()) {
        while(at<line.code.size() && isSpace(line.code[at])) ++at;
        if(at==line.code.size()) break;
        const auto begin=at;
        if(line.code[at]=='"') {
            ++at;
            while(at<line.code.size()) {
                if(line.code[at]=='\\' && at+1<line.code.size()) { at+=2; continue; }
                if(line.code[at++]=='"') break;
            }
        } else while(at<line.code.size() && !isSpace(line.code[at])) ++at;
        result.append({line.code.mid(begin,at-begin),{line.begin+begin,line.begin+at}});
    }
    return result;
}

bool positiveLabel(const QByteArray &value)
{
    static const QRegularExpression pattern("^[1-9][0-9]*$");
    return pattern.match(QString::fromLatin1(value)).hasMatch();
}

bool signedLabel(const QByteArray &value)
{
    static const QRegularExpression pattern("^-?[1-9][0-9]*$");
    return pattern.match(QString::fromLatin1(value)).hasMatch();
}

void opaque(ParseResult &result, const SourceFile &file, qsizetype begin, qsizetype end,
            const QString &label, const QString &coverage)
{
    if(end<=begin) return;
    OpaqueRegion region{newAuthorId(),label,coverage,link(file,begin,end,"primary")};
    result.opaque.append(region);
    result.links[region.authorId].append(region.source);
}

bool balancedExpression(const QByteArray &value)
{
    int parentheses=0,braces=0,brackets=0;
    bool quote=false,escape=false;
    for(const char ch:value) {
        if(quote) {
            if(escape) escape=false;
            else if(ch=='\\') escape=true;
            else if(ch=='"') quote=false;
            continue;
        }
        if(ch=='"') quote=true;
        else if(ch=='(') ++parentheses;
        else if(ch==')' && --parentheses<0) return false;
        else if(ch=='{') ++braces;
        else if(ch=='}' && --braces<0) return false;
        else if(ch=='[') ++brackets;
        else if(ch==']' && --brackets<0) return false;
    }
    return !quote && !parentheses && !braces && !brackets;
}

// V07: the comment-free end of a line's code and the exact code text of a
// byte range.  Comments are blanked in Line::code, so a trailing `// @author`
// never becomes part of a formula.
qsizetype codeEnd(const Line &line)
{
    qsizetype end=line.code.size();
    while(end>0 && isSpace(line.code[end-1])) --end;
    return line.begin+end;
}

QString codeText(const Line &line, qsizetype begin, qsizetype end)
{
    return QString::fromUtf8(line.code.mid(begin-line.begin,end-begin)).trimmed();
}

bool elementPropertyWord(const QByteArray &word)
{
    static const QSet<QByteArray> words={"fixed","no_refine","constraint","constraints","boundary",
        "bare","density","tension","color","colour","tag","original","efixed","no_display",
        "nodisplay","hit_partner","volume","energy","content","frontcolor","backcolor",
        "orientation","noncontent","wrap","phase","area_fixed","fixed_area","ignore_constraints",
        "ignore_fixed","opacity","method","lagrange_multiplier","volconst","pressure","actual_volume",
        "quantity"};
    return words.contains(word.toLower());
}

// V14: the coverage row that owns a datafile header line the importer does
// not convert, by its first word, so every source-only region names a row of
// gui/authoring/coverage.csv (the audit found one catch-all label that named
// none).  An unknown word falls back to roundtrip.opaque; a line that starts
// with a number or a coordinate/integrand label continues the previous
// unconverted declaration.
QString headerCoverage(const QByteArray &first, const QString &previous)
{
    static const QHash<QByteArray,QString> rows={
        {"autopop","data.evolution_settings"},{"autochop","data.evolution_settings"},
        {"area_normalization","data.evolution_settings"},{"scale","data.evolution_settings"},
        {"conj_grad","data.evolution_settings"},{"effective_area","data.evolution_settings"},
        {"jiggle","data.evolution_settings"},{"runge_kutta","data.evolution_settings"},
        {"diffusion","data.evolution_settings"},{"approximate_curvature","data.legacy_energy_aliases"},
        {"approx_curvature","data.legacy_energy_aliases"},{"define","data.attributes"},
        {"gravity_constant","data.legacy_energies"},{"gravity","data.legacy_energies"},
        {"wulff","data.legacy_energies"},{"surface_energy","data.legacy_energies"},
        {"square_curvature","data.legacy_energies"},{"mean_curvature_integral","data.legacy_energies"},
        {"gauss_curvature","data.legacy_energies"},{"knot_energy","data.legacy_energies"},
        {"metric","data.metric"},{"klein_metric","data.metric"},{"conformal_metric","data.metric"},
        {"view_transforms","data.symmetry"},{"view_transform_generators","data.symmetry"},
        {"swap_colors","data.symmetry"},{"symmetric_content","data.element_qualifiers"},
        {"spring_constant","data.physical_settings"},{"gap_constant","data.physical_settings"},
        {"temperature","data.physical_settings"},{"merit_factor","data.physical_settings"},
        {"mobility","data.physical_settings"},{"mobility_tensor","data.physical_settings"},
        {"homothety","data.physical_settings"},{"constraint_tolerance","data.tolerances"},
        {"scale_limit","data.tolerances"},{"suppress_warning","data.warning_control"},
        {"unsuppress_warning","data.warning_control"},{"boundary","data.boundaries"},
        {"constraint","data.constraints"},{"vertices:","data.aliases"},{"edges:","data.aliases"},
        {"faces:","data.aliases"},{"facets:","data.aliases"},{"bodies:","data.aliases"},
        {"area_method_name","data.method_defaults"},{"length_method_name","data.method_defaults"},
        {"volume_method_name","data.method_defaults"},{"keep_macros","data.macros"},
        {"keep_originals","data.macros"},{"load_library","data.startup_program"},
        {"parameter_file","data.startup_program"},{"view_matrix","data.view"},
        {"clip_coeff","data.view"},{"slice_coeff","data.view"},{"display_origin","data.view"},
        {"high_boundary","data.display_defaults"},{"high_constraint","data.display_defaults"},
        {"zoom_vertex","data.display_defaults"},{"zoom_radius","data.display_defaults"},
        {"interp_bdry_param","data.display_defaults"},{"evolver_version","data.identity_metadata"},
        {"phasefile","data.identity_metadata"},{"parameter","data.parameters"},
        {"optimizing_parameter","data.parameters"},{"quantity","data.quantities"},
        {"method_instance","data.methods"}};
    const auto key=first.toLower();
    if(rows.contains(key)) return rows.value(key);
    static const QRegularExpression continuation("^([-+.0-9]|x[0-9]+:?$|[ec][0-9]+:?$)");
    if(!previous.isEmpty() && continuation.match(QString::fromUtf8(key)).hasMatch()) return previous;
    return "roundtrip.opaque";
}

ParseResult parse(const SourceFile &file, const ModelDocument *previous,
                  const QVector<IncludeReference> *previousIncludes=nullptr,
                  const QVector<OpaqueRegion> *previousOpaque=nullptr)
{
    ParseResult result;
    result.document=ModelDocument::linearSoapFilm();
    if(previous) result.document.authorId=previous->authorId;
    result.document.settings=ModelSettings{};   // R^3 linear soapfilm until the header says otherwise
    auto sourceLines=lines(file.bytes,result.diagnostics,file.authorId);
    // 21a: a `// @author <uuid>` comment ending a line (the canonical emission
    // writes one per declaration and element) names that node's AuthorId, so
    // a saved generated model keeps its identities when it is opened again.
    // Each ID is used once; the previous projection's label match is the
    // fallback.  The document's own ID is a comment line before any code.
    static const QRegularExpression annotation(
        "//\\s*@author\\s+([0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12})\\s*$");
    auto annotated=[&](const Line &line) {
        const auto match=annotation.match(QString::fromUtf8(file.bytes.mid(line.begin,line.contentEnd-line.begin)));
        return match.hasMatch()?AuthorId(match.captured(1)):AuthorId();
    };
    QSet<AuthorId> usedIds;
    for(const auto &line:sourceLines) {
        if(!line.code.trimmed().isEmpty()) break;
        const auto id=annotated(line);
        if(!id.isEmpty()) { result.document.authorId=id; break; }
    }
    usedIds.insert(result.document.authorId);
    auto idFor=[&](const Line &line,const QString &kind,const QString &label) {
        auto id=annotated(line);
        if(id.isEmpty() || usedIds.contains(id)) id=retainedId(previous,kind,label);
        if(usedIds.contains(id)) id=newAuthorId();
        usedIds.insert(id);
        return id;
    };
    addLink(result,file,result.document.authorId,0,file.bytes.size(),"primary");
    enum Section { Header, Vertices, Edges, Facets, Bodies, Read } section=Header;
    QHash<QString,AuthorId> vertexIds,edgeIds,facetIds,constraintIds,boundaryIds;
    // V08-01: quantity and named method instance names, lower case (the
    // engine's global symbol lookup ignores case).
    QHash<QString,AuthorId> quantityIds,instanceIds;
    // V07: multi-line declarations.  A constraint header may carry its
    // formula on the next line, and a boundary header is followed by its
    // x1..xN coordinate-function lines.
    // V08-01 adds a quantity or method instance header, whose integrand and
    // further method lines follow, and Opaque: continuation lines of a
    // declaration that is kept as exact labelled source.
    // V08-03 adds Periods: the N x N values of `periods` / `display_periods`,
    // which may span any number of lines.
    enum class Pending { None, Constraint, Boundary, Quantity, Instance, Opaque, Periods } pending=Pending::None;
    int pendingIndex=-1;
    bool pendingFormula=false;
    qsizetype pendingOffset=0;
    int pendingMethod=-1;          // Quantity: index of the inline method being read
    QString integrandKind;         // "vector" or "form" while qK: lines are expected
    QString opaqueCoverage;
    QString periodField;           // Periods: "period" or "display_period"
    auto periodMatrix=[&]() -> QVector<QVector<QString>> & {
        return periodField=="display_period"?result.document.settings.displayPeriods:result.document.settings.periods;
    };
    auto periodValues=[&]() {
        int total=0;
        for(const auto &row: periodMatrix()) total+=row.size();
        return total;
    };
    auto closePending=[&]() {
        if(pending==Pending::Periods) {
            const int n=result.document.settings.spaceDimension;
            if(periodValues()!=n*n)
                issue(result,file,"period_count",QString(periodField=="period"?"periods":"display_periods")+
                      " lists "+QString::number(periodValues())+" value(s); a "+QString::number(n)+
                      "-dimensional model reads "+QString::number(n*n)+" (engine error "+
                      (periodField=="period"?"3903":"1670")+")",pendingOffset,result.document.authorId);
        }
        if(pending==Pending::Constraint && pendingFormula)
            issue(result,file,"missing_expression","Constraint "+
                  result.document.constraints[pendingIndex].sourceLabel+" has no formula line",
                  pendingOffset,result.document.constraints[pendingIndex].authorId);
        if(pending==Pending::Boundary) {
            const auto &boundary=result.document.boundaries[pendingIndex];
            if(boundary.components.size()!=result.document.settings.spaceDimension)
                issue(result,file,"component_arity","Boundary "+boundary.sourceLabel+" defines "+
                      QString::number(boundary.components.size())+" of its "+
                      QString::number(result.document.settings.spaceDimension)+" coordinate functions",
                      pendingOffset,boundary.authorId);
        }
        pending=Pending::None; pendingIndex=-1; pendingFormula=false;
        pendingMethod=-1; integrandKind.clear(); opaqueCoverage.clear(); periodField.clear();
    };

    // ---- V08-01 quantities and method instances ----------------------------
    using Words=QVector<QPair<QByteArray,QPair<qsizetype,qsizetype>>>;
    static const QSet<QByteArray> attributeWords={"global","modulus","element_modulus","ignore_fixed",
        "ignore_constraints","k_vector_order","parameter_1","scalar_integrand","scalar_integrand:",
        "vector_integrand","vector_integrand:","form_integrand","form_integrand:","method","global_method",
        "tolerance","volconst","lagrange_multiplier","function","function:"};
    static const QRegularExpression componentWord("^q([1-9][0-9]*)(:?)$",QRegularExpression::CaseInsensitiveOption);
    // The exact code text of words n.. up to the next attribute keyword.
    auto valueAt=[&](const Line &line,const Words &w,int &n,QString &text,const AuthorId &owner,
                     const QString &role) {
        int end=n;
        while(end<w.size() && !attributeWords.contains(w[end].first.toLower())) ++end;
        if(end==n) return false;
        text=codeText(line,w[n].second.first,w[end-1].second.second);
        addLink(result,file,owner,w[n].second.first,w[end-1].second.second,role);
        n=end;
        return true;
    };
    auto currentInstance=[&]() -> MethodInstance * {
        if(pending==Pending::Instance) return &result.document.methodInstances[pendingIndex];
        if(pending==Pending::Quantity && pendingMethod>=0) {
            auto &use=result.document.quantities[pendingIndex].methods[pendingMethod];
            return use.inlineInstance?&use.instance:nullptr;
        }
        return nullptr;
    };
    auto currentOwner=[&]() {
        return pending==Pending::Instance?result.document.methodInstances[pendingIndex].authorId
                                         :result.document.quantities[pendingIndex].authorId;
    };
    auto currentPrefix=[&]() {
        return pending==Pending::Instance?QString():"method:"+QString::number(pendingMethod)+":";
    };
    // Instance attributes from word n: 1 = the line is consumed, 0 = stopped
    // at a word that is not an instance attribute, -1 = not converted.
    auto readInstanceWords=[&](const Line &line,const Words &w,int &n) {
        auto *item=currentInstance();
        if(!item) return n<w.size()?0:1;
        const auto owner=currentOwner();
        const auto prefix=currentPrefix();
        while(n<w.size()) {
            const auto word=w[n].first.toLower();
            const bool colon=n+1<w.size() && w[n+1].first==":";
            auto starts=[&](const QByteArray &name) { return word==name+":" || (word==name && colon); };
            if(word=="global") { item->global=true; ++n; }
            else if(word=="ignore_fixed") { item->ignoreFixed=true; ++n; }
            else if(word=="ignore_constraints") { item->ignoreConstraints=true; ++n; }
            else if(word=="modulus" || word=="parameter_1" || word=="k_vector_order") {
                ++n; QString text;
                if(!valueAt(line,w,n,text,owner,prefix+QString::fromLatin1(word))) return -1;
                (word=="modulus"?item->modulus:word=="parameter_1"?item->parameter1:item->kVectorOrder)=text;
            } else if(starts("scalar_integrand")) {
                n+=word.endsWith(':')?1:2;
                if(n>=w.size()) return -1;
                const auto begin=w[n].second.first,end=codeEnd(line);
                item->scalarIntegrand=codeText(line,begin,end);
                addLink(result,file,owner,begin,end,prefix+"scalar_formula");
                integrandKind.clear();
                n=w.size();
                return 1;
            } else if(starts("vector_integrand") || starts("form_integrand")) {
                integrandKind=word.startsWith("vector")?"vector":"form";
                n+=word.endsWith(':')?1:2;
                // Components on the keyword line itself are not converted.
                return n<w.size()?-1:1;
            } else return 0;
        }
        return 1;
    };
    // One `qK: expression` line of the vector or form integrand being read.
    auto componentLine=[&](const Line &line,const Words &w) {
        auto *item=currentInstance();
        if(!item || integrandKind.isEmpty() || w.isEmpty()) return false;
        const auto match=componentWord.match(QString::fromUtf8(w[0].first));
        if(!match.hasMatch()) return false;
        const int at=!match.captured(2).isEmpty()?1:(w.size()>1 && w[1].first==":"?2:-1);
        auto &values=integrandKind=="vector"?item->vectorIntegrand:item->formIntegrand;
        if(at<0 || at>=w.size() || match.captured(1).toInt()!=values.size()+1) return false;
        const auto begin=w[at].second.first,end=codeEnd(line);
        const auto component=QString::number(values.size());
        values.append(codeText(line,begin,end));
        addLink(result,file,currentOwner(),line.begin,line.contentEnd,"continuation");
        addLink(result,file,currentOwner(),begin,end,currentPrefix()+integrandKind+"_formula:"+component);
        return true;
    };
    // Quantity settings and methods from word n: 1 = consumed, -1 = not converted.
    auto readQuantityWords=[&](const Line &line,const Words &w,int &n) {
        while(n<w.size()) {
            if(pendingMethod>=0) {
                if(readInstanceWords(line,w,n)<0) return -1;
                if(n>=w.size()) return 1;
            }
            auto &item=result.document.quantities[pendingIndex];
            const auto word=w[n].first.toLower();
            if(word=="modulus" || word=="tolerance" || word=="volconst") {
                ++n; QString text;
                if(!valueAt(line,w,n,text,item.authorId,QString::fromLatin1(word))) return -1;
                (word=="modulus"?item.modulus:word=="tolerance"?item.tolerance:item.volconst)=text;
            } else if((word=="method" || word=="global_method") && n+1<w.size()) {
                const auto name=QString::fromUtf8(w[n+1].first);
                const int index=item.methods.size();
                QuantityMethod use;
                if(instanceIds.contains(name.toLower())) {
                    use.inlineInstance=false;
                    use.reference=instanceIds.value(name.toLower());
                    use.globalMethod=word=="global_method";
                } else {
                    // read_named_quantity() instantiates an unknown name inline;
                    // global_method applies it to every element, like `global`.
                    use.instance.authorId=retainedId(previous,"inline",item.name+":"+QString::number(index));
                    use.instance.method=name;
                    use.instance.global=word=="global_method";
                }
                addLink(result,file,item.authorId,w[n+1].second.first,w[n+1].second.second,
                        "method:"+QString::number(index)+":method");
                item.methods.append(use);
                pendingMethod=use.inlineInstance?index:-1;
                integrandKind.clear();
                n+=2;
            } else return -1;
        }
        return 1;
    };
    // V08-03: period values from word `from`, row by row, each linked as
    // period:i:j (or display_period:i:j).  A parenthesized value may contain
    // spaces.  Returns the index of the first word not consumed.
    auto readPeriodWords=[&](const Line &line,const Words &w,int from) {
        const int n=result.document.settings.spaceDimension;
        auto &target=periodMatrix();
        int k=from;
        while(k<w.size() && periodValues()<n*n) {
            int depth=0;
            auto count=[&](const QByteArray &text) {
                for(const char ch: text) { if(ch=='(') ++depth; else if(ch==')') --depth; }
            };
            const auto begin=w[k].second.first; auto end=w[k].second.second;
            count(w[k].first); ++k;
            while(depth>0 && k<w.size()) { count(w[k].first); end=w[k].second.second; ++k; }
            if(target.isEmpty() || target.last().size()==n) target.append(QVector<QString>());
            const int row=target.size()-1,column=target.last().size();
            target.last().append(codeText(line,begin,end));
            addLink(result,file,result.document.authorId,begin,end,
                    periodField+":"+QString::number(row)+":"+QString::number(column));
        }
        return k;
    };
    auto keepOpaque=[&](const Line &line,const QString &label,const QString &coverage) {
        opaque(result,file,line.begin,line.end,label,coverage);
        pending=Pending::Opaque; pendingIndex=-1; pendingMethod=-1; integrandKind.clear();
        opaqueCoverage=coverage;
    };
    // An element names a quantity bare or as `quantity NAME`, a named
    // instance bare or as `method NAME`.
    auto quantityWord=[&](const Words &w,int &n,ElementProperties &properties) {
        const auto word=w[n].first.toLower();
        const bool keyword=(word=="quantity" || word=="method") && n+1<w.size();
        const auto name=QString::fromUtf8(w[keyword?n+1:n].first).toLower();
        AuthorId id;
        if(word!="method") id=quantityIds.value(name);
        if(id.isEmpty() && word!="quantity") id=instanceIds.value(name);
        if(id.isEmpty()) return false;
        properties.quantities.append(id);
        if(keyword) ++n;
        return true;
    };
    auto quantityName=[&](const QByteArray &word) {
        const auto key=QString::fromUtf8(word).toLower();
        return quantityIds.contains(key) || instanceIds.contains(key);
    };
    // Constraint and boundary references on an element: labels or names.
    auto declarationReference=[&](const QHash<QString,AuthorId> &ids,const QByteArray &word) {
        QString key=QString::fromUtf8(word);
        if(key.startsWith('-')) key=key.mid(1);
        return ids.value(key);
    };
    auto isDeclarationWord=[&](const QHash<QString,AuthorId> &ids,const QByteArray &word) {
        return signedLabel(word) || ids.contains(QString::fromUtf8(word));
    };
    struct PendingEdge { int index; QString tail; QString head; qsizetype offset; QString midpoint={}; };
    struct PendingFacet { int index; QVector<QPair<QString,bool>> refs; qsizetype offset; };
    struct PendingBody { int index; QVector<QPair<QString,bool>> refs; qsizetype offset; };
    struct PendingSimplex { int index; QVector<QString> labels; qsizetype offset; };   // V08-04
    QVector<PendingSimplex> pendingSimplices;
    QVector<PendingEdge> pendingEdges;
    QVector<PendingFacet> pendingFacets;
    QVector<PendingBody> pendingBodies;
    QString unconvertedHeader;   // V14: the row of the last unconverted header line

    for(int lineIndex=0;lineIndex<sourceLines.size();++lineIndex) {
        const auto &line=sourceLines[lineIndex];
        const auto fields=words(line);
        if(fields.isEmpty()) continue;
        const auto first=fields[0].first.toLower();
        if(section==Read) continue;
        if(section==Header && pending!=Pending::None) {
            // V08-03: further lines of a period matrix, until N x N values.
            if(pending==Pending::Periods) {
                static const QSet<QByteArray> sections={"vertices","edges","faces","facets","bodies","read"};
                if(!sections.contains(first)) {
                    const int next=readPeriodWords(line,fields,0);
                    addLink(result,file,result.document.authorId,line.begin,line.contentEnd,"continuation");
                    const int n=result.document.settings.spaceDimension;
                    if(periodValues()==n*n) {
                        if(next<fields.size()) issue(result,file,"period_count","Text follows the "+
                            QString::number(n*n)+" period values",fields[next].second.first,result.document.authorId);
                        closePending();
                    }
                    continue;
                }
            }
            if(pending==Pending::Constraint && pendingFormula) {
                int at=-1;
                if(first=="formula:" || first=="function:") at=1;
                else if((first=="formula" || first=="function") && fields.size()>1 &&
                        fields[1].first==":") at=2;
                if(at>=0 && at<fields.size()) {
                    auto &item=result.document.constraints[pendingIndex];
                    const auto begin=fields[at].second.first,end=codeEnd(line);
                    item.formula=codeText(line,begin,end);
                    addLink(result,file,item.authorId,line.begin,line.contentEnd,"continuation");
                    addLink(result,file,item.authorId,begin,end,"formula");
                    pendingFormula=false;
                    continue;
                }
            }
            if(pending==Pending::Boundary) {
                auto &item=result.document.boundaries[pendingIndex];
                static const QRegularExpression componentWord("^x([1-9][0-9]*)(:?)$",
                    QRegularExpression::CaseInsensitiveOption);
                const auto match=componentWord.match(QString::fromUtf8(fields[0].first));
                int at=-1;
                if(match.hasMatch() && match.captured(1).toInt()==item.components.size()+1) {
                    if(!match.captured(2).isEmpty()) at=1;
                    else if(fields.size()>1 && fields[1].first==":") at=2;
                }
                if(at>=0 && at<fields.size()) {
                    const auto begin=fields[at].second.first,end=codeEnd(line);
                    const auto axis=QString::number(item.components.size());
                    item.components.append(codeText(line,begin,end));
                    addLink(result,file,item.authorId,line.begin,line.contentEnd,"component:"+axis);
                    addLink(result,file,item.authorId,begin,end,"component_formula:"+axis);
                    continue;
                }
            }
            // V08-01: integrand, component and further method lines of a
            // quantity or instance.  A line the importer does not convert is
            // kept as exact labelled source of the declaration's family.
            if(pending==Pending::Quantity || pending==Pending::Instance) {
                if(componentLine(line,fields)) continue;
                const auto word=fields[0].first.toLower();
                if(attributeWords.contains(word)) {
                    int n=0;
                    const int status=pending==Pending::Instance?readInstanceWords(line,fields,n)
                                                               :readQuantityWords(line,fields,n);
                    if(status==1) {
                        addLink(result,file,currentOwner(),line.begin,line.contentEnd,"continuation");
                        continue;
                    }
                    opaque(result,file,line.begin,line.end,pending==Pending::Instance?
                           "Method instance setting not converted in V08-01":
                           "Quantity setting not converted in V08-01 (function, lagrange_multiplier, "
                           "element_modulus)",pending==Pending::Instance?"data.methods":"data.quantities");
                    continue;
                }
            }
            if(pending==Pending::Opaque) {
                const auto word=fields[0].first.toLower();
                if(attributeWords.contains(word) || componentWord.match(QString::fromUtf8(fields[0].first)).hasMatch()) {
                    opaque(result,file,line.begin,line.end,"Continuation of a declaration kept as source",
                           opaqueCoverage);
                    continue;
                }
            }
            // Energy and content integrands belong to the declaration above
            // but are not visual yet: they stay exact opaque source (V07a).
            static const QRegularExpression integrand(
                "^(energy|content|e[1-9]|c[1-9])(:|$)",QRegularExpression::CaseInsensitiveOption);
            if(integrand.match(QString::fromUtf8(fields[0].first)).hasMatch()) {
                opaque(result,file,line.begin,line.end,pending==Pending::Constraint?
                       "Constraint energy/content integrand (not visually editable; V07a)":
                       "Boundary energy/content integrand (not visually editable; V07a)",
                       pending==Pending::Constraint?"data.constraints":"data.boundaries");
                continue;
            }
            closePending();
        }
        if(first=="read") {
            section=Read;
            opaque(result,file,line.begin,file.bytes.size(),"Startup/read program (not visually editable)",
                   "data.startup_program");
            continue;
        }
        if(first=="vertices" || first=="edges" || first=="faces" || first=="facets" ||
           first=="bodies") {
            closePending();
            section=first=="vertices"?Vertices:first=="edges"?Edges:
                    (first=="faces"||first=="facets")?Facets:Bodies;
            continue;
        }
        // V08-03: a #define macro line (fe/symtest.fe puts them between the
        // vertices and edges) is lexer input, kept as exact labelled source.
        if(first=="#define" || (first=="#" && fields.size()>1 && fields[1].first.toLower()=="define")) {
            opaque(result,file,line.begin,line.end,"Macro definition (#define; not visually editable, V12)",
                   "data.macros");
            continue;
        }
        if(first=="#include" || (first=="#" && fields.size()>1 &&
                                 fields[1].first.toLower()=="include")) {
            int value=first=="#include"?1:2;
            if(value>=fields.size() || fields[value].first.size()<2 ||
               !fields[value].first.startsWith('"') || !fields[value].first.endsWith('"')) {
                issue(result,file,"invalid_include","Include needs a double-quoted file name",
                      fields[0].second.first);
                continue;
            }
            const auto spelling=QString::fromUtf8(fields[value].first.mid(1,
                fields[value].first.size()-2));
            const auto base=file.path.isEmpty()?QDir::currentPath():QFileInfo(file.path).absolutePath();
            const auto beside=QFileInfo(QDir(base).filePath(spelling)).absoluteFilePath();
            const auto working=QFileInfo(QDir::current().filePath(spelling)).absoluteFilePath();
            IncludeReference reference;
            if(previousIncludes) for(const auto &old:*previousIncludes)
                if(old.spelling==spelling) { reference=old; break; }
            if(reference.authorId.isEmpty()) reference.authorId=newAuthorId();
            if(reference.referencedFileId.isEmpty()) reference.referencedFileId=newAuthorId();
            reference.sourceFileId=file.authorId; reference.spelling=spelling;
            reference.resolvedPath=QFileInfo::exists(beside)?beside:working;
            reference.source=link(file,fields[0].second.first,fields[value].second.second,"primary");
            result.includes.append(reference); result.links[reference.authorId].append(reference.source);
            continue;
        }
        if(section==Header) {
            // V08-02: representation, element order and integration orders,
            // each mapped to its own setting field.
            auto &settings=result.document.settings;
            auto settingLink=[&](int index,const QString &role) {
                addLink(result,file,result.document.authorId,fields[index].second.first,
                        fields[index].second.second,role);
            };
            if(first=="soapfilm" || first=="string") {
                settings.representation=QString::fromLatin1(first); settingLink(0,"representation"); continue;
            }
            // V08-04: simplex_representation and surface_dimension, in either
            // order.  Without simplex, surface_dimension 1 is a string model
            // (src/lexinit.c) and 2 is the soap film default.
            if(first=="simplex_representation" && fields.size()==1) {
                settings.representation="simplex"; settingLink(0,"representation"); continue;
            }
            if(first=="surface_dimension" && fields.size()==2) {
                bool ok=false; const int dimension=fields[1].first.toInt(&ok);
                if(!ok) issue(result,file,"surface_dimension","surface_dimension needs an integer (engine error 1063)",
                              fields[1].second.first);
                else if(settings.representation!="simplex" && dimension==1) settings.representation="string";
                else settings.surfaceDimension=dimension;
                settingLink(1,"surface_dimension");
                continue;
            }
            if(first=="linear" || first=="quadratic") {
                settings.order=QString::fromLatin1(first); settings.lagrangeOrder=0;
                settingLink(0,"order"); continue;
            }
            if(first=="lagrange" && fields.size()==1) {
                settings.order="lagrange"; settings.lagrangeOrder=1; settingLink(0,"order"); continue;
            }
            if(first=="lagrange_order" && fields.size()==2) {
                bool ok=false; const int order=fields[1].first.toInt(&ok);
                if(!ok) issue(result,file,"lagrange_order","lagrange_order needs an integer (engine error 2100)",
                              fields[1].second.first);
                else { settings.order="lagrange"; settings.lagrangeOrder=order; settingLink(1,"lagrange_order"); }
                continue;
            }
            if((first=="integral_order" || first=="integral_order_1d" || first=="integral_order_2d") &&
                    fields.size()==2) {
                const auto value=QString::fromLatin1(fields[1].first);
                if(first=="integral_order") settings.integralOrder=value;
                else if(first=="integral_order_1d") settings.integralOrder1D=value;
                else settings.integralOrder2D=value;
                settingLink(1,QString::fromLatin1(first));
                continue;
            }
            // V08-03: torus, torus_filled, symmetry_group "name" and the
            // period matrices.
            if((first=="torus" || first=="torus_filled") && fields.size()==1) {
                settings.periodic=QString::fromLatin1(first); settingLink(0,"periodic"); continue;
            }
            if(first=="symmetry_group" && fields.size()==2 && fields[1].first.size()>=2 &&
                    fields[1].first.startsWith('"') && fields[1].first.endsWith('"')) {
                settings.symmetryGroup=QString::fromUtf8(fields[1].first.mid(1,fields[1].first.size()-2));
                addLink(result,file,result.document.authorId,fields[1].second.first+1,fields[1].second.second-1,
                        "symmetry_group");
                continue;
            }
            if(first=="periods" || first=="torus_periods" || first=="display_periods") {
                periodField=first=="display_periods"?"display_period":"period";
                periodMatrix().clear();
                pending=Pending::Periods; pendingOffset=line.begin;
                addLink(result,file,result.document.authorId,line.begin,line.contentEnd,
                        first=="display_periods"?"display_periods":"periods");
                const int next=readPeriodWords(line,fields,1);
                const int n=result.document.settings.spaceDimension;
                if(periodValues()==n*n) {
                    if(next<fields.size()) issue(result,file,"period_count","Text follows the "+
                        QString::number(n*n)+" period values",fields[next].second.first,result.document.authorId);
                    closePending();
                }
                continue;
            }
            if(first=="space_dimension" && fields.size()==2) {
                bool ok=false; const int dimension=fields[1].first.toInt(&ok);
                if(ok) result.document.settings.spaceDimension=dimension;
                else issue(result,file,"invalid_dimension","Space dimension must be an integer",
                           fields[1].second.first);
                continue;
            }
            if((first=="parameter" || first=="optimizing_parameter") && fields.size()>=4 &&
               fields[2].first=="=") {
                Parameter item;
                item.name=QString::fromUtf8(fields[1].first);
                item.authorId=idFor(line,"parameter",item.name);
                item.optimizing=first=="optimizing_parameter";
                int end=fields.size(),delta=-1,scale=-1;
                for(int n=3;n<fields.size();++n) {
                    const auto word=fields[n].first.toLower();
                    if(word=="pdelta" && n+2<fields.size() && fields[n+1].first=="=") delta=n;
                    if(word=="pscale" && n+2<fields.size() && fields[n+1].first=="=") scale=n;
                }
                end=qMin(delta<0?end:delta,scale<0?end:scale);
                item.value=QString::fromUtf8(file.bytes.mid(fields[3].second.first,
                    fields[end-1].second.second-fields[3].second.first)).trimmed();
                if(delta>=0) item.delta=QString::fromUtf8(fields[delta+2].first);
                if(scale>=0) item.scale=QString::fromUtf8(fields[scale+2].first);
                result.document.parameters.append(item);
                addLink(result,file,item.authorId,line.begin,line.contentEnd,"primary");
                addLink(result,file,item.authorId,fields[3].second.first,fields[end-1].second.second,"value");
                continue;
            }
            if(first=="constraint" && fields.size()>=2) {
                static const QSet<QByteArray> flagWords={"convex","nonnegative","nonpositive",
                                                         "nonwall","global"};
                int formula=-1,n=2;
                while(n<fields.size() && flagWords.contains(fields[n].first.toLower())) ++n;
                if(n<fields.size()) {
                    const auto word=fields[n].first.toLower();
                    if(word=="formula:" || word=="function:") formula=n+1;
                    else if((word=="formula" || word=="function") && n+1<fields.size() &&
                            fields[n+1].first==":") formula=n+2;
                }
                if(n==fields.size() || (formula>=0 && formula<fields.size())) {
                    Constraint item;
                    item.sourceLabel=QString::fromUtf8(fields[1].first);
                    item.authorId=idFor(line,"constraint",item.sourceLabel);
                    for(int k=2;k<n;++k) {
                        const auto flag=fields[k].first.toLower();
                        item.convex|=flag=="convex"; item.nonnegative|=flag=="nonnegative";
                        item.nonpositive|=flag=="nonpositive"; item.nonwall|=flag=="nonwall";
                        item.global|=flag=="global";
                    }
                    addLink(result,file,item.authorId,line.begin,line.contentEnd,"primary");
                    if(formula>=0) {
                        const auto begin=fields[formula].second.first,end=codeEnd(line);
                        item.formula=codeText(line,begin,end);
                        addLink(result,file,item.authorId,begin,end,"formula");
                    }
                    result.document.constraints.append(item); constraintIds.insert(item.sourceLabel,item.authorId);
                    pending=Pending::Constraint; pendingIndex=result.document.constraints.size()-1;
                    pendingFormula=formula<0; pendingOffset=line.begin;
                    continue;
                }
            }
            if(first=="boundary" && fields.size()>=4 && fields[2].first.toLower()=="parameters") {
                static const QSet<QByteArray> flagWords={"convex","nonwall"};
                bool ok=false;
                const int count=QString::fromLatin1(fields[3].first).toInt(&ok);
                int n=4;
                while(n<fields.size() && flagWords.contains(fields[n].first.toLower())) ++n;
                if(ok && n==fields.size()) {
                    Boundary item;
                    item.sourceLabel=QString::fromUtf8(fields[1].first);
                    item.authorId=idFor(line,"boundary",item.sourceLabel);
                    item.parameterCount=count;
                    for(int k=4;k<n;++k) {
                        const auto flag=fields[k].first.toLower();
                        item.convex|=flag=="convex"; item.nonwall|=flag=="nonwall";
                    }
                    addLink(result,file,item.authorId,line.begin,line.contentEnd,"primary");
                    addLink(result,file,item.authorId,fields[3].second.first,fields[3].second.second,
                            "parameter_count");
                    result.document.boundaries.append(item); boundaryIds.insert(item.sourceLabel,item.authorId);
                    pending=Pending::Boundary; pendingIndex=result.document.boundaries.size()-1;
                    pendingOffset=line.begin;
                    continue;
                }
            }
            if(first=="method_instance" && fields.size()>=4 && fields[2].first.toLower()=="method") {
                MethodInstance item;
                item.name=QString::fromUtf8(fields[1].first);
                item.authorId=idFor(line,"method_instance",item.name);
                item.method=QString::fromUtf8(fields[3].first);
                result.document.methodInstances.append(item);
                pending=Pending::Instance; pendingIndex=result.document.methodInstances.size()-1;
                pendingMethod=-1; integrandKind.clear(); pendingOffset=line.begin;
                addLink(result,file,item.authorId,line.begin,line.contentEnd,"primary");
                addLink(result,file,item.authorId,fields[1].second.first,fields[1].second.second,"name");
                addLink(result,file,item.authorId,fields[3].second.first,fields[3].second.second,"method");
                int n=4;
                if(readInstanceWords(line,fields,n)==1) {
                    instanceIds.insert(item.name.toLower(),item.authorId);
                    continue;
                }
                result.links.remove(item.authorId);
                result.document.methodInstances.removeLast();
                keepOpaque(line,"Method instance with syntax not converted in V08-01 (element_modulus, "
                           "integrand on the keyword line)","data.methods");
                continue;
            }
            if(first=="quantity" && fields.size()>=3) {
                static const QSet<QByteArray> roles={"energy","fixed","conserved","info_only"};
                const auto role=fields[2].first.toLower();
                if(roles.contains(role)) {
                    Quantity item;
                    item.name=QString::fromUtf8(fields[1].first);
                    item.authorId=idFor(line,"quantity",item.name);
                    item.role=QString::fromLatin1(role);
                    addLink(result,file,item.authorId,line.begin,line.contentEnd,"primary");
                    addLink(result,file,item.authorId,fields[1].second.first,fields[1].second.second,"name");
                    addLink(result,file,item.authorId,fields[2].second.first,fields[2].second.second,"role");
                    int n=3; bool converted=true;
                    if(role=="fixed") {
                        if(n<fields.size() && fields[n].first=="=") {
                            ++n; converted=valueAt(line,fields,n,item.target,item.authorId,"target");
                        } else converted=false;
                    }
                    result.document.quantities.append(item);
                    pending=Pending::Quantity; pendingIndex=result.document.quantities.size()-1;
                    pendingMethod=-1; integrandKind.clear(); pendingOffset=line.begin;
                    if(converted) converted=readQuantityWords(line,fields,n)==1;
                    if(converted) {
                        quantityIds.insert(item.name.toLower(),item.authorId);
                        continue;
                    }
                    result.links.remove(item.authorId);
                    result.document.quantities.removeLast();
                    keepOpaque(line,"Quantity declaration with syntax not converted in V08-01 (function, "
                               "lagrange_multiplier, element_modulus)","data.quantities");
                    continue;
                }
            }
            unconvertedHeader=headerCoverage(first,unconvertedHeader);
            opaque(result,file,line.begin,line.end,"Unsupported datafile header syntax",
                   unconvertedHeader);
            continue;
        }

        // V08-02: a Lagrange datafile's edge and facet lines carry every
        // interpolation point (and facets a `vertices` list; bodies name those
        // facets).  Generated and imported Lagrange point lists are card
        // V08-02a, so these lines stay exact labelled source rather than being
        // read as linear elements.
        if(result.document.settings.order=="lagrange" && (section==Edges || section==Facets || section==Bodies)) {
            opaque(result,file,line.begin,line.end,"Lagrange element point list (card V08-02a; not visually "
                   "editable)","data.model_order");
            continue;
        }
        if(!positiveLabel(fields[0].first)) {
            issue(result,file,"invalid_element","Expected a positive element label",
                  fields[0].second.first);
            continue;
        }
        const QString label=QString::fromLatin1(fields[0].first);
        if(section==Vertices) {
            // Values are coordinates, or boundary parameter values when the
            // line names a boundary.  A parenthesized value may contain spaces.
            int boundaryAt=-1;
            for(int n=1;n<fields.size();++n)
                if(fields[n].first.toLower()=="boundary") { boundaryAt=n; break; }
            const int wanted=boundaryAt>0?std::numeric_limits<int>::max()
                                          :result.document.settings.spaceDimension;
            QVector<QPair<qsizetype,qsizetype>> values;
            int n=1;
            while(n<fields.size() && values.size()<wanted && !elementPropertyWord(fields[n].first) &&
                  !quantityName(fields[n].first)) {
                int depth=0;
                auto count=[&](const QByteArray &text) {
                    for(const char ch: text) { if(ch=='(') ++depth; else if(ch==')') --depth; }
                };
                const auto begin=fields[n].second.first; auto end=fields[n].second.second;
                count(fields[n].first); ++n;
                while(depth>0 && n<fields.size()) { count(fields[n].first); end=fields[n].second.second; ++n; }
                values.append({begin,end});
            }
            if(boundaryAt<0 && values.size()<result.document.settings.spaceDimension) {
                issue(result,file,"invalid_vertex","Vertex "+label+" needs "+
                      QString::number(result.document.settings.spaceDimension)+" coordinates",line.begin);
                continue;
            }
            Vertex item; item.authorId=idFor(line,"vertex",label); item.sourceLabel=label;
            const QString role=boundaryAt>0?"boundary_parameter:":"coordinate:";
            for(int k=0;k<values.size();++k) {
                item.coordinates.append(codeText(line,values[k].first,values[k].second));
                addLink(result,file,item.authorId,values[k].first,values[k].second,role+QString::number(k));
            }
            bool supported=true;
            const int properties=n;
            for(;n<fields.size();++n) {
                const auto property=fields[n].first.toLower();
                if(property=="fixed") item.properties.fixed=true;
                else if(property=="no_refine") item.properties.noRefine=true;
                else if((property=="constraint" || property=="constraints") && n+1<fields.size() &&
                        isDeclarationWord(constraintIds,fields[n+1].first)) {
                    while(n+1<fields.size() && isDeclarationWord(constraintIds,fields[n+1].first)) {
                        const auto id=declarationReference(constraintIds,fields[++n].first);
                        if(id.isEmpty()) issue(result,file,"missing_reference","Vertex "+label+
                            " references an unknown constraint",fields[n].second.first,item.authorId);
                        else item.properties.constraints.append(id);
                    }
                } else if(property=="boundary" && n+1<fields.size()) {
                    const auto id=declarationReference(boundaryIds,fields[++n].first);
                    if(id.isEmpty()) issue(result,file,"missing_reference","Vertex "+label+
                        " references an unknown boundary",fields[n].second.first,item.authorId);
                    else item.properties.boundary=id;
                } else if(quantityWord(fields,n,item.properties)) {
                } else { supported=false; break; }
            }
            result.document.vertices.append(item); vertexIds.insert(label,item.authorId);
            addLink(result,file,item.authorId,line.begin,line.contentEnd,"primary");
            if(!supported) opaque(result,file,fields[properties].second.first,line.end,
                "Unsupported vertex properties (not visually editable)","data.element_qualifiers");
        } else if(section==Edges) {
            if(fields.size()<3 || !positiveLabel(fields[1].first) || !positiveLabel(fields[2].first)) {
                issue(result,file,"invalid_edge","Edge "+label+" needs two positive vertex labels",line.begin);
                continue;
            }
            Edge item; item.authorId=idFor(line,"edge",label); item.sourceLabel=label;
            bool supported=true;
            int propertiesAt=3;
            QString midpointLabel;
            if(result.document.settings.order=="quadratic" && fields.size()>3 && positiveLabel(fields[3].first)) {
                midpointLabel=QString::fromLatin1(fields[3].first);
                addLink(result,file,item.authorId,fields[3].second.first,fields[3].second.second,"midpoint");
                propertiesAt=4;
            }
            // V08-03: a torus edge's `* + -` wrap symbols follow its vertices,
            // one per axis; `**` is two symbols as the lexer reads it.  Each
            // symbol is linked as wrap:axis.  No crossing is stored as empty.
            if(!result.document.settings.periodic.isEmpty()) {
                static const QRegularExpression symbols("^[-+*]+$");
                const int dimension=result.document.settings.spaceDimension;
                QVector<int> wrap;
                while(propertiesAt<fields.size() && wrap.size()<dimension &&
                      symbols.match(QString::fromLatin1(fields[propertiesAt].first)).hasMatch()) {
                    const auto &word=fields[propertiesAt];
                    for(int c=0;c<word.first.size() && wrap.size()<dimension;++c) {
                        addLink(result,file,item.authorId,word.second.first+c,word.second.first+c+1,
                                "wrap:"+QString::number(wrap.size()));
                        wrap.append(word.first[c]=='+'?1:word.first[c]=='-'?-1:0);
                    }
                    ++propertiesAt;
                }
                if(!wrap.isEmpty() && wrap.size()!=dimension)
                    issue(result,file,"wrap_count","Edge "+label+" lists "+QString::number(wrap.size())+
                          " wrap symbol(s); a "+QString::number(dimension)+"-dimensional torus reads one per axis",
                          line.begin,item.authorId);
                if(std::any_of(wrap.cbegin(),wrap.cend(),[](int value) { return value!=0; })) item.wrap=wrap;
            }
            for(int n=propertiesAt;n<fields.size();++n) {
                const auto property=fields[n].first.toLower();
                if(property=="wrap" && n+1<fields.size()) {
                    item.wrapCode=codeText(line,fields[n+1].second.first,fields[n+1].second.second);
                    addLink(result,file,item.authorId,fields[n+1].second.first,fields[n+1].second.second,"wrap_code");
                    ++n;
                } else if(property=="fixed") item.properties.fixed=true;
                else if(property=="no_refine") item.properties.noRefine=true;
                else if((property=="constraint" || property=="constraints") && n+1<fields.size() &&
                        isDeclarationWord(constraintIds,fields[n+1].first)) {
                    while(n+1<fields.size() && isDeclarationWord(constraintIds,fields[n+1].first)) {
                        const auto id=declarationReference(constraintIds,fields[++n].first);
                        if(id.isEmpty()) issue(result,file,"missing_reference","Edge "+label+
                            " references an unknown constraint",fields[n].second.first,item.authorId);
                        else item.properties.constraints.append(id);
                    }
                } else if(property=="boundary" && n+1<fields.size()) {
                    const auto id=declarationReference(boundaryIds,fields[++n].first);
                    if(id.isEmpty()) issue(result,file,"missing_reference","Edge "+label+
                        " references an unknown boundary",fields[n].second.first,item.authorId);
                    else item.properties.boundary=id;
                } else if(quantityWord(fields,n,item.properties)) {
                } else supported=false;
            }
            result.document.edges.append(item); edgeIds.insert(label,item.authorId);
            pendingEdges.append({int(result.document.edges.size()-1),QString::fromLatin1(fields[1].first),
                QString::fromLatin1(fields[2].first),line.begin,midpointLabel});
            addLink(result,file,item.authorId,line.begin,line.contentEnd,"primary");
            if(!supported) opaque(result,file,fields[propertiesAt].second.first,line.end,
                "Unsupported edge properties (not visually editable)",
                "data.element_qualifiers");
        } else if(section==Facets && result.document.settings.representation=="simplex") {
            // V08-04: a simplex facet is its vertex labels in order, each
            // linked as vertex:k; properties follow as for any facet.
            Facet item; item.authorId=idFor(line,"facet",label); item.sourceLabel=label;
            PendingSimplex pending{int(result.document.facets.size()),{},line.begin};
            int n=1;
            while(n<fields.size() && positiveLabel(fields[n].first)) {
                addLink(result,file,item.authorId,fields[n].second.first,fields[n].second.second,
                        "vertex:"+QString::number(pending.labels.size()));
                pending.labels.append(QString::fromLatin1(fields[n].first)); ++n;
            }
            bool supported=true;
            for(int property=n;property<fields.size();++property) {
                const auto word=fields[property].first.toLower();
                if(word=="fixed") item.properties.fixed=true;
                else if(word=="no_refine") item.properties.noRefine=true;
                else if((word=="constraint" || word=="constraints") && property+1<fields.size() &&
                        isDeclarationWord(constraintIds,fields[property+1].first)) {
                    while(property+1<fields.size() && isDeclarationWord(constraintIds,fields[property+1].first)) {
                        const auto id=declarationReference(constraintIds,fields[++property].first);
                        if(id.isEmpty()) issue(result,file,"missing_reference","Facet "+label+
                            " references an unknown constraint",fields[property].second.first,item.authorId);
                        else item.properties.constraints.append(id);
                    }
                } else if(quantityWord(fields,property,item.properties)) {
                } else supported=false;
            }
            result.document.facets.append(item); facetIds.insert(label,item.authorId); pendingSimplices.append(pending);
            addLink(result,file,item.authorId,line.begin,line.contentEnd,"primary");
            if(!supported) opaque(result,file,fields[n].second.first,line.end,
                "Unsupported facet properties (not visually editable)","data.element_qualifiers");
        } else if(section==Facets) {
            PendingFacet pending{int(result.document.facets.size()),{},line.begin};
            int n=1;
            while(n<fields.size() && signedLabel(fields[n].first)) {
                const auto text=QString::fromLatin1(fields[n].first);
                pending.refs.append({text.startsWith('-')?text.mid(1):text,text.startsWith('-')}); ++n;
            }
            // A string model's facet may be bounded by any number of edges.
            const int fewest=result.document.settings.representation=="string"?1:3;
            if(pending.refs.size()<fewest) {
                issue(result,file,"invalid_facet","Facet "+label+" needs at least "+
                      QString(fewest==1?"one edge label":"three edge labels"),line.begin);
                continue;
            }
            Facet item; item.authorId=idFor(line,"facet",label); item.sourceLabel=label;
            bool supported=true;
            for(int property=n;property<fields.size();++property) {
                const auto word=fields[property].first.toLower();
                if(word=="fixed") item.properties.fixed=true;
                else if(word=="no_refine") item.properties.noRefine=true;
                else if((word=="constraint" || word=="constraints") && property+1<fields.size() &&
                        isDeclarationWord(constraintIds,fields[property+1].first)) {
                    while(property+1<fields.size() && isDeclarationWord(constraintIds,fields[property+1].first)) {
                        const auto id=declarationReference(constraintIds,fields[++property].first);
                        if(id.isEmpty()) issue(result,file,"missing_reference","Facet "+label+
                            " references an unknown constraint",fields[property].second.first,item.authorId);
                        else item.properties.constraints.append(id);
                    }
                } else if(word=="boundary" && property+1<fields.size()) {
                    const auto id=declarationReference(boundaryIds,fields[++property].first);
                    if(id.isEmpty()) issue(result,file,"missing_reference","Facet "+label+
                        " references an unknown boundary",fields[property].second.first,item.authorId);
                    else item.properties.boundary=id;
                } else if(quantityWord(fields,property,item.properties)) {
                } else supported=false;
            }
            result.document.facets.append(item); facetIds.insert(label,item.authorId); pendingFacets.append(pending);
            addLink(result,file,item.authorId,line.begin,line.contentEnd,"primary");
            if(!supported) opaque(result,file,fields[n].second.first,line.end,
                "Unsupported facet properties (not visually editable)",
                "data.element_qualifiers");
        } else if(section==Bodies) {
            PendingBody pending{int(result.document.bodies.size()),{},line.begin};
            int n=1;
            while(n<fields.size() && signedLabel(fields[n].first)) {
                const auto text=QString::fromLatin1(fields[n].first);
                pending.refs.append({text.startsWith('-')?text.mid(1):text,text.startsWith('-')}); ++n;
            }
            const int fewest=result.document.settings.representation=="soapfilm"?4:1;
            if(pending.refs.size()<fewest) {
                issue(result,file,"invalid_body","Body "+label+" needs at least "+
                      QString(fewest==1?"one facet label":"four facet labels"),line.begin);
                continue;
            }
            Body item; item.authorId=idFor(line,"body",label); item.sourceLabel=label;
            while(n<fields.size()) {
                const auto property=fields[n].first.toLower();
                if((property=="volume" || property=="density") && n+1<fields.size()) {
                    if(property=="volume") {
                        item.targetVolume=QString::fromUtf8(fields[n+1].first);
                        addLink(result,file,item.authorId,fields[n+1].second.first,fields[n+1].second.second,"volume");
                    }
                    else item.density=QString::fromUtf8(fields[n+1].first);
                    n+=2;
                } else {
                    opaque(result,file,fields[n].second.first,line.end,
                        "Unsupported body properties (not visually editable)","data.element_qualifiers");
                    break;
                }
            }
            result.document.bodies.append(item); pendingBodies.append(pending);
            addLink(result,file,item.authorId,line.begin,line.contentEnd,"primary");
        }
    }

    closePending();
    for(const auto &pending:pendingEdges) {
        auto &edge=result.document.edges[pending.index];
        edge.tail=vertexIds.value(pending.tail); edge.head=vertexIds.value(pending.head);
        if(edge.tail.isEmpty() || edge.head.isEmpty()) issue(result,file,"missing_reference",
            "Edge "+edge.sourceLabel+" references a missing vertex",pending.offset,edge.authorId);
        if(!pending.midpoint.isEmpty()) {
            edge.midpoint=vertexIds.value(pending.midpoint);
            if(edge.midpoint.isEmpty()) issue(result,file,"missing_reference","Edge "+edge.sourceLabel+
                " midpoint references missing vertex "+pending.midpoint,pending.offset,edge.authorId);
        }
    }
    for(const auto &pending:pendingFacets) {
        auto &facet=result.document.facets[pending.index];
        for(const auto &reference:pending.refs) {
            const auto id=edgeIds.value(reference.first);
            if(id.isEmpty()) issue(result,file,"missing_reference","Facet "+facet.sourceLabel+
                " references missing edge "+reference.first,pending.offset,facet.authorId);
            else facet.boundary.append({id,reference.second});
        }
    }
    for(const auto &pending:pendingSimplices) {
        auto &facet=result.document.facets[pending.index];
        for(const auto &label:pending.labels) {
            const auto id=vertexIds.value(label);
            if(id.isEmpty()) issue(result,file,"missing_reference","Facet "+facet.sourceLabel+
                " references missing vertex "+label,pending.offset,facet.authorId);
            else facet.vertices.append(id);
        }
    }
    for(const auto &pending:pendingBodies) {
        auto &body=result.document.bodies[pending.index];
        for(const auto &reference:pending.refs) {
            const auto id=facetIds.value(reference.first);
            if(id.isEmpty()) issue(result,file,"missing_reference","Body "+body.sourceLabel+
                " references missing facet "+reference.first,pending.offset,body.authorId);
            else body.boundary.append({id,reference.second});
        }
    }
    if(previousOpaque) {
        QSet<AuthorId> retained;
        for(auto &region:result.opaque) for(const auto &old:*previousOpaque)
            if(!retained.contains(old.authorId) && old.coverageId==region.coverageId &&
               old.label==region.label) {
                result.links.remove(region.authorId);
                region.authorId=old.authorId;
                result.links[region.authorId].append(region.source);
                retained.insert(old.authorId);
                break;
            }
    }
    QByteArray syntaxOnly;
    for(const auto &sourceLine:sourceLines) { syntaxOnly.append(sourceLine.code); syntaxOnly.append('\n'); }
    if(!balancedExpression(syntaxOnly)) issue(result,file,"unbalanced_source",
        "Source has an unbalanced quote, brace, bracket, or parenthesis",file.bytes.size());
    for(const auto &diagnostic:result.document.validate()) {
        if(diagnostic.severity!=Diagnostic::Error) continue;   // warnings are engine-decided
        qsizetype offset=0;
        const auto spans=result.links.value(diagnostic.authorId);
        if(!spans.isEmpty()) offset=spans[0].byteBegin;
        issue(result,file,diagnostic.code,diagnostic.message,offset,diagnostic.authorId);
    }
    return result;
}

} // namespace

SourceDocument SourceDocument::importRoot(const QByteArray &bytes, const QString &path,
                                          const ModelDocument *hint)
{
    SourceDocument result;
    result.root.authorId=newAuthorId();
    result.root.path=path.isEmpty()?QString():QFileInfo(path).absoluteFilePath();
    result.root.generation=1;
    if(hint) result.hint=*hint;
    result.replaceText(bytes);
    result.hint.reset();
    return result;
}

bool SourceDocument::replaceText(const QByteArray &bytes)
{
    root.bytes=bytes;
    ++root.generation;
    root.newline=bytes.contains("\r\n")?"\r\n":"\n";
    root.tokens=tokenize(bytes);
    QStringDecoder decoder(QStringDecoder::Utf8);
    root.text=decoder(bytes);
    root.encoding=decoder.hasError()?"invalid UTF-8":"UTF-8";
    const auto parsed=parse(root,haveValid?&lastValid:hint?&*hint:nullptr,&includeRecords,&opaqueRecords);
    currentDiagnostics=parsed.diagnostics;
    currentValid=currentDiagnostics.isEmpty();
    includeRecords=parsed.includes;
    opaqueRecords=parsed.opaque;
    if(currentValid) {
        lastValid=parsed.document;
        validLinks=parsed.links;
        projectionGeneration=root.generation;
        haveValid=true;
    }
    return currentValid;
}

bool SourceDocument::editVertexCoordinate(const AuthorId &vertexId, int coordinate,
                                          const QByteArray &replacement)
{
    if(!currentValid || projectionGeneration!=root.generation || replacement.isEmpty() ||
       replacement.contains('\n') || replacement.contains('\r')) return false;
    const auto role="coordinate:"+QString::number(coordinate);
    QVector<SourceLink> matches;
    for(const auto &candidate:validLinks.value(vertexId)) if(candidate.role==role) matches.append(candidate);
    if(matches.size()!=1 || matches[0].generation!=root.generation) return false;
    QByteArray candidate=root.bytes;
    candidate.replace(matches[0].byteBegin,matches[0].byteEnd-matches[0].byteBegin,replacement);
    SourceFile trial=root; trial.bytes=candidate; ++trial.generation; trial.tokens=tokenize(candidate);
    QStringDecoder decoder(QStringDecoder::Utf8);
    trial.text=decoder(candidate);
    trial.encoding=decoder.hasError()?"invalid UTF-8":"UTF-8";
    const auto parsed=parse(trial,&lastValid,&includeRecords,&opaqueRecords);
    if(!parsed.diagnostics.isEmpty()) return false;
    root=trial; lastValid=parsed.document; validLinks=parsed.links;
    includeRecords=parsed.includes; opaqueRecords=parsed.opaque;
    currentDiagnostics.clear(); currentValid=true; haveValid=true;
    projectionGeneration=root.generation;
    return true;
}

bool SourceDocument::writeCurrent(const QString &path, QString *error) const
{
    QFile file(path);
    if(!file.open(QIODevice::WriteOnly|QIODevice::Truncate)) {
        if(error) *error=file.errorString();
        return false;
    }
    if(file.write(root.bytes)!=root.bytes.size()) {
        if(error) *error=file.errorString();
        return false;
    }
    return true;
}

MappedDiagnostic SourceDocument::mapDiagnostic(const QString &sourceFile, int line,
                                               int column) const
{
    MappedDiagnostic result;
    if(!sourceFile.isEmpty() && !root.path.isEmpty() &&
       QFileInfo(sourceFile).absoluteFilePath()!=QFileInfo(root.path).absoluteFilePath()) {
        for(const auto &include:includeRecords)
            if(QFileInfo(include.resolvedPath).absoluteFilePath()==QFileInfo(sourceFile).absoluteFilePath()) {
                result.fileId=include.referencedFileId; result.line=line; result.column=column;
                return result;
            }
        return result;
    }
    result.fileId=root.authorId; result.line=qMax(1,line); result.column=qMax(1,column);
    qsizetype offset=0; int current=1;
    while(offset<root.bytes.size() && current<result.line)
        if(root.bytes[offset++]=='\n') ++current;
    offset=qMin(root.bytes.size(),offset+result.column-1); result.byteOffset=offset;
    if(!currentValid || projectionGeneration!=root.generation) return result;
    qsizetype bestSize=std::numeric_limits<qsizetype>::max();
    for(auto it=validLinks.cbegin();it!=validLinks.cend();++it)
        for(const auto &candidate:it.value()) {
            if(candidate.generation!=root.generation || candidate.role!="primary") continue;
            if(offset>=candidate.byteBegin && offset<candidate.byteEnd &&
               candidate.byteEnd-candidate.byteBegin<bestSize) {
                result.authorId=it.key(); bestSize=candidate.byteEnd-candidate.byteBegin;
            }
        }
    if(result.authorId.isEmpty()) {
        qsizetype distance=std::numeric_limits<qsizetype>::max();
        for(auto it=validLinks.cbegin();it!=validLinks.cend();++it)
            for(const auto &candidate:it.value()) {
                if(candidate.generation!=root.generation || candidate.role!="primary") continue;
                const auto value=qAbs(candidate.byteBegin-offset);
                if(value<distance) { distance=value; result.authorId=it.key(); }
            }
        result.approximate=!result.authorId.isEmpty();
    }
    return result;
}

} // namespace Authoring
