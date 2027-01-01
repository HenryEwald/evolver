#include "sourceimport.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>
#include <algorithm>
#include <functional>
#include <limits>

namespace Authoring {

// 21d: every datafile_keywords[] token of src/datafile.lex spelled more than
// one way (the duplicate `global` entry is one spelling).  A colon after a
// keyword is whitespace to the lexer, so `faces:` is another spelling of
// `faces` (canonicalKeyword).  --verify-aliases checks this table against the
// lexer table.  Keywords with one spelling (the integrand keywords, whose
// colon is optional, gauss_curvature and the knot energies) are listed so
// each row names all of its keywords.
const QVector<KeywordAlias> &datafileKeywordAliases()
{
    static const QVector<KeywordAlias> table={
        {"vertices",{"vertex"},"data.aliases","the vertices section"},
        {"edges",{"edge"},"data.aliases","the edges section"},
        {"faces",{"face","facets","facet"},"data.aliases","the faces (facets) section"},
        {"bodies",{"body"},"data.aliases","the bodies section"},
        {"facet_edges",{"facet_edge","facetedges","facetedge"},"data.aliases","facet-edge elements"},
        {"boundary",{"boundaries"},"data.aliases","a parametric boundary"},
        {"constraint",{"constraints"},"data.aliases","a level-set constraint"},
        {"formula",{"function"},"data.aliases","a formula"},
        {"parameter",{"parameters"},"data.aliases","a parameter (boundary parameter count)"},
        {"area_fixed",{"fixed_area"},"data.aliases","fixed area"},
        {"no_display",{"nodisplay"},"data.aliases","not displayed"},
        {"scale",{"pscale"},"data.aliases","a scale factor"},
        // Two tokens, one case of src/lexinit.c; doc/datafile.htm names the pair.
        {"gap_constant",{"spring_constant"},"data.aliases","the gap energy constant"},
        {"density",{"tension"},"data.integrand_aliases","surface tension (density)"},
        {"optimizing_parameter",{"optimising_parameter"},"data.integrand_aliases","an optimizing parameter"},
        {"integral_order",{"integration_order"},"data.integrand_aliases","the integration order"},
        {"integral_order_1d",{"integration_order_1d"},"data.integrand_aliases","the 1D integration order"},
        {"integral_order_2d",{"integration_order_2d"},"data.integrand_aliases","the 2D integration order"},
        {"scalar_integrand",{},"data.integrand_aliases","a scalar integrand"},
        {"vector_integrand",{},"data.integrand_aliases","a vector integrand"},
        {"form_integrand",{},"data.integrand_aliases","a 2-form integrand"},
        {"approximate_curvature",{"approx_curvature"},"data.legacy_energy_aliases","approximate curvature"},
        {"square_curvature",{"squared_curvature"},"data.legacy_energy_aliases","squared mean curvature energy"},
        {"square_gaussian_curvature",{"squared_gaussian_curvature"},"data.legacy_energy_aliases",
         "squared Gaussian curvature energy"},
        {"gauss_curvature",{},"data.legacy_energy_aliases","Gaussian curvature energy"},
        {"insulating_knot_energy",{},"data.legacy_energy_aliases","insulating knot energy"},
        {"conducting_knot_energy",{},"data.legacy_energy_aliases","conducting knot energy"}};
    return table;
}

namespace {

// Lower-case spelling (colon kept) -> index into datafileKeywordAliases().
const QHash<QByteArray,int> &aliasIndex()
{
    static const QHash<QByteArray,int> index=[] {
        QHash<QByteArray,int> result;
        const auto &table=datafileKeywordAliases();
        for(int n=0;n<table.size();++n)
            for(const auto &spelling:table[n].spellings) result.insert(spelling.toLatin1(),n);
        return result;
    }();
    return index;
}

bool sectionKeyword(const QByteArray &canonical)
{
    return canonical=="vertices" || canonical=="edges" || canonical=="faces" || canonical=="bodies";
}

} // namespace

QByteArray canonicalKeyword(const QByteArray &word)
{
    auto lower=word.toLower();
    // Numeric element fields cannot be keyword aliases. Most words in a
    // large mesh are labels or coordinates, so leave the alias table alone.
    if(!lower.isEmpty() && ((lower[0]>='0' && lower[0]<='9') ||
                           lower[0]=='+' || lower[0]=='-' || lower[0]=='.')) return lower;
    const auto &table=datafileKeywordAliases();
    auto found=aliasIndex().constFind(lower);
    if(found!=aliasIndex().cend()) return table[*found].canonical.toLatin1();
    if(lower.size()>1 && lower.endsWith(':')) {
        auto bare=lower.left(lower.size()-1);
        found=aliasIndex().constFind(bare);
        if(found!=aliasIndex().cend()) bare=table[*found].canonical.toLatin1();
        return sectionKeyword(bare)?bare:bare+':';
    }
    return lower;
}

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
    int linkToken=0;   // nearby source links usually name successive fields on one line
    QString identityChange;   // 21b: ambiguous identities, not a diagnostic (the text is valid)
    QVector<AliasSpelling> aliases;   // 21d
    QVector<MacroDefinition> macros;  // 21e
    std::optional<ProgramSection> readSection;
    QVector<StartupReference> startup;
};

bool isSpace(char ch)
{
    return ch==' ' || ch=='\t' || ch=='\r' || ch=='\n' || ch=='\f';
}

QVector<SourceToken> tokenize(const QByteArray &bytes)
{
    QVector<SourceToken> result;
    result.reserve(bytes.size()/6);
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
        // 21c: a backslash that ends a line's code (trailing spaces and tabs
        // allowed, src/datafile.lex L_BACKSLASH) splices the next physical
        // line into this one; its bytes read as whitespace.  Measured on the
        // native engine with LF and CRLF files: `1  0.0 0.0 \` then `  0.5`
        // gives vertex 1 z = 0.5; a backslash ending a // comment splices
        // nothing; a backslash inside a line is error 3659.
        qsizetype end=begin,contentEnd=begin;
        QVector<QPair<qsizetype,qsizetype>> splices;
        // Whether `at` on the physical line starting at `from` is inside a
        // comment or string (the block comment state carries in).
        auto commented=[&](qsizetype from,qsizetype at) {
            bool inBlock=block && splices.isEmpty(),inQuote=quote && splices.isEmpty();
            for(qsizetype n=from;n<at;++n) {
                const char ch=bytes[n],next=n+1<at?bytes[n+1]:'\0';
                if(inBlock) { if(ch=='*' && next=='/') { inBlock=false; ++n; } continue; }
                if(inQuote) { if(ch=='\\') ++n; else if(ch=='"') inQuote=false; continue; }
                if(ch=='"') inQuote=true;
                else if(ch=='/' && next=='/') return true;
                else if(ch=='/' && next=='*') { inBlock=true; ++n; }
            }
            return inBlock || inQuote;
        };
        qsizetype physical=begin;
        for(;;) {
            end=bytes.indexOf('\n',end);
            if(end<0) end=bytes.size(); else ++end;
            contentEnd=end;
            if(contentEnd>begin && bytes[contentEnd-1]=='\n') --contentEnd;
            if(contentEnd>begin && bytes[contentEnd-1]=='\r') --contentEnd;
            qsizetype back=contentEnd;
            while(back>physical && (bytes[back-1]==' ' || bytes[back-1]=='\t')) --back;
            if(back>physical && bytes[back-1]=='\\' && end<bytes.size() && !commented(physical,back-1)) {
                splices.append({back-1,end});
                physical=end;
                continue;
            }
            break;
        }
        QByteArray code=bytes.mid(begin,contentEnd-begin);
        for(const auto &splice:splices)
            for(qsizetype k=splice.first;k<splice.second;++k) code[k-begin]=' ';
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
                std::fill(code.data()+n,code.data()+code.size(),' ');
                break;
            }
            if(ch=='/' && next=='*') {
                code[n]=code[n+1]=' '; ++n; block=true;
                continue;
            }
            if(ch=='\\')
                diagnostics.append({Diagnostic::Error,"illegal_backslash","A backslash that does not end its "
                    "line is refused by the engine (error 3659: backslash is the line continuation character)",
                    fileId,{},begin+n,lineNumber+int(bytes.mid(begin,n).count('\n')),1,false});
        }
        result.append({begin,end,contentEnd,code});
        if(end==bytes.size()) break;
        begin=end; lineNumber+=1+int(splices.size());
    }
    if(block) diagnostics.append({Diagnostic::Error,"unterminated_comment",
        "Unterminated block comment",fileId,{},bytes.size(),lineNumber,1,false});
    if(quote) diagnostics.append({Diagnostic::Error,"unterminated_string",
        "Unterminated string literal",fileId,{},bytes.size(),lineNumber,1,false});
    return result;
}

// 21c: the datafile lexer reads newlines as whitespace; src/lexinit.c starts
// a new element only at a line's leading integer and a declaration reads its
// expression to its end.  Measured on the native engine: `fixed` alone on
// the line after a vertex or edge (even after a comment line) belongs to that
// element, and `parameter xx = 1 +` followed by a line `2` gives xx = 3.  So
// an element line absorbs following lines that do not start with an integer,
// a section keyword or `#`, and a header line whose expression is incomplete
// (open parenthesis or trailing operator) absorbs the next code line.  The
// absorbed bytes stay where they are; the joined code reads them as spaces.
void joinContinuations(QVector<Line> &lines)
{
    auto leadInteger=[](const QByteArray &code) {
        qsizetype at=0;
        while(at<code.size() && (code[at]==' ' || code[at]=='\t')) ++at;
        if(at<code.size() && code[at]=='-') ++at;
        return at<code.size() && code[at]>='0' && code[at]<='9';
    };
    auto firstWord=[](const QByteArray &code) {
        const auto trimmed=code.trimmed();
        qsizetype n=0;
        while(n<trimmed.size() && !isSpace(trimmed[n])) ++n;
        return canonicalKeyword(trimmed.left(n));
    };
    auto incomplete=[](const QByteArray &code) {
        int depth=0;
        for(const char ch:code) { if(ch=='(') ++depth; else if(ch==')') --depth; }
        const auto trimmed=code.trimmed();
        if(depth>0) return true;
        for(const char *tail:{"+","-","*","/","^","=","(",",","&&","||"})
            if(trimmed.endsWith(tail) && !trimmed.endsWith("++") && !trimmed.endsWith("--")) return true;
        return false;
    };
    auto join=[&](int into,int last) {
        auto &target=lines[into];
        QByteArray code(lines[last].contentEnd-target.begin,' ');
        for(int k=into;k<=last;++k)
            for(qsizetype n=0;n<lines[k].code.size();++n) code[lines[k].begin-target.begin+n]=lines[k].code[n];
        target.code=code; target.end=lines[last].end; target.contentEnd=lines[last].contentEnd;
        lines.remove(into+1,last-into);
    };
    bool elements=false;
    int owner=-1;   // the line an element or incomplete declaration continues from
    for(int n=0;n<lines.size();++n) {
        const auto first=firstWord(lines[n].code);
        if(first.isEmpty()) continue;
        if(first=="read") break;
        if(sectionKeyword(first)) { elements=true; owner=-1; continue; }
        if(first.startsWith('#')) { owner=-1; continue; }
        if(elements) {
            if(owner>=0 && !leadInteger(lines[n].code)) {
                join(owner,n); n=owner; continue;
            }
            owner=n;
            continue;
        }
        if(owner>=0) { join(owner,n); n=owner; }
        owner=incomplete(lines[n].code)?n:-1;
    }
}

int tokenAtOrAfter(const QVector<SourceToken> &tokens, qsizetype byte)
{
    // 21ab: tokens tile the text in order, so their ends increase; a binary
    // search keeps an import linear (a scan per link made it quadratic).
    const auto at=std::partition_point(tokens.cbegin(),tokens.cend(),
                                       [&](const SourceToken &token) { return token.byteEnd<=byte; });
    return int(at-tokens.cbegin());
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
    // Most fields and their primary line are only a few tokens apart. Avoid
    // two full binary searches per field; distant or reordered links still
    // use the same binary search and retain the exact token-end convention.
    auto nearby=[&](qsizetype byte) {
        int at=result.linkToken;
        for(int step=0;step<8;++step) {
            if(at>0 && file.tokens[at-1].byteEnd>byte) --at;
            else if(at<file.tokens.size() && file.tokens[at].byteEnd<=byte) ++at;
            else { result.linkToken=at; return at; }
        }
        result.linkToken=tokenAtOrAfter(file.tokens,byte);
        return result.linkToken;
    };
    const int tokenBegin=nearby(begin),tokenEnd=nearby(end);
    auto &spans=result.links[id];
    if(spans.isEmpty()) spans.reserve(6);
    spans.append({file.authorId,begin,end,tokenBegin,tokenEnd,role,file.generation});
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
    if(kind=="attribute") for(const auto &item:previous->attributes)   // 21m
        if(item.name==label) return item.authorId;
    if(kind=="header_array") for(const auto &item:previous->headerArrays)
        if(item.name==label) return item.authorId;
    // 21n: "suppress 1089#0" is the first suppress_warning 1089 line.
    if(kind=="warning") {
        int occurrence=0;
        for(const auto &item:previous->warningControls) {
            const auto key=QString(item.suppress?"suppress ":"unsuppress ")+QString::number(item.number);
            if(label.section('#',0,0)==key && label.section('#',1).toInt()==occurrence++) return item.authorId;
        }
    }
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
    result.reserve(8);
    qsizetype at=0;
    // 21c: commas outside parentheses separate words too (measured:
    // `1  0.0, 0.0, 0.5` and `1  0.0,0.0,0.5` give vertex 1 z = 0.5), while
    // `atan2(y,x)` stays one word.  doc/syntax.htm#whitespace also names
    // semicolons, but measured `2  1.0; 0.0; 0.25` gives vertex 2 z = 0, so
    // a semicolon is not read as whitespace.
    int depth=0;
    auto separator=[&](char ch) { return isSpace(ch) || (depth<=0 && ch==','); };
    while(at<line.code.size()) {
        while(at<line.code.size() && separator(line.code[at])) ++at;
        if(at==line.code.size()) break;
        const auto begin=at;
        if(line.code[at]=='"') {
            ++at;
            while(at<line.code.size()) {
                if(line.code[at]=='\\' && at+1<line.code.size()) { at+=2; continue; }
                if(line.code[at++]=='"') break;
            }
        } else while(at<line.code.size() && !separator(line.code[at])) {
            if(line.code[at]=='(') ++depth; else if(line.code[at]==')') --depth;
            ++at;
        }
        result.append({line.code.mid(begin,at-begin),{line.begin+begin,line.begin+at}});
    }
    return result;
}

bool positiveLabel(const QByteArray &value)
{
    if(value.isEmpty() || value[0]<'1' || value[0]>'9') return false;
    for(int i=1;i<value.size();++i) if(value[i]<'0' || value[i]>'9') return false;
    return true;
}

bool signedLabel(const QByteArray &value)
{
    return positiveLabel(value.startsWith('-')?value.mid(1):value);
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
        "bare","density","color","colour","tag","original","efixed","no_display",
        "hit_partner","volume","energy","content","frontcolor","backcolor",
        "orientation","noncontent","wrap","phase","area_fixed","ignore_constraints",
        "ignore_fixed","opacity","method","lagrange_multiplier","volconst","pressure","actual_volume",
        "quantity","axial_point"};
    return words.contains(canonicalKeyword(word));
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
        {"diffusion","data.evolution_settings"},{"autopop_quartic","data.evolution_settings"},
        {"approximate_curvature","data.legacy_energies"},
        {"define","data.attributes"},
        {"gravity_constant","data.legacy_energies"},{"gravity","data.legacy_energies"},
        {"wulff","data.legacy_energies"},{"surface_energy","data.legacy_energies"},
        {"square_curvature","data.legacy_energies"},{"mean_curvature_integral","data.legacy_energies"},
        {"gauss_curvature","data.legacy_energies"},{"knot_energy","data.legacy_energies"},
        {"square_gaussian_curvature","data.legacy_energies"},{"insulating_knot_energy","data.legacy_energies"},
        {"conducting_knot_energy","data.legacy_energies"},
        {"metric","data.metric"},{"klein_metric","data.metric"},{"conformal_metric","data.metric"},
        {"view_transforms","data.symmetry"},{"view_transform_generators","data.symmetry"},
        {"swap_colors","data.symmetry"},{"symmetric_content","data.element_qualifiers"},
        {"area_fixed","data.element_qualifiers"},
        {"spring_constant","data.physical_settings"},{"gap_constant","data.physical_settings"},
        {"temperature","data.physical_settings"},{"merit_factor","data.physical_settings"},
        {"mobility","data.physical_settings"},{"mobility_tensor","data.physical_settings"},
        {"homothety","data.physical_settings"},{"normal_curvature","data.physical_settings"},
        {"boundary_curvature","data.physical_settings"},{"constraint_tolerance","data.tolerances"},
        {"scale_limit","data.tolerances"},{"suppress_warning","data.warning_control"},
        {"unsuppress_warning","data.warning_control"},{"boundary","data.boundaries"},
        {"constraint","data.constraints"},
        {"area_method_name","data.method_defaults"},{"length_method_name","data.method_defaults"},
        {"volume_method_name","data.method_defaults"},{"hessian_special_normal_vector","data.method_defaults"},
        {"keep_macros","data.macros"},
        {"keep_originals","data.macros"},{"load_library","data.startup_program"},
        {"parameter_file","data.startup_program"},{"view_matrix","data.view"},
        {"clip_coeff","data.view"},{"slice_coeff","data.view"},{"display_origin","data.view"},
        {"high_boundary","data.display_defaults"},{"high_constraint","data.display_defaults"},
        {"zoom_vertex","data.display_defaults"},{"zoom_radius","data.display_defaults"},
        {"interp_bdry_param","data.display_defaults"},{"evolver_version","data.identity_metadata"},
        {"phasefile","data.identity_metadata"},{"total_time","data.identity_metadata"},
        {"parameter","data.parameters"},
        {"optimizing_parameter","data.parameters"},{"quantity","data.quantities"},
        {"method_instance","data.methods"}};
    // 21d: an alias spelling names its canonical keyword's row.
    auto key=canonicalKeyword(first);
    if(key.endsWith(':') && rows.contains(key.left(key.size()-1))) key.chop(1);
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
    joinContinuations(sourceLines);
    // 21a: a `// @author <uuid>` comment ending a line (the canonical emission
    // writes one per declaration and element) names that node's AuthorId, so
    // a saved generated model keeps its identities when it is opened again.
    // Each ID is used once; the previous projection's label match is the
    // fallback.  The document's own ID is a comment line before any code.
    static const QRegularExpression annotation(
        "//\\s*@author\\s+([0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12})\\s*$");
    auto annotated=[&](const Line &line) {
        const QByteArrayView text(file.bytes.constData()+line.begin,line.contentEnd-line.begin);
        const auto marker=text.indexOf("// @author ");
        if(marker>=0 && marker+11+36<=text.size()) {
            const auto id=QString::fromLatin1(text.mid(marker+11,36));
            if(isAuthorId(id) && text.mid(marker+47).trimmed().isEmpty()) return id;
        }
        if(!text.contains("@author"))
            return AuthorId();
        const auto match=annotation.match(QString::fromUtf8(file.bytes.mid(line.begin,line.contentEnd-line.begin)));
        return match.hasMatch()?AuthorId(match.captured(1)):AuthorId();
    };
    if(previous) {
        result.document.vertices.reserve(previous->vertices.size()+1);
        result.document.edges.reserve(previous->edges.size()+1);
        result.links.reserve(previous->vertices.size()+previous->edges.size()+
                             previous->facets.size()+previous->bodies.size()+1);
    }
    QSet<AuthorId> usedIds;
    if(previous) usedIds.reserve(previous->vertices.size()+previous->edges.size()+
                                 previous->facets.size()+previous->bodies.size()+1);
    for(const auto &line:sourceLines) {
        if(!line.code.trimmed().isEmpty()) break;
        const auto id=annotated(line);
        if(!id.isEmpty()) { result.document.authorId=id; break; }
    }
    usedIds.insert(result.document.authorId);
    QHash<QString,AuthorId> previousVertices,previousEdges,previousFacets,previousBodies;
    bool indexedPrevious=false;
    auto indexPrevious=[&]() {
        if(indexedPrevious || !previous) return;
        indexedPrevious=true;
        for(const auto &item:previous->vertices) previousVertices.insert(item.sourceLabel,item.authorId);
        for(const auto &item:previous->edges) previousEdges.insert(item.sourceLabel,item.authorId);
        for(const auto &item:previous->facets) previousFacets.insert(item.sourceLabel,item.authorId);
        for(const auto &item:previous->bodies) previousBodies.insert(item.sourceLabel,item.authorId);
    };
    // 21b: a repeated comment id, or a label whose previous id another node
    // already took, cannot say which node is which; it gets a new id and the
    // import names it (identity_changed) instead of guessing.
    QStringList ambiguous;
    auto idFor=[&](const Line &line,const QString &kind,const QString &label) {
        auto id=annotated(line);
        const bool repeated=!id.isEmpty() && usedIds.contains(id);
        const bool fallback=id.isEmpty() || repeated;
        if(fallback) {
            indexPrevious();
            const auto *labels=kind=="vertex"?&previousVertices:kind=="edge"?&previousEdges:
                               kind=="facet"?&previousFacets:kind=="body"?&previousBodies:nullptr;
            id=labels?labels->value(label):retainedId(previous,kind,label);
            if(id.isEmpty()) id=newAuthorId();
        }
        if(fallback && usedIds.contains(id)) {
            id=newAuthorId();
            ambiguous<<kind+" "+label;
        } else if(repeated) ambiguous<<kind+" "+label+" (its // @author comment repeats another line's)";
        usedIds.insert(id);
        return id;
    };
    addLink(result,file,result.document.authorId,0,file.bytes.size(),QStringLiteral("primary"));
    enum Section { Header, Vertices, Edges, Facets, Bodies, Read } section=Header;
    QHash<QString,AuthorId> vertexIds,edgeIds,facetIds,constraintIds,boundaryIds;
    if(previous) {
        vertexIds.reserve(previous->vertices.size()+1);
        edgeIds.reserve(previous->edges.size()+1);
        facetIds.reserve(previous->facets.size());
    }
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
    // 21p adds Hessian: the cK lines of hessian_special_normal_vector.
    enum class Pending { None, Constraint, Boundary, Quantity, Instance, Opaque, Periods, Hessian, ViewTransforms,
                         Conformal } pending=Pending::None;
    QVector<QVector<QString>> originRows;   // 21u: display_origin while it is read
    int pendingIndex=-1;
    bool pendingFormula=false;
    qsizetype pendingOffset=0;
    int pendingMethod=-1;          // Quantity: index of the inline method being read
    QString integrandKind;         // "vector" or "form" while qK: lines are expected
    QString opaqueCoverage;
    QString periodField;           // Periods: "period" or "display_period"
    int viewExpected=0;
    // 21j: the energy or content block of the constraint or boundary being
    // read ("energy", "content" or empty) and where its keyword line starts.
    QString declarationBlock;
    qsizetype blockOffset=0;
    auto declarationIntegrands=[&]() -> DeclarationIntegrands & {
        return pending==Pending::Constraint?result.document.constraints[pendingIndex].integrands
                                           :result.document.boundaries[pendingIndex].integrands;
    };
    auto declarationOwner=[&]() {
        return pending==Pending::Constraint?result.document.constraints[pendingIndex].authorId
                                           :result.document.boundaries[pendingIndex].authorId;
    };
    auto declarationName=[&]() {
        return pending==Pending::Constraint?"Constraint "+result.document.constraints[pendingIndex].sourceLabel
                                           :"Boundary "+result.document.boundaries[pendingIndex].sourceLabel;
    };
    // A block keyword the engine reads with no component after it is an
    // engine error: energy 3228 (constraint) / 5932 (boundary), content
    // 1696 / 1449 (measured: `energy:` then `vertices` is an invalid datafile).
    auto endBlock=[&]() {
        if(declarationBlock.isEmpty()) return;
        auto &in=declarationIntegrands();
        const bool energy=declarationBlock=="energy";
        if((energy?in.energy:in.content).isEmpty())
            issue(result,file,"missing_integrand",declarationName()+" "+declarationBlock+": lists no "+
                  (energy?"e1":"c1")+" component (engine error "+
                  (pending==Pending::Constraint?(energy?"3228":"1696"):(energy?"5932":"1449"))+")",
                  blockOffset,declarationOwner());
        declarationBlock.clear();
    };
    auto periodMatrix=[&]() -> QVector<QVector<QString>> & {
        auto &mv=result.document.settings.metricView;
        if(periodField=="metric") return mv.metric;
        if(periodField=="view_matrix") return mv.viewMatrix;
        if(periodField=="display_origin") return originRows;
        return periodField=="mobility_tensor"?result.document.settings.mobilityTensor:
            periodField=="display_period"?result.document.settings.displayPeriods:result.document.settings.periods;
    };
    auto periodValues=[&]() {
        int total=0;
        for(const auto &row: periodMatrix()) total+=row.size();
        return total;
    };
    // 21u: a view matrix is (N+1) x (N+1) and display_origin one row of N.
    auto periodWidth=[&]() {
        const int n=result.document.settings.spaceDimension;
        return periodField=="view_matrix"?n+1:n;
    };
    auto periodTotal=[&]() {
        return periodField=="display_origin"?periodWidth():periodWidth()*periodWidth();
    };
    auto closePending=[&]() {
        if(pending==Pending::ViewTransforms &&
           (result.document.settings.viewTransforms.size()!=viewExpected ||
            (!result.document.settings.viewTransforms.isEmpty() &&
             result.document.settings.viewTransforms.last().size()!=result.document.settings.spaceDimension+1)))
            issue(result,file,"view_transform_count","View transform declaration needs "+
                  QString::number(viewExpected)+" complete matrices",pendingOffset,result.document.authorId);
        if(pending==Pending::Periods) {
            const int n=result.document.settings.spaceDimension;
            // 21u: the metric (1072), view matrix (1861) and display origin
            // (3861) name their own engine errors.
            static const QHash<QString,QPair<QString,QString>> named={
                {"period",{"periods","3903"}},{"display_period",{"display_periods","1670"}},
                {"mobility_tensor",{"mobility_tensor","1088"}},{"metric",{"metric","1072"}},
                {"view_matrix",{"view_matrix","1861"}},{"display_origin",{"display_origin","3861"}}};
            const auto name=named.value(periodField,{periodField,"1670"});
            if(periodValues()!=periodTotal())
                issue(result,file,"period_count",name.first+
                      " lists "+QString::number(periodValues())+" value(s); a "+QString::number(n)+
                      "-dimensional model reads "+QString::number(periodTotal())+" (engine error "+
                      name.second+")",pendingOffset,result.document.authorId);
            if(periodField=="display_origin") {
                result.document.settings.metricView.displayOrigin=originRows.value(0);
                originRows.clear();
            }
        }
        if(pending==Pending::Conformal) issue(result,file,"missing_expression",
            "conformal_metric needs a formula (engine error 1071)",pendingOffset,result.document.authorId);
        if(pending==Pending::Constraint || pending==Pending::Boundary) endBlock();
        // 21p: measured, a block with fewer than N components loads, and each
        // use of the missing component is engine warning 1253.
        if(pending==Pending::Hessian) {
            const int n=result.document.settings.spaceDimension;
            const int given=result.document.settings.hessianNormal.size();
            if(given<n)
                issue(result,file,"hessian_normal","hessian_special_normal_vector lists "+QString::number(given)+
                      " of c1..c"+QString::number(n)+"; each use of a missing component is engine warning 1253 "
                      "(measured)",pendingOffset,result.document.authorId);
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
        declarationBlock.clear();
    };
    auto readViewWords=[&](const Line &line,
        const QVector<QPair<QByteArray,QPair<qsizetype,qsizetype>>> &words,int start) {
        auto &settings=result.document.settings;
        const int side=settings.spaceDimension+1;
        int at=start;
        while(at<words.size() && (settings.viewTransforms.size()<viewExpected ||
              (!settings.viewTransforms.isEmpty() &&
               settings.viewTransforms.last().size()<side))) {
            if(settings.viewTransforms.isEmpty() ||
               settings.viewTransforms.last().size()==side) {
                settings.viewTransforms.append(QVector<QVector<QString>>{});
                settings.viewSwapColors.append(false);
                settings.viewTransformColors.append(QString{});
            }
            const int k=settings.viewTransforms.size()-1;
            if(settings.viewTransforms[k].isEmpty() &&
               (words[at].first.toLower()=="swap_colors" || words[at].first.toLower()=="color")) {
                // 21t2: the whole mode (swap_colors, or color and its value)
                // is linked too, so a kept text can change or drop it.
                if(words[at].first.toLower()=="swap_colors") {
                    settings.viewSwapColors[k]=true;
                    addLink(result,file,result.document.authorId,words[at].second.first,
                            words[at].second.second,"view_transform_mode:"+QString::number(k));
                    ++at;
                } else if(at+1<words.size()) {
                    settings.viewTransformColors[k]=QString::fromUtf8(words[at+1].first);
                    addLink(result,file,result.document.authorId,words[at+1].second.first,
                            words[at+1].second.second,"view_transform_color:"+QString::number(k));
                    addLink(result,file,result.document.authorId,words[at].second.first,
                            words[at+1].second.second,"view_transform_mode:"+QString::number(k));
                    at+=2;
                } else break;
            }
            if(at>=words.size()) break;
            QVector<QString> row;
            const int i=settings.viewTransforms[k].size();
            for(int j=0;j<side && at<words.size();++j,++at) {
                row.append(QString::fromUtf8(words[at].first));
                addLink(result,file,result.document.authorId,words[at].second.first,
                        words[at].second.second,"view_transform:"+QString::number(k)+":"+
                        QString::number(i)+":"+QString::number(j));
            }
            if(row.size()!=side) issue(result,file,"view_transform_shape","View transform row needs "+
                QString::number(side)+" values",line.begin,result.document.authorId);
            settings.viewTransforms[k].append(row);
        }
        return at;
    };
    // 21j: one line of a constraint's or boundary's integrands.  The engine
    // takes `energy` / `content` in any case, with or without a colon, and
    // then eK / cK words in order 1, 2, ... (only the first letter and the
    // digit are compared), each followed by an expression to the end of the
    // line; a first component may follow the keyword on its line (all
    // measured).  Returns false for a line that is not one of these.
    static const QRegularExpression integrandComponent("^([ec])([1-9])(:?)$",QRegularExpression::CaseInsensitiveOption);
    auto integrandLine=[&](const Line &line,const QVector<QPair<QByteArray,QPair<qsizetype,qsizetype>>> &w) -> bool {
        auto &in=declarationIntegrands();
        const auto owner=declarationOwner();
        int n=0;
        auto keyword=canonicalKeyword(w[0].first);
        if(keyword.endsWith(':')) keyword.chop(1);
        if(keyword=="energy" || keyword=="content") {
            endBlock();
            auto &list=keyword=="energy"?in.energy:in.content;
            if(!list.isEmpty()) {
                // Measured: a second energy block replaces the first.  The
                // model keeps one block, so the text is refused.
                issue(result,file,"integrand_repeated",declarationName()+" has a second "+QString::fromLatin1(keyword)+
                      " block; the engine keeps only the last one (measured). Remove one of them",line.begin,owner);
                list.clear();
            }
            declarationBlock=QString::fromLatin1(keyword); blockOffset=line.begin;
            addLink(result,file,owner,line.begin,line.contentEnd,declarationBlock);
            n=1;
            if(n<w.size() && w[n].first==":") ++n;
            if(n==w.size()) return true;
        } else if(declarationBlock.isEmpty()) return false;
        const auto match=integrandComponent.match(QString::fromUtf8(w[n].first));
        if(!match.hasMatch()) return false;
        const bool energy=declarationBlock=="energy";
        if(match.captured(1).toLower()!=(energy?"e":"c")) return false;
        auto &list=energy?in.energy:in.content;
        int at=n+1;
        if(match.captured(3).isEmpty() && at<w.size() && w[at].first==":") ++at;
        if(at>=w.size()) return false;
        if(match.captured(2).toInt()!=list.size()+1) {
            issue(result,file,"integrand_order",declarationName()+" "+declarationBlock+" lists "+
                  QString::fromUtf8(w[n].first)+" where the engine reads "+(energy?"e":"c")+
                  QString::number(list.size()+1)+"; it stops at the first component out of order (engine errors "
                  "1106 / 3228, measured)",w[n].second.first,owner);
            return true;
        }
        const auto begin=w[at].second.first,end=codeEnd(line);
        const auto k=QString::number(list.size());
        list.append(codeText(line,begin,end));
        if(n==0) addLink(result,file,owner,line.begin,line.contentEnd,declarationBlock+":"+k);
        addLink(result,file,owner,begin,end,declarationBlock+"_formula:"+k);
        return true;
    };

    // ---- V08-01 quantities and method instances ----------------------------
    using Words=QVector<QPair<QByteArray,QPair<qsizetype,qsizetype>>>;
    static const QSet<QByteArray> attributeWords={"global","modulus","element_modulus","ignore_fixed",
        "ignore_constraints","k_vector_order","parameter_1","scalar_integrand","scalar_integrand:",
        "vector_integrand","vector_integrand:","form_integrand","form_integrand:","method","global_method",
        "tolerance","volconst","lagrange_multiplier","formula","formula:"};
    static const QRegularExpression componentWord("^q([1-9][0-9]*)(:?)$",QRegularExpression::CaseInsensitiveOption);
    // The exact code text of words n.. up to the next attribute keyword.
    auto valueAt=[&](const Line &line,const Words &w,int &n,QString &text,const AuthorId &owner,
                     const QString &role) {
        int end=n;
        while(end<w.size() && !attributeWords.contains(canonicalKeyword(w[end].first))) ++end;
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
            const auto word=canonicalKeyword(w[n].first);
            const bool colon=n+1<w.size() && w[n+1].first==":";
            // 21d: the colon is whitespace to the lexer, so it is optional
            // (measured: `scalar_integrand z` reads as `scalar_integrand: z`).
            auto starts=[&](const QByteArray &name) { return word==name+":" || word==name; };
            const int skip=word.endsWith(':')?1:colon?2:1;
            if(word=="global") { item->global=true; ++n; }
            else if(word=="ignore_fixed") { item->ignoreFixed=true; ++n; }
            else if(word=="ignore_constraints") { item->ignoreConstraints=true; ++n; }
            // 21p: `element_modulus NAME`, an extra attribute name.
            else if(word=="element_modulus") {
                if(n+1>=w.size() || attributeWords.contains(canonicalKeyword(w[n+1].first))) {
                    issue(result,file,"element_modulus","element_modulus needs an extra attribute name (engine "
                          "DATAFILE ERROR 2123)",w[n].second.first,owner);
                    n=w.size();
                    return 1;
                }
                item->elementModulus=QString::fromUtf8(w[n+1].first);
                addLink(result,file,owner,w[n+1].second.first,w[n+1].second.second,prefix+"element_modulus");
                // The reader looks the name up when it reads it (measured: a
                // declaration below is DATAFILE ERROR 2123).
                bool declared=false;
                for(const auto &attribute: result.document.attributes)
                    declared|=attribute.name.compare(item->elementModulus,Qt::CaseInsensitive)==0;
                if(!declared)
                    issue(result,file,"element_modulus","element_modulus "+item->elementModulus+" is not an extra "
                          "attribute declared above; the reader looks it up here (engine DATAFILE ERROR 2123, "
                          "measured)",w[n+1].second.first,owner);
                n+=2;
            }
            else if(word=="modulus" || word=="parameter_1" || word=="k_vector_order") {
                ++n; QString text;
                if(!valueAt(line,w,n,text,owner,prefix+QString::fromLatin1(word))) return -1;
                (word=="modulus"?item->modulus:word=="parameter_1"?item->parameter1:item->kVectorOrder)=text;
            } else if(starts("scalar_integrand")) {
                n+=skip;
                if(n>=w.size()) return -1;
                // 21p: the expression ends at the next quantity or method
                // keyword (measured: `scalar_integrand: x^2
                // lagrange_multiplier 2.5` reads both).
                int stop=n;
                while(stop<w.size() && !attributeWords.contains(canonicalKeyword(w[stop].first))) ++stop;
                if(stop==n) return -1;
                const auto begin=w[n].second.first;
                const auto end=stop==w.size()?codeEnd(line):w[stop-1].second.second;
                item->scalarIntegrand=codeText(line,begin,end);
                addLink(result,file,owner,begin,end,prefix+"scalar_formula");
                integrandKind.clear();
                n=stop;
                if(n>=w.size()) return 1;
            } else if(starts("vector_integrand") || starts("form_integrand")) {
                integrandKind=word.startsWith("vector")?"vector":"form";
                n+=skip;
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
    // 21p: hessian_special_normal_vector components from word `from`: cK
    // (or cK:, any case) and the expression up to the next cK.  False when
    // the line does not start with a component word.
    static const QRegularExpression normalWord("^c([1-9])(:?)$",QRegularExpression::CaseInsensitiveOption);
    auto hessianWords=[&](const Line &line,const Words &w,int from) -> bool {
        auto &normal=result.document.settings.hessianNormal;
        const int dimension=result.document.settings.spaceDimension;
        auto component=[&](int k) { return normalWord.match(QString::fromUtf8(w[k].first)); };
        if(from>=w.size()) return true;
        if(!component(from).hasMatch()) return false;
        int n=from;
        while(n<w.size()) {
            const auto m=component(n);
            const int k=m.captured(1).toInt();
            int at=n+1;
            if(m.captured(2).isEmpty() && at<w.size() && w[at].first==":") ++at;
            if(k!=int(normal.size())+1 || k>dimension) {
                issue(result,file,"hessian_normal","hessian_special_normal_vector lists "+QString::fromUtf8(w[n].first)+
                      (k>dimension?" beyond c"+QString::number(dimension)+" of R^"+QString::number(dimension):
                                   " where the engine reads c"+QString::number(normal.size()+1))+
                      " (engine SYNTAX ERROR 1106, measured)",w[n].second.first,result.document.authorId);
                return true;
            }
            int end=at;
            while(end<w.size() && !component(end).hasMatch()) ++end;
            if(end==at) {
                issue(result,file,"hessian_normal","hessian_special_normal_vector c"+QString::number(k)+" has no "
                      "expression (engine error 2095)",w[n].second.first,result.document.authorId);
                return true;
            }
            const auto begin=w[at].second.first,stop=w[end-1].second.second;
            normal.append(codeText(line,begin,stop));
            addLink(result,file,result.document.authorId,begin,stop,
                    "hessian_normal_formula:"+QString::number(normal.size()-1));
            n=end;
        }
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
            const auto word=canonicalKeyword(w[n].first);
            if(word=="modulus" || word=="tolerance" || word=="volconst") {
                ++n; QString text;
                if(!valueAt(line,w,n,text,item.authorId,QString::fromLatin1(word))) return -1;
                (word=="modulus"?item.modulus:word=="tolerance"?item.tolerance:item.volconst)=text;
            } else if(word=="lagrange_multiplier") {
                // 21p: the starting multiplier, one constant expression.
                ++n;
                if(!valueAt(line,w,n,item.lagrangeMultiplier,item.authorId,"lagrange_multiplier")) {
                    issue(result,file,"missing_expression","Quantity "+item.name+": lagrange_multiplier needs a "
                          "value (engine DATAFILE ERROR 2126; the reader then misreads the next word)",
                          w[n-1].second.first,item.authorId);
                    n=w.size();
                    return 1;
                }
            } else if(word=="formula" || word=="formula:") {
                // 21p: a compound quantity, `function EXPR` (FUNCTION_, either
                // spelling); the reader parses one expression, which ends at
                // the next quantity keyword.
                ++n;
                if(n<w.size() && w[n].first==":") ++n;
                if(!valueAt(line,w,n,item.function,item.authorId,"function")) {
                    issue(result,file,"missing_expression","Quantity "+item.name+": function needs an expression "
                          "(engine DATAFILE ERROR 1741)",w[n-1].second.first,item.authorId);
                    n=w.size();
                    return 1;
                }
                // The reader knows only the method instances and quantities
                // above (measured: a later one is errors 2381 and 1741).
                static const QRegularExpression owner("([A-Za-z_][A-Za-z0-9_]*)\\s*\\.\\s*[A-Za-z_]");
                for(auto it=owner.globalMatch(item.function);it.hasNext();) {
                    const auto spelled=it.next().captured(1);
                    const auto name=spelled.toLower();
                    const bool parameter=std::any_of(result.document.parameters.cbegin(),
                        result.document.parameters.cend(),[&](const Parameter &x) { return x.name.toLower()==name; });
                    if(!quantityIds.contains(name) && !instanceIds.contains(name) && !parameter &&
                       name!=item.name.toLower())
                        issue(result,file,"function_reference","Quantity "+item.name+": the function reads "+
                              spelled+" before it is declared; the reader knows only the method "
                              "instances and quantities above (engine errors 2381 and 1741, measured)",
                              line.begin,item.authorId);
                }
                pendingMethod=-1;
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
        const int n=periodWidth();
        auto &target=periodMatrix();
        int k=from;
        while(k<w.size() && periodValues()<periodTotal()) {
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
            addLink(result,file,result.document.authorId,begin,end,periodField=="display_origin"?
                    "display_origin:"+QString::number(column):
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
        const auto word=canonicalKeyword(w[n].first);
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
    // 21l: an element flag (src/lexinit.c FIXED_, EFIXED_, NO_REFINE_,
    // BARE_, HIT_PARTNER_, NONCONTENT_, NODISPLAY_), kept on any element
    // type; validate() refuses one the type's reader ignores.  `efixed` is
    // its own token and keeps its spelling; `nodisplay` is an alias (21d).
    auto elementFlagWord=[&](const QByteArray &spelled,ElementProperties &properties) {
        const auto word=canonicalKeyword(spelled);
        if(word=="fixed") properties.fixed=true;
        else if(word=="efixed") { properties.fixed=true; properties.efixed=true; }
        else if(word=="no_refine") properties.noRefine=true;
        else if(word=="bare") properties.bare=true;
        else if(word=="hit_partner") properties.hitPartner=true;
        else if(word=="noncontent") properties.noncontent=true;
        else if(word=="no_display") properties.noDisplay=true;
        else return false;
        return true;
    };
    // 21k: unsupported element-line words are labelled by owner: a user
    // extra attribute (define ... attribute NAME) is data.attributes (card
    // 21m), anything else data.element_qualifiers (card 21l).
    QSet<QByteArray> extraAttributeNames;
    // 21m: the typed extra attributes by lower-case name (the lexer's lookup
    // ignores case), an index into result.document.attributes.
    QHash<QString,int> attributeIndex;
    auto qualifierRow=[&](const Words &w,int from) {
        for(int k=from;k<w.size();++k) if(extraAttributeNames.contains(w[k].first.toLower()))
            return QString("data.attributes");
        // 21l: axial points belong to the symmetry row (card 21t).
        for(int k=from;k<w.size();++k) {
            const auto word=w[k].first.toLower();
            if(word=="axial_point" || word=="double_axial_point") return QString("data.symmetry");
        }
        return QString("data.element_qualifiers");
    };
    auto quantityName=[&](const QByteArray &word) {
        if(quantityIds.isEmpty() && instanceIds.isEmpty()) return false;
        const auto key=QString::fromUtf8(word).toLower();
        return quantityIds.contains(key) || instanceIds.contains(key);
    };
    // 21k: the words of one element value from word n: one token, or for a
    // constant expression (density, pressure, volconst) the words that join
    // it through an operator or an open parenthesis (`2*pi*rad^3/3`,
    // `TT + 1`).  Returns the end index (exclusive).
    auto valueEnd=[&](const Words &w,int n,bool expression) {
        if(n>=w.size()) return n;
        if(!expression) return n+1;
        static const QByteArray operators="+-*/^";
        int depth=0,end=n;
        auto count=[&](const QByteArray &text) {
            for(const char ch: text) { if(ch=='(') ++depth; else if(ch==')') --depth; }
        };
        count(w[end].first); ++end;
        while(end<w.size()) {
            const auto &previous=w[end-1].first,&next=w[end].first;
            const bool joins=depth>0 || (!previous.isEmpty() && operators.contains(previous.back())) ||
                             (!next.isEmpty() && (operators.contains(next.front()) || next.front()=='(') &&
                              !elementPropertyWord(next));
            if(!joins) break;
            count(next); ++end;
        }
        return end;
    };
    // 21k: an element's valued property at word n (color, frontcolor,
    // backcolor, density/tension, tag, original), stored as written and
    // linked by its keyword as role; validation decides which element type
    // takes which. Declared attributes use their own value reader.
    auto elementValueWord=[&](const Line &line,const Words &w,int &n,ElementProperties &properties,
                              const AuthorId &owner,const QString &what) {
        const auto word=canonicalKeyword(w[n].first);
        if(word=="tag" && attributeIndex.contains("tag")) return false;
        if(word=="colour") {
            issue(result,file,"value_not_read",what+": the datafile keyword is color, not colour (2110/2115)",
                  w[n].second.first,owner);
            n=valueEnd(w,n+1,false)-1;
            return true;
        }
        QString *target=word=="color"?&properties.color:word=="frontcolor"?&properties.frontColor:
                        word=="backcolor"?&properties.backColor:word=="density"?&properties.density:
                        word=="opacity"?&properties.opacity:word=="tag"?&properties.tag:word=="original"?&properties.original:nullptr;
        if(!target || n+1>=w.size() || elementPropertyWord(w[n+1].first)) return false;
        const int end=valueEnd(w,n+1,word!="original" && word!="tag");
        *target=codeText(line,w[n+1].second.first,w[end-1].second.second);
        addLink(result,file,owner,w[n+1].second.first,w[end-1].second.second,QString::fromLatin1(word));
        // The reader's color sets both sides of a facet, overriding an
        // earlier frontcolor or backcolor (measured).
        if(word=="color") { properties.frontColor.clear(); properties.backColor.clear(); }
        n=end-1;
        return true;
    };
    // 21m: an extra attribute's initial value on an element line at word n:
    // the attribute name, then one constant expression (a scalar), brace
    // groups (an array), or for a one-dimensional array the values up to the
    // next property word, as src/lexinit.c read_attribute_value() reads them.
    // Stored as written and linked as extra:<attribute id>; validate() checks
    // it with the reader's rules.  True when the word was consumed.
    auto attributeWord=[&](const Line &line,const Words &w,int &n,QVector<AttributeValue> &extras,
                           const AuthorId &owner) {
        const int index=attributeIndex.value(QString::fromUtf8(w[n].first).toLower(),-1);
        if(index<0) return false;
        const auto &item=result.document.attributes[index];
        auto stop=[&](const QByteArray &word) {
            return elementPropertyWord(word) || attributeIndex.contains(QString::fromUtf8(word).toLower()) ||
                   quantityName(word);
        };
        int end=n+1;
        if(end<w.size() && !stop(w[end].first)) {
            if(item.sizes.isEmpty()) end=valueEnd(w,end,true);
            else if(w[end].first.startsWith('{')) {
                int depth=0;
                while(end<w.size()) {
                    for(const char ch: w[end].first) { if(ch=='{') ++depth; else if(ch=='}') --depth; }
                    ++end;
                    if(depth<=0) break;
                }
            } else while(end<w.size() && !stop(w[end].first)) ++end;
        }
        AttributeValue value{item.authorId,{}};
        if(end>n+1) {
            value.value=codeText(line,w[n+1].second.first,w[end-1].second.second);
            addLink(result,file,owner,w[n+1].second.first,w[end-1].second.second,"extra:"+item.authorId);
        }
        extras.append(value);
        n=end-1;
        return true;
    };
    // Constraint and boundary references on an element: labels or names.
    auto declarationReference=[&](const QHash<QString,AuthorId> &ids,const QByteArray &word) {
        QString key=QString::fromUtf8(word).toLower();
        if(key.startsWith('-')) key=key.mid(1);
        return ids.value(key);
    };
    auto isDeclarationWord=[&](const QHash<QString,AuthorId> &ids,const QByteArray &word) {
        return signedLabel(word) || ids.contains(QString::fromUtf8(word).toLower());
    };
    struct PendingEdge { int index; QString tail; QString head; qsizetype offset; QString midpoint={};
        QVector<QString> lagrangePoints; };
    struct PendingFacet { int index; QVector<QPair<QString,bool>> refs; qsizetype offset;
        QVector<QString> lagrangePoints; };
    struct PendingBody { int index; QVector<QPair<QString,bool>> refs; qsizetype offset; };
    struct PendingSimplex { int index; QVector<QString> labels; qsizetype offset; };   // V08-04
    QVector<PendingSimplex> pendingSimplices;
    QVector<PendingEdge> pendingEdges;
    QVector<PendingFacet> pendingFacets;
    QVector<PendingBody> pendingBodies;
    if(previous) {
        pendingEdges.reserve(previous->edges.size()+1);
        pendingFacets.reserve(previous->facets.size());
        pendingBodies.reserve(previous->bodies.size());
    }
    QString unconvertedHeader;   // V14: the row of the last unconverted header line
    QByteArray headerFirst;      // 21o
    QSet<QByteArray> evolutionSeen;   // 21o: evolution settings already read
    struct EvolutionValue { QString keyword,text; qsizetype offset; int parametersAbove; };
    QVector<EvolutionValue> evolutionValues;   // 21o

    QVector<QString> coordinateRoles,boundaryParameterRoles;
    auto coordinateRole=[&](int axis,bool boundary) {
        auto &roles=boundary?boundaryParameterRoles:coordinateRoles;
        while(roles.size()<=axis)
            roles.append((boundary?QStringLiteral("boundary_parameter:"):QStringLiteral("coordinate:"))+
                         QString::number(roles.size()));
        return roles[axis];
    };
    for(int lineIndex=0;lineIndex<sourceLines.size();++lineIndex) {
        const auto &line=sourceLines[lineIndex];
        const auto fields=words(line);
        if(fields.isEmpty()) continue;
        // 21d: keywords are compared by their canonical spelling.
        const auto first=canonicalKeyword(fields[0].first);
        // 21r: contextual identity values belong to their element, quantity,
        // or constraint. Show their source observations without turning them
        // into writable model-wide header settings.
        if(section!=Read) for(int k=0;k+1<fields.size();++k) {
            const char initial=fields[k].first[0];
            if((initial>='0' && initial<='9') || initial=='+' || initial=='-' || initial=='.') continue;
            const auto word=canonicalKeyword(fields[k].first);
            const bool element=(section==Facets || section==Bodies) && word=="phase";
            const bool body=section==Bodies && (word=="actual_volume" || word=="lagrange_multiplier");
            const bool declaration=section==Header && (word=="parameter_1" ||
                word=="lagrange_multiplier" || word=="content_rank");
            if(!element && !body && !declaration) continue;
            const auto key=QString::fromLatin1(word);
            auto &shown=result.document.settings.identityObservations[key];
            if(!shown.isEmpty()) shown+="; ";
            shown+="line "+QString::number(lineIndex+1)+": "+QString::fromUtf8(fields[k+1].first);
        }
        if(section==Read) continue;
        // 21o: the first word of the header's previous code line (the engine
        // reads tokens, so comment and blank lines do not separate).
        const auto previousFirst=headerFirst;
        if(section==Header) headerFirst=first;
        // 21d: each alias spelling, with its canonical keyword and bytes.
        for(const auto &field:fields) {
            const char initial=field.first[0];
            if((initial>='0' && initial<='9') || initial=='+' || initial=='-' || initial=='.') continue;
            const auto canonical=canonicalKeyword(field.first);
            if(canonical==field.first.toLower()) continue;
            const auto bare=canonical.endsWith(':')?canonical.left(canonical.size()-1):canonical;
            for(const auto &alias:datafileKeywordAliases()) if(alias.canonical.toLatin1()==bare) {
                result.aliases.append({QString::fromUtf8(field.first),QString::fromLatin1(canonical),alias.coverageId,
                                       alias.meaning,link(file,field.second.first,field.second.second,"alias")});
                break;
            }
        }
        if(section==Header && pending!=Pending::None) {
            if(pending==Pending::ViewTransforms) {
                const int next=readViewWords(line,fields,0);
                addLink(result,file,result.document.authorId,line.begin,line.contentEnd,"continuation");
                const auto &matrices=result.document.settings.viewTransforms;
                if(matrices.size()==viewExpected && !matrices.isEmpty() &&
                   matrices.last().size()==result.document.settings.spaceDimension+1) {
                    if(next<fields.size()) issue(result,file,"view_transform_words",
                        "Text follows the view matrices",fields[next].second.first,result.document.authorId);
                    closePending();
                }
                continue;
            }
            // V08-03: further lines of a period matrix, until N x N values.
            if(pending==Pending::Periods) {
                if(!sectionKeyword(first) && first!="read") {
                    const int next=readPeriodWords(line,fields,0);
                    addLink(result,file,result.document.authorId,line.begin,line.contentEnd,"continuation");
                    if(periodValues()==periodTotal()) {
                        if(next<fields.size()) issue(result,file,"period_count","Text follows the "+
                            QString::number(periodTotal())+" values",fields[next].second.first,result.document.authorId);
                        closePending();
                    }
                    continue;
                }
            }
            // 21u: a conformal_metric whose formula is on the next line (the
            // reader's exparse takes the next tokens, measured).
            if(pending==Pending::Conformal) {
                if(!sectionKeyword(first) && first!="read") {
                    result.document.settings.metricView.conformalMetric=codeText(line,fields[0].second.first,codeEnd(line));
                    addLink(result,file,result.document.authorId,fields[0].second.first,codeEnd(line),"conformal_metric");
                    pending=Pending::None;
                    continue;
                }
            }
            // 21j: flags and content_rank may continue on the lines between a
            // header and its formula or first coordinate function (the
            // engine reads tokens, measured with content_rank on its own
            // line).  A line of only those words belongs to the header.
            if((pending==Pending::Constraint && pendingFormula) ||
               (pending==Pending::Boundary && result.document.boundaries[pendingIndex].components.isEmpty())) {
                const bool isConstraint=pending==Pending::Constraint;
                static const QSet<QByteArray> constraintFlags={"convex","nonnegative","nonpositive","nonwall","global"};
                static const QSet<QByteArray> boundaryFlags={"convex","nonwall","partner_hitting"};
                const auto &flagWords=isConstraint?constraintFlags:boundaryFlags;
                int n=0,rankBegin=-1,rankEnd=-1;
                while(n<fields.size()) {
                    const auto word=fields[n].first.toLower();
                    if(flagWords.contains(word)) { ++n; continue; }
                    if(word=="content_rank" && rankBegin<0) {
                        int m=n+1;
                        while(m<fields.size() && !flagWords.contains(fields[m].first.toLower()) &&
                              !canonicalKeyword(fields[m].first).startsWith("formula")) ++m;
                        if(m==n+1) break;
                        rankBegin=n+1; rankEnd=m; n=m;
                        continue;
                    }
                    break;
                }
                auto &in=declarationIntegrands();
                if(n==fields.size() && (rankBegin<0 || in.contentRank.isEmpty())) {
                    const auto owner=declarationOwner();
                    for(int k=0;k<n;++k) {
                        if(k>=rankBegin && k<rankEnd) continue;
                        const auto flag=fields[k].first.toLower();
                        if(isConstraint) {
                            auto &item=result.document.constraints[pendingIndex];
                            item.convex|=flag=="convex"; item.nonnegative|=flag=="nonnegative";
                            item.nonpositive|=flag=="nonpositive"; item.nonwall|=flag=="nonwall";
                            item.global|=flag=="global";
                        } else {
                            auto &item=result.document.boundaries[pendingIndex];
                            item.convex|=flag=="convex"; item.nonwall|=flag=="nonwall";
                            item.partnerHitting|=flag=="partner_hitting";
                        }
                    }
                    if(rankBegin>=0) {
                        const auto begin=fields[rankBegin].second.first,end=fields[rankEnd-1].second.second;
                        in.contentRank=codeText(line,begin,end);
                        addLink(result,file,owner,begin,end,"content_rank");
                    }
                    addLink(result,file,owner,line.begin,line.contentEnd,"continuation");
                    continue;
                }
            }
            if(pending==Pending::Constraint && pendingFormula) {
                int at=-1;
                // 21d: `formula`/`function` with or without the colon
                // (measured: all four read the same constraint).
                if(first=="formula:") at=1;
                else if(first=="formula") at=fields.size()>1 && fields[1].first==":"?2:1;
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
                const auto word=canonicalKeyword(fields[0].first);
                if(attributeWords.contains(word)) {
                    int n=0;
                    const int status=pending==Pending::Instance?readInstanceWords(line,fields,n)
                                                               :readQuantityWords(line,fields,n);
                    if(status==1) {
                        addLink(result,file,currentOwner(),line.begin,line.contentEnd,"continuation");
                        continue;
                    }
                    opaque(result,file,line.begin,line.end,pending==Pending::Instance?
                           "Method instance setting the reader does not take here (a keyword without its value)":
                           "Quantity setting the reader does not take here (a keyword without its value)",
                           pending==Pending::Instance?"data.methods":"data.quantities");
                    continue;
                }
            }
            if(pending==Pending::Opaque) {
                const auto word=canonicalKeyword(fields[0].first);
                if(attributeWords.contains(word) || componentWord.match(QString::fromUtf8(fields[0].first)).hasMatch()) {
                    opaque(result,file,line.begin,line.end,"Continuation of a declaration kept as source",
                           opaqueCoverage);
                    continue;
                }
            }
            // 21p: cK lines of hessian_special_normal_vector.
            if(pending==Pending::Hessian && hessianWords(line,fields,0)) {
                addLink(result,file,result.document.authorId,line.begin,line.contentEnd,"continuation");
                continue;
            }
            // 21j: energy and content integrands of the declaration above,
            // after a constraint's formula or among a boundary's lines.
            if(((pending==Pending::Constraint && !pendingFormula) || pending==Pending::Boundary) &&
                    integrandLine(line,fields)) {
                addLink(result,file,declarationOwner(),line.begin,line.contentEnd,"continuation");
                continue;
            }
            // A line of the same family the importer cannot read (a
            // component where the engine expects none) stays exact labelled
            // source of the declaration.
            static const QRegularExpression integrand(
                "^(energy|content|e[1-9]|c[1-9])(:|$)",QRegularExpression::CaseInsensitiveOption);
            if((pending==Pending::Constraint || pending==Pending::Boundary) &&
                    integrand.match(QString::fromUtf8(fields[0].first)).hasMatch()) {
                opaque(result,file,line.begin,line.end,pending==Pending::Constraint?
                       "Constraint energy/content line the engine does not read as an integrand component":
                       "Boundary energy/content line the engine does not read as an integrand component",
                       pending==Pending::Constraint?"data.constraints":"data.boundaries");
                continue;
            }
            closePending();
        }
        if(first=="read") {
            // 21e: the read section is a program the Program dock imports
            // (Import read section); the model keeps its place only.
            section=Read;
            ProgramSection read;
            read.source=link(file,line.begin,file.bytes.size(),"read_section");
            read.line=lineColumn(file.bytes,line.begin).first;
            for(int k=lineIndex;k<sourceLines.size() && !read.hasCode;++k) {
                auto code=sourceLines[k].code.trimmed();
                if(k==lineIndex) code=code.mid(fields[0].first.size()).trimmed();
                read.hasCode=!code.isEmpty();
            }
            result.readSection=read;
            // 21t1: a first read-section line that is only a torus display
            // command is the model's startup display mode; the rest of the
            // section stays the program.  src/datafile.lex spells them
            // raw_cells, clipped/clipped_cells, connected/connected_cells.
            if(fields.size()==1) for(int k=lineIndex+1;k<sourceLines.size();++k) {
                const auto next=words(sourceLines[k]);
                if(next.isEmpty()) continue;
                const auto word=next[0].first.toLower();
                const QString mode=word=="raw_cells"?"raw_cells":
                    (word=="clipped" || word=="clipped_cells")?"clipped":
                    (word=="connected" || word=="connected_cells")?"connected":QString();
                if(next.size()==1 && !mode.isEmpty()) {
                    result.document.settings.torusDisplay=mode;
                    addLink(result,file,result.document.authorId,next[0].second.first,next[0].second.second,
                            "torus_display");
                }
                break;
            }
            continue;
        }
        if(sectionKeyword(first)) {
            closePending();
            section=first=="vertices"?Vertices:first=="edges"?Edges:first=="faces"?Facets:Bodies;
            continue;
        }
        // V08-03: a #define macro line (fe/symtest.fe puts them between the
        // vertices and edges) is lexer input.  21e: it is a macro record;
        // its replacement and uses are resolved after the whole file.  The
        // lexer takes `#define` exactly (strcmp): measured, `#DEFINE` (the
        // manual's spelling) and `# define` are error 3681.
        if(first=="#define" || (first=="#" && fields.size()>1 && fields[1].first.toLower()=="define")) {
            if(fields[0].first!="#define") {
                issue(result,file,"illegal_directive","Only lowercase #define, written as one word, defines a "
                      "macro (engine error 3681: Illegal # directive)",fields[0].second.first);
                continue;
            }
            static const QRegularExpression identifierWord("^[A-Za-z_][A-Za-z0-9_]*$");
            const auto code=line.code;
            // The name is the identifier after `#define`; the replacement is
            // the rest of the logical line, comments removed.
            qsizetype at=fields[0].second.second-line.begin;
            while(at<code.size() && isSpace(code[at])) ++at;
            qsizetype nameEnd=at;
            while(nameEnd<code.size() && (QChar(code[nameEnd]).isLetterOrNumber() || code[nameEnd]=='_')) ++nameEnd;
            const auto name=code.mid(at,nameEnd-at);
            if(!identifierWord.match(QString::fromLatin1(name)).hasMatch()) {
                issue(result,file,"macro_name","#define needs an identifier to define",fields[0].second.first);
                continue;
            }
            qsizetype bodyBegin=nameEnd;
            while(bodyBegin<code.size() && isSpace(code[bodyBegin])) ++bodyBegin;
            qsizetype bodyEnd=qMax(bodyBegin,codeEnd(line)-line.begin);
            MacroDefinition macro;
            macro.authorId=newAuthorId();
            macro.name=QString::fromLatin1(name);
            macro.body=QString::fromUtf8(code.mid(bodyBegin,bodyEnd-bodyBegin)).simplified();
            macro.source=link(file,line.begin,line.contentEnd,"macro");
            macro.nameSource=link(file,line.begin+at,line.begin+nameEnd,"macro_name");
            macro.bodySource=link(file,line.begin+bodyBegin,line.begin+bodyEnd,"macro_body");
            result.macros.append(macro);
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
            reference.source=link(file,fields[0].second.first,fields[value].second.second,QStringLiteral("primary"));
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
            // 21r: scalar header values, formula, switches, and the tensor's
            // N x N formula cells. The current lexical spelling remains in
            // source; gap_constant is the canonical spring_constant token.
            {
                const auto key=QString::fromLatin1(first.endsWith(':')?first.chopped(1):first);
                static const QSet<QString> physical={"temperature","merit_factor","gap_constant",
                    "homothety","mobility","normal_curvature","boundary_curvature"};
                if(physical.contains(key)) {
                    const bool bare=key=="normal_curvature" || key=="boundary_curvature";
                    if(!bare && fields.size()<2 && key!="homothety")
                        issue(result,file,"missing_physical_setting",key+" needs a value",fields[0].second.first);
                    else if(bare && fields.size()!=1)
                        issue(result,file,"physical_setting_words",key+" takes no value",fields[1].second.first);
                    else {
                        const auto value=fields.size()>1?codeText(line,fields[1].second.first,codeEnd(line)):QString();
                        settings.physicalSettings.insert(key,value);
                        if(fields.size()>1) addLink(result,file,result.document.authorId,fields[1].second.first,
                            codeEnd(line),key);
                        else settingLink(0,key);
                    }
                    continue;
                }
                if(key=="mobility_tensor") {
                    settings.mobilityTensor.clear();
                    periodField="mobility_tensor"; pending=Pending::Periods; pendingOffset=line.begin;
                    settingLink(0,key);
                    const int next=readPeriodWords(line,fields,1);
                    const int n=settings.spaceDimension;
                    if(periodValues()==n*n) {
                        if(next<fields.size()) issue(result,file,"mobility_tensor_count",
                            "Text follows the tensor values",fields[next].second.first);
                        closePending();
                    }
                    continue;
                }
                // 21u: the metric, view and display defaults.
                auto &mv=settings.metricView;
                if(key=="metric" || key=="view_matrix" || key=="display_origin") {
                    if(key=="metric") {
                        if(mv.metricKind=="conformal_metric") issue(result,file,"metric_conflict","Declare one of "
                            "metric and conformal_metric; the engine keeps a conformal flag with the metric grid",
                            fields[0].second.first);
                        mv.metricKind="metric"; mv.metric.clear();
                    }
                    if(key=="view_matrix") mv.viewMatrix.clear();
                    originRows.clear();
                    periodField=key; pending=Pending::Periods; pendingOffset=line.begin;
                    settingLink(0,key=="metric"?QString("metric_kind"):key);
                    const int next=readPeriodWords(line,fields,1);
                    if(periodValues()==periodTotal()) {
                        if(next<fields.size()) issue(result,file,"period_count","Text follows the "+key+" values",
                                                     fields[next].second.first);
                        closePending();
                    }
                    continue;
                }
                if(key=="conformal_metric") {
                    if(mv.metricKind=="metric") issue(result,file,"metric_conflict","Declare one of metric and "
                        "conformal_metric; the engine keeps a conformal flag with the metric grid",fields[0].second.first);
                    mv.metricKind="conformal_metric"; mv.conformalMetric.clear();
                    settingLink(0,"metric_kind");
                    if(fields.size()>1) {
                        mv.conformalMetric=codeText(line,fields[1].second.first,codeEnd(line));
                        addLink(result,file,result.document.authorId,fields[1].second.first,codeEnd(line),
                                "conformal_metric");
                    } else { pending=Pending::Conformal; pendingOffset=line.begin; }
                    continue;
                }
                if((key=="klein_metric" || key=="interp_bdry_param") && fields.size()==1) {
                    (key=="klein_metric"?mv.kleinMetric:mv.interpBdryParam)=true;
                    settingLink(0,key);
                    continue;
                }
                if(key=="zoom_vertex" || key=="zoom_radius") {
                    if(fields.size()<2) issue(result,file,"missing_value",key+" needs a value (engine warning "+
                        (key=="zoom_vertex"?"1092":"1091")+")",fields[0].second.first);
                    else {
                        (key=="zoom_vertex"?mv.zoomVertex:mv.zoomRadius)=
                            codeText(line,fields[1].second.first,codeEnd(line));
                        addLink(result,file,result.document.authorId,fields[1].second.first,codeEnd(line),key);
                    }
                    continue;
                }
                // `clip_coeff = {{a,b,..},..}` and `slice_coeff = {a,b,..}`
                // on one line (src/lexinit.c read_array_initializer).  A
                // brace list over several lines stays source text.
                if(key=="clip_coeff" || key=="slice_coeff") {
                    const auto text=file.bytes.mid(fields[0].second.second,codeEnd(line)-fields[0].second.second);
                    const qsizetype base=fields[0].second.second;
                    qsizetype at=0;
                    while(at<text.size() && (text[at]==' ' || text[at]=='\t')) ++at;
                    if(text.mid(at,2)==":=") at+=2; else if(at<text.size() && text[at]=='=') ++at;
                    else { issue(result,file,"array_initializer",key+" needs '=' (engine error 3441)",
                                 fields[0].second.first); continue; }
                    QVector<QVector<QString>> rows; QVector<QString> flat;
                    QVector<QVector<QPair<qsizetype,qsizetype>>> spans; QVector<QPair<qsizetype,qsizetype>> flatSpans;
                    int depth=0,paren=0; qsizetype cell=-1; bool ok=true,done=false;
                    const int inner=key=="clip_coeff"?2:1;
                    auto finish=[&](qsizetype end) {
                        if(cell<0) return;
                        qsizetype b=cell,e=end;
                        while(b<e && QChar(text[b]).isSpace()) ++b;
                        while(e>b && QChar(text[e-1]).isSpace()) --e;
                        if(e>b) { flat.append(QString::fromUtf8(text.mid(b,e-b))); flatSpans.append({base+b,base+e}); }
                        else ok=false;
                        cell=-1;
                    };
                    for(qsizetype i=at;i<text.size() && ok && !done;++i) {
                        const char ch=text[i];
                        if(paren>0) { if(ch=='(') ++paren; else if(ch==')') --paren; continue; }
                        if(ch=='(') { if(cell<0) cell=i; ++paren; }
                        else if(ch=='{') { if(++depth>inner || cell>=0) ok=false; }
                        else if(ch=='}') {
                            if(depth==inner) { finish(i); rows.append(flat); spans.append(flatSpans);
                                               flat.clear(); flatSpans.clear(); }
                            if(--depth==0) done=true;
                        } else if(ch==',') {
                            if(depth==inner) { finish(i); cell=-1; }
                            else if(depth!=inner-1) ok=false;
                        } else if(!QChar(ch).isSpace()) { if(depth!=inner) ok=false; else if(cell<0) cell=i; }
                    }
                    if(!ok || !done) {
                        opaque(result,file,line.begin,line.end,"Brace list kept as source text",
                               "data.view");
                        continue;
                    }
                    settingLink(0,key);
                    if(key=="clip_coeff") mv.clipCoeff=rows; else mv.sliceCoeff=rows.value(0);
                    for(int i=0;i<spans.size();++i) for(int j=0;j<spans[i].size();++j)
                        addLink(result,file,result.document.authorId,spans[i][j].first,spans[i][j].second,
                                key=="clip_coeff"?"clip_coeff:"+QString::number(i)+":"+QString::number(j):
                                                  "slice_coeff:"+QString::number(j));
                    continue;
                }
                // high_boundary and high_constraint are keyword-table words
                // with no datafile reader: measured SYNTAX ERROR 1106.
                if(key=="high_boundary" || key=="high_constraint") {
                    issue(result,file,"unsupported_display_default",key+" is the highest "+
                          (key=="high_boundary"?"boundary":"constraint")+" number the engine derives from the "
                          "declarations; it cannot be set, and the engine refuses it in a datafile (error 1106)",
                          fields[0].second.first);
                    continue;
                }
                if(key=="evolver_version" || key=="phasefile" || key=="total_time") {
                    if(fields.size()<2) issue(result,file,"identity_value",key+" needs a value",
                        fields[0].second.first);
                    else {
                        settings.identityMetadata.insert(key,codeText(line,fields[1].second.first,codeEnd(line)));
                        addLink(result,file,result.document.authorId,fields[1].second.first,codeEnd(line),key);
                    }
                    continue;
                }
            }
            if(first=="soapfilm" || first=="string") {
                settings.representation=QString::fromLatin1(first); settingLink(0,"representation"); continue;
            }
            // 21e: the load switches (src/lexinit.c KEEP_MACROS_, KEEP_ORIGINALS_)
            // and dynamic libraries (LOAD_LIBRARY_, a quoted name, error 2098).
            if(first=="keep_macros" && fields.size()==1) {
                settings.keepMacros=true; settingLink(0,"keep_macros"); continue;
            }
            if(first=="keep_originals" && fields.size()==1) {
                settings.keepOriginals=true; settingLink(0,"keep_originals"); continue;
            }
            // 21l: SYMMETRIC_CONTENT_ (src/lexinit.c); area_fixed/fixed_area
            // is refused by the reader (DATAFILE ERROR 2101, measured).
            if(first=="symmetric_content" && fields.size()==1) {
                settings.symmetricContent=true; settingLink(0,"symmetric_content"); continue;
            }
            // 21p: LENGTH_METHOD_NAME_, AREA_METHOD_NAME_, VOLUME_METHOD_NAME_
            // (src/lexinit.c): one quoted name, else DATAFILE ERROR 2485 /
            // 2590 / 2096.  A second line replaces the first (measured), so
            // the model keeps one and the text is refused.
            if(first=="length_method_name" || first=="area_method_name" || first=="volume_method_name") {
                const QString keyword=QString::fromLatin1(first);
                const QString number=first=="length_method_name"?"2485":first=="area_method_name"?"2590":"2096";
                auto &target=first=="length_method_name"?settings.lengthMethodName:
                             first=="area_method_name"?settings.areaMethodName:settings.volumeMethodName;
                const auto &quoted=fields.size()>1?fields[1].first:QByteArray();
                if(fields.size()!=2 || quoted.size()<3 || !quoted.startsWith('"') || !quoted.endsWith('"')) {
                    issue(result,file,"method_name",keyword+" needs one quoted method name (engine DATAFILE ERROR "+
                          number+")",fields[0].second.first);
                    continue;
                }
                if(!target.isEmpty()) {
                    issue(result,file,"method_name",keyword+" appears twice in the header; the engine keeps the last "
                          "name (measured): write it once",fields[0].second.first);
                    continue;
                }
                target=QString::fromUtf8(quoted.mid(1,quoted.size()-2));
                addLink(result,file,result.document.authorId,fields[1].second.first+1,fields[1].second.second-1,keyword);
                continue;
            }
            // 21p: HESSIAN_SPECIAL_NORMAL_VECTOR, then c1..cN, each an
            // expression, on this line or the lines below (measured: the
            // colon is optional, case is ignored, several may share a line).
            if(first=="hessian_special_normal_vector") {
                if(!settings.hessianNormal.isEmpty()) {
                    issue(result,file,"hessian_normal","hessian_special_normal_vector appears twice; the engine keeps "
                          "the last block (measured): write it once",fields[0].second.first);
                    continue;
                }
                settingLink(0,"hessian_normal");
                pending=Pending::Hessian; pendingIndex=-1; pendingOffset=line.begin;
                if(!hessianWords(line,fields,1)) {
                    issue(result,file,"hessian_normal","hessian_special_normal_vector is followed by c1: expression "
                          "(engine SYNTAX ERROR 1106 otherwise)",fields[1].second.first);
                    closePending();
                }
                continue;
            }
            // 21n: CONSTRAINT_TOLERANCE_ and SCALE_LIMIT_ (src/lexinit.c) read
            // one constant expression, the rest of the line here; the colon
            // spelling is the one dump writes.  A missing value is warning
            // 1099 / 1089 and the reader then takes the next line's words.
            if(first=="constraint_tolerance" || first=="constraint_tolerance:" ||
               first=="scale_limit" || first=="scale_limit:") {
                const bool tolerance=first.startsWith("constraint_tolerance");
                const QString keyword=tolerance?"constraint_tolerance":"scale_limit";
                if(fields.size()<2) {
                    issue(result,file,"missing_"+keyword,keyword+" needs a value (engine warning "+
                          (tolerance?"1099":"1089")+"; the reader then misreads the next line)",
                          fields[0].second.first);
                    continue;
                }
                const auto text=QString::fromUtf8(file.bytes.mid(fields[1].second.first,
                    fields.last().second.second-fields[1].second.first)).trimmed();
                (tolerance?settings.constraintTolerance:settings.scaleLimit)=text;
                addLink(result,file,result.document.authorId,fields[1].second.first,fields.last().second.second,keyword);
                continue;
            }
            // 21q: GRAV_CONST_ reads one constant expression. Keep the exact
            // value text, including parameters, for a preserving patch.
            if(first=="gravity_constant" || first=="gravity_constant:") {
                if(fields.size()<2) {
                    issue(result,file,"missing_gravity_constant","gravity_constant needs a value (engine warning 1101)",
                          fields[0].second.first);
                    continue;
                }
                settings.gravityConstant=QString::fromUtf8(file.bytes.mid(fields[1].second.first,
                    fields.last().second.second-fields[1].second.first)).trimmed();
                addLink(result,file,result.document.authorId,fields[1].second.first,
                        fields.last().second.second,"gravity_constant");
                continue;
            }
            if(first=="surface_energy" || first=="knot_energy" || first=="gravity") {
                const QString keyword=QString::fromLatin1(first);
                issue(result,file,"unsupported_legacy_energy",keyword=="surface_energy"?
                      "surface_energy is obsolete and refused by this engine (error 1702); use a named quantity "
                      "with facet_vector_integral":keyword=="knot_energy"?
                      "knot_energy is a named quantity method, not a datafile header declaration":
                      "gravity is a runtime command; use gravity_constant in the datafile header",
                      fields[0].second.first);
                continue;
            }
            // 21q1-4: accepted legacy energy declarations. The obsolete
            // surface_energy reader always raises error 1702, and knot_energy
            // alone is a named method, not a datafile header keyword.
            {
                const auto keyword=QString::fromLatin1(first.endsWith(':')?first.chopped(1):first);
                static const QStringList bare={"approximate_curvature"};
                static const QStringList valued={"wulff","square_curvature","square_gaussian_curvature",
                    "mean_curvature_integral","gauss_curvature","conducting_knot_energy",
                    "insulating_knot_energy"};
                if(bare.contains(keyword) || valued.contains(keyword)) {
                    if(bare.contains(keyword)) {
                        settings.legacyEnergies.insert(keyword,{});
                        addLink(result,file,result.document.authorId,fields[0].second.first,
                                fields[0].second.second,keyword);
                    } else if(fields.size()<2 && keyword!="gauss_curvature" &&
                              keyword!="conducting_knot_energy" && keyword!="insulating_knot_energy") {
                        issue(result,file,"missing_legacy_energy",keyword+" needs a value",fields[0].second.first);
                    } else {
                        const int valueIndex=fields.size()>1 &&
                            (keyword=="gauss_curvature" || keyword.endsWith("knot_energy")) &&
                            canonicalKeyword(fields[1].first)=="modulus"?2:1;
                        const auto raw=fields.size()>valueIndex?file.bytes.mid(fields[valueIndex].second.first,
                            fields.last().second.second-fields[valueIndex].second.first).trimmed():QByteArray();
                        if(keyword=="wulff" && (raw.size()<2 || raw.front()!='"' || raw.back()!='"'))
                            issue(result,file,"wulff_file","Wulff needs a quoted file name (engine error 1076)",
                                  fields[0].second.first);
                        else {
                            const auto value=keyword=="wulff"?raw.mid(1,raw.size()-2):raw;
                            settings.legacyEnergies.insert(keyword,value.isEmpty() && keyword!="wulff"?
                                QString("1"):QString::fromUtf8(value));
                            if(fields.size()>valueIndex) addLink(result,file,result.document.authorId,
                                fields[valueIndex].second.first+(keyword=="wulff"?1:0),
                                fields.last().second.second-(keyword=="wulff"?1:0),keyword);
                        }
                    }
                    continue;
                }
            }
            // 21o: the evolution settings (src/lexinit.c): bare toggles,
            // autochop and diffusion with one constant expression, and scale
            // with one constant expression and an optional `fixed`.  The
            // colon spelling is the one dump writes.
            {
                static const QHash<QByteArray,QByteArray> keywords={
                    {"autopop","autopop"},{"autopop_quartic","autopop_quartic"},
                    {"area_normalization","area_normalization"},{"effective_area","effective_area"},
                    {"jiggle","jiggle"},{"runge_kutta","runge_kutta"},{"autochop","autochop"},
                    {"diffusion","diffusion"},{"scale","scale"}};
                auto bare=first;
                if(bare.endsWith(':')) bare.chop(1);
                if(bare=="conj_grad") {
                    issue(result,file,"conj_grad_header","conj_grad is no datafile header keyword (engine SYNTAX "
                          "ERROR 1106); it is a toggle for the read section, `conj_grad on`, as dump writes it",
                          fields[0].second.first);
                    continue;
                }
                if(first=="fixed" && previousFirst.startsWith("scale") && !previousFirst.startsWith("scale_")) {
                    issue(result,file,"scale_fixed_line","fixed on the line after scale: the engine reads it as that "
                          "scale's fixed; write it on the scale line",fields[0].second.first);
                    continue;
                }
                if(keywords.contains(bare)) {
                    auto &e=settings.evolution;
                    const QString keyword=QString::fromLatin1(bare);
                    if(evolutionSeen.contains(bare)) {
                        issue(result,file,"duplicate_"+keyword,keyword+" appears twice in the header; the engine "
                              "reads both (the last value wins, and a fixed scale stays fixed): write it once",
                              fields[0].second.first);
                        continue;
                    }
                    const bool valued=bare=="autochop" || bare=="diffusion" || bare=="scale";
                    if(!valued) {
                        if(fields.size()>1) {
                            issue(result,file,"evolution_words",keyword+" takes no value; write one setting per line "
                                  "(`"+keyword+" on` is SYNTAX ERROR 1106)",fields[1].second.first);
                            continue;
                        }
                        (bare=="autopop"?e.autopop:bare=="autopop_quartic"?e.autopopQuartic:
                         bare=="area_normalization"?e.areaNormalization:bare=="effective_area"?e.effectiveArea:
                         bare=="jiggle"?e.jiggle:e.rungeKutta)=true;
                        evolutionSeen.insert(bare);
                        settingLink(0,keyword);
                        continue;
                    }
                    const bool scale=bare=="scale";
                    int end=fields.size();
                    const bool fixed=scale && end>1 && fields[end-1].first.toLower()=="fixed";
                    if(fixed) --end;
                    const QString number=bare=="autochop"?"1080":bare=="diffusion"?"1079":"1103";
                    if(scale && (previousFirst=="parameter" || previousFirst=="optimizing_parameter")) {
                        issue(result,file,"scale_after_parameter","scale directly after a parameter declaration: the "
                              "engine reads it as that parameter's pscale (SYNTAX ERROR 1106 without =); put "
                              "another setting line between them, or the scale line above the parameters",
                              fields[0].second.first);
                        continue;
                    }
                    if(end<2 || fields[1].first.startsWith('=')) {
                        issue(result,file,"missing_"+keyword,keyword+" needs a value (engine warning "+number+
                              (end<2 && fixed?QString("; `fixed` is then SYNTAX ERROR 1106)"):
                               end<2?QString("; the reader then misreads the next line)"):
                                     QString("; `=` is then SYNTAX ERROR 1106)")),fields[0].second.first);
                        continue;
                    }
                    const auto text=QString::fromUtf8(file.bytes.mid(fields[1].second.first,
                        fields[end-1].second.second-fields[1].second.first)).trimmed();
                    (bare=="autochop"?e.autochop:bare=="diffusion"?e.diffusion:e.scale)=text;
                    evolutionValues.append({keyword,text,fields[1].second.first,
                                            int(result.document.parameters.size())});
                    if(fixed) e.scaleFixed=true;
                    evolutionSeen.insert(bare);
                    addLink(result,file,result.document.authorId,fields[1].second.first,fields[end-1].second.second,
                            keyword);
                    if(fixed) settingLink(end,"scale_fixed");
                    continue;
                }
            }
            // 21n: SUPPRESS_WARNING_ / UNSUPPRESS_WARNING_ take one integer
            // literal (gettok(INTEGER_); a sign is part of it, measured).
            if(first=="suppress_warning" || first=="suppress_warning:" ||
               first=="unsuppress_warning" || first=="unsuppress_warning:") {
                const bool suppress=first.startsWith("suppress");
                static const QRegularExpression integer("^[-+]?[0-9]+$");
                const bool ok=fields.size()==2 && integer.match(QString::fromLatin1(fields[1].first)).hasMatch();
                if(!ok) {
                    issue(result,file,"invalid_warning_number",QString(suppress?"suppress_warning":"unsuppress_warning")+
                          " needs one integer warning number (engine warning "+(suppress?"4531":"4533")+
                          "; other words are a syntax error)",fields[0].second.first);
                    continue;
                }
                WarningControl item;
                item.suppress=suppress;
                item.number=fields[1].first.toInt();
                // Identity by spelling and occurrence: the k-th line with the
                // same word and number keeps the k-th such control's ID.
                int occurrence=0;
                for(const auto &earlier: result.document.warningControls)
                    occurrence+=earlier.suppress==item.suppress && earlier.number==item.number;
                item.authorId=idFor(line,"warning",QString(suppress?"suppress ":"unsuppress ")+
                                    QString::number(item.number)+"#"+QString::number(occurrence));
                result.document.warningControls.append(item);
                addLink(result,file,item.authorId,line.begin,line.contentEnd,QStringLiteral("primary"));
                addLink(result,file,item.authorId,fields[1].second.first,fields[1].second.second,"number");
                continue;
            }
            if(first=="area_fixed") {
                issue(result,file,"obsolete_keyword",QString::fromUtf8(fields[0].first)+" is obsolete; the engine "
                      "refuses the datafile (DATAFILE ERROR 2101: Area_fixed is obsolete. Replace with named "
                      "quantity); declare a fixed quantity with the facet_area method instead",fields[0].second.first);
                continue;
            }
            if(first=="load_library") {
                const auto &name=fields.size()==2?fields[1].first:QByteArray();
                if(name.size()<2 || !name.startsWith('"') || !name.endsWith('"')) {
                    issue(result,file,"invalid_load_library","load_library needs one double-quoted file name "
                          "(engine error 2098)",fields[0].second.first);
                    continue;
                }
                const auto spelling=QString::fromUtf8(name.mid(1,name.size()-2));
                const auto role="load_library:"+QString::number(settings.loadLibraries.size());
                settings.loadLibraries.append(spelling);
                addLink(result,file,result.document.authorId,fields[1].second.first+1,fields[1].second.second-1,role);
                result.startup.append({"load_library",spelling,result.document.authorId,{},
                                       link(file,fields[1].second.first+1,fields[1].second.second-1,role)});
                continue;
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
            if((first=="view_transforms" || first=="view_transform_generators") && fields.size()==2) {
                bool ok=false;
                viewExpected=fields[1].first.toInt(&ok);
                if(!ok || viewExpected<0 || viewExpected>1000) {
                    issue(result,file,"view_transform_count","View transform count needs a nonnegative integer",
                          fields[1].second.first,result.document.authorId);
                    continue;
                }
                settings.viewTransformKind=QString::fromLatin1(first);
                settings.viewTransforms.clear(); settings.viewSwapColors.clear(); settings.viewTransformColors.clear();
                settingLink(0,"view_transform_kind");
                addLink(result,file,result.document.authorId,fields[1].second.first,fields[1].second.second,
                        "view_transform_count");
                pending=Pending::ViewTransforms; pendingOffset=line.begin;
                if(viewExpected==0) closePending();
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
            // 21n: `pdelta = EXPR` (also `delta`, any case) and `pscale = EXPR`
            // (also `scale`) follow a parameter's value or file in any order;
            // each value runs to the next such keyword (src/lexinit2.c reads a
            // constant expression) and a repeated keyword keeps the last.
            // Returns the first field of the keywords; the value spans are
            // linked as `delta` and `scale`.
            auto optimizationKeys=[&](Parameter &item,int from) {
                struct Key { int field; bool delta; qsizetype valueBegin; };
                QVector<Key> keys;
                for(int n=from;n<fields.size();++n) {
                    const auto word=fields[n].first.toLower();
                    const qsizetype eq=word.indexOf('=');
                    auto name=eq<0?word:word.left(eq);
                    if(name.endsWith(':')) name.chop(1);
                    const auto canonical=canonicalKeyword(name);
                    const bool isDelta=canonical=="pdelta" || canonical=="delta";
                    if(!isDelta && canonical!="scale") continue;
                    const auto &next=n+1<fields.size()?fields[n+1].first:QByteArray();
                    qsizetype valueBegin=-1;
                    if(eq>=0 && eq+1<word.size()) valueBegin=fields[n].second.first+eq+1;
                    else if(eq>=0 && n+1<fields.size()) valueBegin=fields[n+1].second.first;
                    else if(eq<0 && (next=="=" || next==":=") && n+2<fields.size()) valueBegin=fields[n+2].second.first;
                    else if(eq<0 && next.size()>1 && next.startsWith('=')) valueBegin=fields[n+1].second.first+1;
                    else if(eq<0 && next.size()>2 && next.startsWith(":=")) valueBegin=fields[n+1].second.first+2;
                    if(valueBegin<0) continue;
                    keys.append({n,isDelta,valueBegin});
                }
                QHash<bool,QPair<qsizetype,qsizetype>> spans;
                for(int k=0;k<keys.size();++k) {
                    const qsizetype stop=k+1<keys.size()?fields[keys[k+1].field-1].second.second
                                                        :fields.last().second.second;
                    const auto text=QString::fromUtf8(file.bytes.mid(keys[k].valueBegin,stop-keys[k].valueBegin)).trimmed();
                    (keys[k].delta?item.delta:item.scale)=text;
                    spans.insert(keys[k].delta,{keys[k].valueBegin,stop});
                }
                for(auto it=spans.cbegin();it!=spans.cend();++it)
                    addLink(result,file,item.authorId,it.value().first,it.value().second,it.key()?"delta":"scale");
                return keys.isEmpty()?int(fields.size()):keys.first().field;
            };
            // 21e: `parameter NAME parameter_file "FILE"` (src/lexinit2.c): the
            // values are read from FILE when the datafile loads.
            if((first=="parameter" || first=="optimizing_parameter") && fields.size()>=4 &&
               canonicalKeyword(fields[2].first)=="parameter_file") {
                const auto &name=fields[3].first;
                if(name.size()<2 || !name.startsWith('"') || !name.endsWith('"')) {
                    issue(result,file,"invalid_parameter_file","parameter_file needs a double-quoted file name "
                          "(engine error 1678)",fields[3].second.first);
                    continue;
                }
                Parameter item;
                item.name=QString::fromUtf8(fields[1].first);
                item.authorId=idFor(line,"parameter",item.name);
                item.optimizing=first=="optimizing_parameter";
                item.valueFile=QString::fromUtf8(name.mid(1,name.size()-2));
                if(optimizationKeys(item,4)!=4 && fields.size()>4) {
                    issue(result,file,"parameter_file_text","Only pdelta and pscale may follow a parameter_file name",
                          fields[4].second.first);
                    continue;
                }
                result.document.parameters.append(item);
                addLink(result,file,item.authorId,line.begin,line.contentEnd,QStringLiteral("primary"));
                const auto fileLink=link(file,fields[3].second.first+1,fields[3].second.second-1,"value_file");
                result.links[item.authorId].append(fileLink);
                result.startup.append({"parameter_file",item.valueFile,item.authorId,item.name,fileLink});
                continue;
            }
            if((first=="parameter" || first=="optimizing_parameter") && fields.size()>=4 &&
               fields[2].first=="=") {
                Parameter item;
                item.name=QString::fromUtf8(fields[1].first);
                item.authorId=idFor(line,"parameter",item.name);
                item.optimizing=first=="optimizing_parameter";
                const int end=optimizationKeys(item,4);
                item.value=QString::fromUtf8(file.bytes.mid(fields[3].second.first,
                    fields[end-1].second.second-fields[3].second.first)).trimmed();
                result.document.parameters.append(item);
                addLink(result,file,item.authorId,line.begin,line.contentEnd,QStringLiteral("primary"));
                addLink(result,file,item.authorId,fields[3].second.first,fields[end-1].second.second,"value");
                continue;
            }
            if(first=="constraint" && fields.size()>=2) {
                static const QSet<QByteArray> flagWords={"convex","nonnegative","nonpositive",
                                                         "nonwall","global"};
                int formula=-1,n=2;
                // 21j: `content_rank VALUE` is read with the flags (a
                // constant expression, measured on the header line).
                int rankBegin=-1,rankEnd=-1;
                while(n<fields.size()) {
                    const auto word=fields[n].first.toLower();
                    if(flagWords.contains(word)) { ++n; continue; }
                    if(word=="content_rank" && rankBegin<0) {
                        int m=n+1;
                        while(m<fields.size() && !flagWords.contains(fields[m].first.toLower()) &&
                              !canonicalKeyword(fields[m].first).startsWith("formula")) ++m;
                        if(m==n+1) break;
                        rankBegin=n+1; rankEnd=m; n=m;
                        continue;
                    }
                    break;
                }
                if(n<fields.size()) {
                    const auto word=canonicalKeyword(fields[n].first);
                    if(word=="formula:") formula=n+1;
                    else if(word=="formula") formula=n+1<fields.size() && fields[n+1].first==":"?n+2:n+1;
                }
                if(n==fields.size() || (formula>=0 && formula<fields.size())) {
                    Constraint item;
                    item.sourceLabel=QString::fromUtf8(fields[1].first);
                    item.authorId=idFor(line,"constraint",item.sourceLabel);
                    for(int k=2;k<n;++k) {
                        if(k>=rankBegin && k<rankEnd) continue;
                        const auto flag=fields[k].first.toLower();
                        item.convex|=flag=="convex"; item.nonnegative|=flag=="nonnegative";
                        item.nonpositive|=flag=="nonpositive"; item.nonwall|=flag=="nonwall";
                        item.global|=flag=="global";
                    }
                    addLink(result,file,item.authorId,line.begin,line.contentEnd,QStringLiteral("primary"));
                    if(rankBegin>=0) {
                        const auto begin=fields[rankBegin].second.first,end=fields[rankEnd-1].second.second;
                        item.integrands.contentRank=codeText(line,begin,end);
                        addLink(result,file,item.authorId,begin,end,"content_rank");
                    }
                    if(formula>=0) {
                        const auto begin=fields[formula].second.first,end=codeEnd(line);
                        item.formula=codeText(line,begin,end);
                        addLink(result,file,item.authorId,begin,end,"formula");
                    }
                    result.document.constraints.append(item); constraintIds.insert(item.sourceLabel.toLower(),item.authorId);
                    pending=Pending::Constraint; pendingIndex=result.document.constraints.size()-1;
                    pendingFormula=formula<0; pendingOffset=line.begin;
                    continue;
                }
            }
            if(first=="boundary" && fields.size()>=4 && canonicalKeyword(fields[2].first)=="parameter") {
                // 21j adds partner_hitting and content_rank VALUE, read after
                // the parameter count (measured: before it, error 1672).
                static const QSet<QByteArray> flagWords={"convex","nonwall","partner_hitting"};
                bool ok=false;
                const int count=QString::fromLatin1(fields[3].first).toInt(&ok);
                int n=4,rankBegin=-1,rankEnd=-1;
                while(n<fields.size()) {
                    const auto word=fields[n].first.toLower();
                    if(flagWords.contains(word)) { ++n; continue; }
                    if(word=="content_rank" && rankBegin<0) {
                        int m=n+1;
                        while(m<fields.size() && !flagWords.contains(fields[m].first.toLower())) ++m;
                        if(m==n+1) break;
                        rankBegin=n+1; rankEnd=m; n=m;
                        continue;
                    }
                    break;
                }
                if(ok && n==fields.size()) {
                    Boundary item;
                    item.sourceLabel=QString::fromUtf8(fields[1].first);
                    item.authorId=idFor(line,"boundary",item.sourceLabel);
                    item.parameterCount=count;
                    for(int k=4;k<n;++k) {
                        if(k>=rankBegin && k<rankEnd) continue;
                        const auto flag=fields[k].first.toLower();
                        item.convex|=flag=="convex"; item.nonwall|=flag=="nonwall";
                        item.partnerHitting|=flag=="partner_hitting";
                    }
                    addLink(result,file,item.authorId,line.begin,line.contentEnd,QStringLiteral("primary"));
                    if(rankBegin>=0) {
                        const auto begin=fields[rankBegin].second.first,end=fields[rankEnd-1].second.second;
                        item.integrands.contentRank=codeText(line,begin,end);
                        addLink(result,file,item.authorId,begin,end,"content_rank");
                    }
                    addLink(result,file,item.authorId,fields[3].second.first,fields[3].second.second,
                            "parameter_count");
                    result.document.boundaries.append(item); boundaryIds.insert(item.sourceLabel.toLower(),item.authorId);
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
                addLink(result,file,item.authorId,line.begin,line.contentEnd,QStringLiteral("primary"));
                addLink(result,file,item.authorId,fields[1].second.first,fields[1].second.second,"name");
                addLink(result,file,item.authorId,fields[3].second.first,fields[3].second.second,"method");
                int n=4;
                if(readInstanceWords(line,fields,n)==1) {
                    instanceIds.insert(item.name.toLower(),item.authorId);
                    continue;
                }
                result.links.remove(item.authorId);
                result.document.methodInstances.removeLast();
                keepOpaque(line,"Method instance with syntax not converted (integrand components on the "
                           "keyword line, or a keyword without its value)","data.methods");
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
                    addLink(result,file,item.authorId,line.begin,line.contentEnd,QStringLiteral("primary"));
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
                    keepOpaque(line,"Quantity declaration with syntax not converted (integrand components on "
                               "the keyword line, or a keyword without its value)","data.quantities");
                    continue;
                }
            }
            // 21d: doc/datafile.htm names sqgauss as a synonym, but the datafile
            // lexer does not know it (measured: SYNTAX ERROR 1106).
            if(first=="sqgauss") {
                issue(result,file,"unknown_keyword","sqgauss is not a datafile keyword (engine error 1106: "
                      "Illegal token); write squared_gaussian_curvature",fields[0].second.first);
                continue;
            }
            // 21x-array-headers: a global array in the header.  Keep the
            // initializer's exact text and link it for a preserving edit.
            if(first=="define" && fields.size()>=4 &&
               canonicalKeyword(fields[2].first)!="attribute") {
                static const QRegularExpression declaration(
                    "^\\s*define\\s+([A-Za-z_][A-Za-z_0-9]*)\\s+(real|integer)\\s*((?:\\[\\s*[0-9]+\\s*\\]\\s*)+)\\s*=\\s*(.+?)\\s*$",
                    QRegularExpression::CaseInsensitiveOption);
                const auto match=declaration.match(QString::fromUtf8(line.code));
                if(match.hasMatch()) {
                    HeaderArray item;
                    item.name=match.captured(1); item.type=match.captured(2).toLower();
                    item.initializer=match.captured(4);
                    item.authorId=idFor(line,"header_array",item.name);
                    static const QRegularExpression dimension("\\[\\s*([0-9]+)\\s*\\]");
                    for(auto size=dimension.globalMatch(match.captured(3));size.hasNext();)
                        item.sizes.append(size.next().captured(1).toInt());
                    result.document.headerArrays.append(item);
                    addLink(result,file,item.authorId,line.begin,line.contentEnd,QStringLiteral("primary"));
                    addLink(result,file,item.authorId,line.begin+match.capturedStart(1),
                            line.begin+match.capturedEnd(1),"name");
                    addLink(result,file,item.authorId,line.begin+match.capturedStart(4),
                            line.begin+match.capturedEnd(4),"initializer");
                    continue;
                }
            }
            // 21m: `define <element> attribute NAME TYPE[n]...` is a typed
            // declaration (src/lexinit.c DEFINE_): any section spelling of
            // the element type, the name as written, the datatype in any case
            // and one `[n]` per dimension (spaces allowed, measured).  The
            // engine evaluates the optional function block (FIX-747).
            if(first=="define" && fields.size()>=5 && canonicalKeyword(fields[2].first)=="attribute") {
                static const QHash<QByteArray,QString> elementWords={{"vertices","vertex"},{"edges","edge"},
                    {"faces","facet"},{"bodies","body"},{"facet_edges","facetedge"}};
                const auto element=elementWords.value(canonicalKeyword(fields[1].first));
                const auto typeBegin=fields[4].second.first,end=codeEnd(line);
                const auto rest=codeText(line,typeBegin,end);
                static const QRegularExpression shape("^([A-Za-z_][A-Za-z_0-9]*)((?:\\s*\\[[^\\]]*\\])*)\\s*(.*)$",
                                                      QRegularExpression::DotMatchesEverythingOption);
                const auto match=shape.match(rest);
                if(!element.isEmpty() && match.hasMatch()) {
                    const auto name=QString::fromUtf8(fields[3].first);
                    const auto tail=match.captured(3).trimmed();
                    int last=lineIndex;
                    QString function;
                    // Match one command block, ignoring braces in strings and comments.
                    // Preserve its bytes and the closing line's @author annotation.
                    static const QRegularExpression start(R"(^function\b)",QRegularExpression::CaseInsensitiveOption);
                    if(start.match(tail).hasMatch()) {
                        const auto begin=typeBegin+rest.left(match.capturedStart(3)).toUtf8().size();
                        int depth=0;
                        for(int k=tokenAtOrAfter(file.tokens,begin)+1;k<file.tokens.size();++k) {
                            const auto &token=file.tokens[k];
                            if(token.kind==SourceToken::Whitespace || token.kind==SourceToken::Comment) continue;
                            const char ch=file.bytes[token.byteBegin];
                            if(ch=='{') ++depth;
                            else if(!depth) break;
                            else if(ch=='}' && --depth==0) {
                                while(last+1<sourceLines.size() && sourceLines[last].contentEnd<token.byteEnd) ++last;
                                if(codeEnd(sourceLines[last])==token.byteEnd)
                                    function=QString::fromUtf8(file.bytes.mid(begin,token.byteEnd-begin));
                                break;
                            }
                        }
                    }
                    if(tail.isEmpty() || !function.isEmpty()) {
                        ExtraAttribute item;
                        item.function=function;
                        item.authorId=idFor(sourceLines[last],"attribute",name);
                        item.element=element; item.name=name; item.type=match.captured(1).toLower();
                        bool sizesOk=true;
                        int entries=1;
                        static const QRegularExpression size("\\[\\s*([^\\]]*?)\\s*\\]");
                        for(auto it=size.globalMatch(match.captured(2));it.hasNext();) {
                            const auto text=it.next().captured(1);
                            // lexinit.c reads a constant expression, then casts to int
                            // before checking the sign. Keep the source spelling in the link.
                            const auto number=result.document.advisoryValue(text);
                            if(!number || *number>=double(std::numeric_limits<int>::max())+1 ||
                               *number<=-1) {
                                const auto reason=number && *number<=-1
                                    ? " is negative after truncation (DATAFILE ERROR 1070)"
                                    : " needs a finite constant expression within the integer range";
                                issue(result,file,"attribute_size","Extra attribute "+name+" size '"+text+"'"+
                                      reason,fields[4].second.first);
                                sizesOk=false; break;
                            }
                            const int sizeValue=int(*number);
                            if(sizeValue && entries>std::numeric_limits<int>::max()/sizeValue) {
                                issue(result,file,"attribute_size","Extra attribute "+name+
                                      " has too many entries for the initializer",fields[4].second.first);
                                sizesOk=false; break;
                            }
                            entries*=sizeValue;
                            item.sizes.append(sizeValue);
                        }
                        if(!sizesOk) continue;
                        result.document.attributes.append(item);
                        attributeIndex.insert(name.toLower(),result.document.attributes.size()-1);
                        extraAttributeNames.insert(fields[3].first.toLower());
                        lineIndex=last;
                        addLink(result,file,item.authorId,line.begin,sourceLines[last].contentEnd,QStringLiteral("primary"));
                        addLink(result,file,item.authorId,fields[1].second.first,fields[1].second.second,"element");
                        addLink(result,file,item.authorId,fields[3].second.first,fields[3].second.second,"name");
                        continue;
                    }
                }
            }
            // 21k: a user extra attribute an element line may name (card 21m).
            if(first=="define" && fields.size()>3 && canonicalKeyword(fields[2].first)=="attribute")
                extraAttributeNames.insert(fields[3].first.toLower());
            unconvertedHeader=headerCoverage(first,unconvertedHeader);
            opaque(result,file,line.begin,line.end,"Unsupported datafile header syntax",
                   unconvertedHeader);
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
            const int dimension=result.document.settings.spaceDimension;
            bool plain=fields.size()==dimension+1 && attributeIndex.isEmpty() &&
                       quantityIds.isEmpty() && instanceIds.isEmpty();
            if(plain) for(int k=1;k<fields.size();++k) {
                const auto &text=fields[k].first;
                const char first=text[0];
                plain&=((first>='0' && first<='9') || first=='+' || first=='-' || first=='.') &&
                       !text.contains('(') && !text.contains(')');
            }
            // A plain row has exactly N single-word numeric expressions and
            // no qualifiers. Keep full expression/model validation below;
            // only skip the boundary/property/parenthesis bookkeeping.
            int boundaryAt=-1;
            if(!plain) for(int n=1;n<fields.size();++n)
                if(canonicalKeyword(fields[n].first)=="boundary") { boundaryAt=n; break; }
            const int wanted=boundaryAt>0?std::numeric_limits<int>::max()
                                          :result.document.settings.spaceDimension;
            QVector<QPair<qsizetype,qsizetype>> values;
            int n=plain?int(fields.size()):1;
            while(n<fields.size() && values.size()<wanted && !elementPropertyWord(fields[n].first) &&
                  !quantityName(fields[n].first) &&
                  (attributeIndex.isEmpty() || !attributeIndex.contains(QString::fromUtf8(fields[n].first).toLower()))) {
                int depth=0;
                auto count=[&](const QByteArray &text) {
                    for(const char ch: text) { if(ch=='(') ++depth; else if(ch==')') --depth; }
                };
                const auto begin=fields[n].second.first; auto end=fields[n].second.second;
                count(fields[n].first); ++n;
                while(depth>0 && n<fields.size()) { count(fields[n].first); end=fields[n].second.second; ++n; }
                values.append({begin,end});
            }
            if(!plain && boundaryAt<0 && values.size()<dimension) {
                issue(result,file,"invalid_vertex","Vertex "+label+" needs "+
                      QString::number(result.document.settings.spaceDimension)+" coordinates",line.begin);
                continue;
            }
            Vertex item; item.authorId=idFor(line,QStringLiteral("vertex"),label); item.sourceLabel=label;
            const int count=plain?dimension:int(values.size());
            item.coordinates.reserve(count);
            for(int k=0;k<count;++k) {
                const auto span=plain?fields[k+1].second:values[k];
                item.coordinates.append(plain?QString::fromUtf8(fields[k+1].first):
                                               codeText(line,span.first,span.second));
                addLink(result,file,item.authorId,span.first,span.second,coordinateRole(k,boundaryAt>0));
            }
            bool supported=true;
            const int properties=n;
            for(;n<fields.size();++n) {
                const auto property=canonicalKeyword(fields[n].first);
                if(property=="axial_point") {
                    item.properties.axialPoint=true;
                    addLink(result,file,item.authorId,fields[n].second.first,fields[n].second.second,"axial_point");
                } else if(property=="double_axial_point" && supported) {
                    // Keep this unsupported word and explain the engine's
                    // datafile error while preserving the other flags.
                    opaque(result,file,fields[n].second.first,fields[n].second.second,
                           doubleAxialGuidance(),"data.symmetry");
                } else if(elementFlagWord(fields[n].first,item.properties)) {
                } else if(property=="constraint" && n+1<fields.size() &&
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
                } else if(elementValueWord(line,fields,n,item.properties,item.authorId,"Vertex "+label)) {
                } else if(attributeWord(line,fields,n,item.properties.extras,item.authorId)) {
                } else if(quantityWord(fields,n,item.properties)) {
                } else { supported=false; break; }
            }
            result.document.vertices.append(item); vertexIds.insert(label,item.authorId);
            addLink(result,file,item.authorId,line.begin,line.contentEnd,QStringLiteral("primary"));
            if(!supported) opaque(result,file,fields[properties].second.first,line.end,
                "Unsupported vertex properties (not visually editable)",qualifierRow(fields,properties));
        } else if(section==Edges) {
            const bool lagrange=result.document.settings.order=="lagrange";
            const int headAt=lagrange?result.document.settings.lagrangeOrder+1:2;
            if(fields.size()<=headAt || !positiveLabel(fields[1].first) || !positiveLabel(fields[headAt].first)) {
                issue(result,file,"invalid_edge","Edge "+label+" needs two positive vertex labels",line.begin);
                continue;
            }
            Edge item; item.authorId=idFor(line,QStringLiteral("edge"),label); item.sourceLabel=label;
            bool supported=true;
            int propertiesAt=3;
            QString midpointLabel;
            QVector<QString> lagrangeLabels;
            if(result.document.settings.order=="quadratic" && fields.size()>3 && positiveLabel(fields[3].first)) {
                midpointLabel=QString::fromLatin1(fields[3].first);
                addLink(result,file,item.authorId,fields[3].second.first,fields[3].second.second,"midpoint");
                propertiesAt=4;
            }
            if(lagrange) {
                const int count=result.document.settings.lagrangeOrder-1;
                propertiesAt=headAt+1;
                for(int point=0;point<count;++point) {
                    const int at=point+2;
                    if(!positiveLabel(fields[at].first)) break;
                    lagrangeLabels.append(QString::fromLatin1(fields[at].first));
                    addLink(result,file,item.authorId,fields[at].second.first,
                            fields[at].second.second,"lagrange_point:"+QString::number(point));
                }
                if(lagrangeLabels.size()!=count)
                    issue(result,file,"lagrange_edge_count","Edge "+label+" needs "+QString::number(count)+
                          " interior points",line.begin,item.authorId);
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
                const auto property=canonicalKeyword(fields[n].first);
                if(property=="wrap" && n+1<fields.size()) {
                    item.wrapCode=codeText(line,fields[n+1].second.first,fields[n+1].second.second);
                    addLink(result,file,item.authorId,fields[n+1].second.first,fields[n+1].second.second,"wrap_code");
                    ++n;
                } else if(elementFlagWord(fields[n].first,item.properties)) {
                } else if(property=="constraint" && n+1<fields.size() &&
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
                } else if(elementValueWord(line,fields,n,item.properties,item.authorId,"Edge "+label)) {
                } else if(attributeWord(line,fields,n,item.properties.extras,item.authorId)) {
                } else if(quantityWord(fields,n,item.properties)) {
                } else supported=false;
            }
            result.document.edges.append(item); edgeIds.insert(label,item.authorId);
            pendingEdges.append({int(result.document.edges.size()-1),QString::fromLatin1(fields[1].first),
                QString::fromLatin1(fields[headAt].first),line.begin,midpointLabel,lagrangeLabels});
            addLink(result,file,item.authorId,line.begin,line.contentEnd,QStringLiteral("primary"));
            if(!supported) opaque(result,file,fields[propertiesAt].second.first,line.end,
                "Unsupported edge properties (not visually editable)",
                qualifierRow(fields,propertiesAt));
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
                const auto word=canonicalKeyword(fields[property].first);
                if(elementFlagWord(fields[property].first,item.properties)) {
                } else if(word=="constraint" && property+1<fields.size() &&
                        isDeclarationWord(constraintIds,fields[property+1].first)) {
                    while(property+1<fields.size() && isDeclarationWord(constraintIds,fields[property+1].first)) {
                        const auto id=declarationReference(constraintIds,fields[++property].first);
                        if(id.isEmpty()) issue(result,file,"missing_reference","Facet "+label+
                            " references an unknown constraint",fields[property].second.first,item.authorId);
                        else item.properties.constraints.append(id);
                    }
                } else if(elementValueWord(line,fields,property,item.properties,item.authorId,"Facet "+label)) {
                } else if(attributeWord(line,fields,property,item.properties.extras,item.authorId)) {
                } else if(quantityWord(fields,property,item.properties)) {
                } else supported=false;
            }
            result.document.facets.append(item); facetIds.insert(label,item.authorId); pendingSimplices.append(pending);
            addLink(result,file,item.authorId,line.begin,line.contentEnd,QStringLiteral("primary"));
            if(!supported) opaque(result,file,fields[n].second.first,line.end,
                "Unsupported facet properties (not visually editable)",qualifierRow(fields,n));
        } else if(section==Facets) {
            PendingFacet pending{int(result.document.facets.size()),{},line.begin};
            int n=1;
            while(n<fields.size() && signedLabel(fields[n].first)) {
                const auto text=QString::fromLatin1(fields[n].first);
                pending.refs.append({text.startsWith('-')?text.mid(1):text,text.startsWith('-')}); ++n;
            }
            QVector<QString> lagrangeLabels;
            if(result.document.settings.order=="lagrange" &&
               result.document.settings.representation=="soapfilm") {
                if(n>=fields.size() || canonicalKeyword(fields[n].first)!="vertices")
                    issue(result,file,"lagrange_vertices","Facet "+label+" needs a vertices lattice list",
                          line.begin);
                else {
                    ++n;
                    const int count=(result.document.settings.lagrangeOrder+1)*
                        (result.document.settings.lagrangeOrder+2)/2;
                    for(int point=0;point<count && n<fields.size();++point,++n) {
                        if(!positiveLabel(fields[n].first)) break;
                        lagrangeLabels.append(QString::fromLatin1(fields[n].first));
                    }
                    if(lagrangeLabels.size()!=count)
                        issue(result,file,"lagrange_facet_count","Facet "+label+" needs "+
                              QString::number(count)+" lattice points",line.begin);
                }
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
                const auto word=canonicalKeyword(fields[property].first);
                if(elementFlagWord(fields[property].first,item.properties)) {
                } else if(word=="constraint" && property+1<fields.size() &&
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
                } else if(elementValueWord(line,fields,property,item.properties,item.authorId,"Facet "+label)) {
                } else if(attributeWord(line,fields,property,item.properties.extras,item.authorId)) {
                } else if(quantityWord(fields,property,item.properties)) {
                } else supported=false;
            }
            pending.lagrangePoints=lagrangeLabels;
            result.document.facets.append(item); facetIds.insert(label,item.authorId); pendingFacets.append(pending);
            addLink(result,file,item.authorId,line.begin,line.contentEnd,QStringLiteral("primary"));
            if(!supported) opaque(result,file,fields[n].second.first,line.end,
                "Unsupported facet properties (not visually editable)",
                qualifierRow(fields,n));
        } else if(section==Bodies) {
            PendingBody pending{int(result.document.bodies.size()),{},line.begin};
            int n=1;
            while(n<fields.size() && signedLabel(fields[n].first)) {
                const auto text=QString::fromLatin1(fields[n].first);
                pending.refs.append({text.startsWith('-')?text.mid(1):text,text.startsWith('-')}); ++n;
            }
            // 21d: the engine takes a body of any number of facets; one
            // bounded partly by constraint content integrals may list only
            // one (fe/sphere.fe's liquid, measured: 1 body, energy
            // 2.94280904158206).  An open body is the model's warning.
            if(pending.refs.isEmpty()) {
                issue(result,file,"invalid_body","Body "+label+" needs at least one facet label",line.begin);
                continue;
            }
            Body item; item.authorId=idFor(line,"body",label); item.sourceLabel=label;
            while(n<fields.size()) {
                const auto property=canonicalKeyword(fields[n].first);
                // 21k: pressure, volconst and original, and constant
                // expressions that span words, each value linked by role.
                if((property=="volume" || property=="density" || property=="pressure" || property=="volconst" ||
                    property=="original") && n+1<fields.size() && !elementPropertyWord(fields[n+1].first)) {
                    const int end=valueEnd(fields,n+1,property!="original");
                    const auto text=codeText(line,fields[n+1].second.first,fields[end-1].second.second);
                    if(property=="volume") item.targetVolume=text;
                    else if(property=="density") item.density=text;
                    else if(property=="pressure") item.pressure=text;
                    else if(property=="volconst") item.volconst=text;
                    else item.original=text;
                    addLink(result,file,item.authorId,fields[n+1].second.first,fields[end-1].second.second,
                            QString::fromLatin1(property));
                    n=end;
                } else if(property=="opacity" || property=="colour" || property=="color" || property=="tag") {
                    issue(result,file,"value_not_read","Body "+label+": the datafile reader does not take '"+
                          QString::fromUtf8(fields[n].first)+"' on a body line (engine warning 2119)",
                          fields[n].second.first,item.authorId);
                    n=qMin<int>(n+2,fields.size());
                } else if(attributeWord(line,fields,n,item.extras,item.authorId)) {
                    ++n;   // 21m: the loop does not advance by itself
                } else if(ElementProperties probe; elementFlagWord(fields[n].first,probe)) {
                    // 21l: the body reader takes no element flag (measured).
                    issue(result,file,"flag_not_read","Body "+label+": the datafile reader does not take '"+
                          QString::fromUtf8(fields[n].first)+"' on a body line; it ignores it with warning 2119",
                          fields[n].second.first,item.authorId);
                    ++n;
                } else {
                    opaque(result,file,fields[n].second.first,line.end,
                        "Unsupported body properties (not visually editable)",qualifierRow(fields,n));
                    break;
                }
            }
            result.document.bodies.append(item); pendingBodies.append(pending);
            addLink(result,file,item.authorId,line.begin,line.contentEnd,QStringLiteral("primary"));
        }
    }

    closePending();
    // 21o: the header is read in order, so an evolution value may read only
    // the parameters declared above it.
    for(const auto &value:evolutionValues) {
        int index=0;
        for(const auto &parameter:result.document.parameters) {
            ++index;
            if(index<=value.parametersAbove) continue;
            const QRegularExpression word("(^|[^A-Za-z0-9_.])"+QRegularExpression::escape(parameter.name)+
                                          "($|[^A-Za-z0-9_])",QRegularExpression::CaseInsensitiveOption);
            if(word.match(value.text).hasMatch()) {
                issue(result,file,"parameter_below",value.keyword+" "+value.text+" reads parameter "+parameter.name+
                      ", declared below it; the header is read in order",value.offset);
                break;
            }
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
        for(const auto &label:pending.lagrangePoints) {
            const auto id=vertexIds.value(label);
            if(id.isEmpty()) issue(result,file,"missing_reference","Edge "+edge.sourceLabel+
                " Lagrange point references missing vertex "+label,pending.offset,edge.authorId);
            else edge.lagrangePoints.append(id);
        }
    }
    for(const auto &pending:pendingFacets) {
        auto &facet=result.document.facets[pending.index];
        for(const auto &label:pending.lagrangePoints) {
            const auto id=vertexIds.value(label);
            if(id.isEmpty()) issue(result,file,"missing_reference","Facet "+facet.sourceLabel+
                " Lagrange point references missing vertex "+label,pending.offset,facet.authorId);
            else facet.lagrangePoints.append(id);
        }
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
    // 21e: macro uses.  Every identifier token after a definition with its
    // name (case-sensitive; the latest earlier definition wins) is a use,
    // outside comments and strings; the read section only with keep_macros
    // (measured: without it `print SIDE` there is error 2381).  A use's
    // expansion rescans the replacement with the definitions in force at the
    // use, each substitution starting with a space as the lexer unputs it.
    {
        auto &macros=result.macros;
        const qsizetype readBegin=result.readSection?result.readSection->source.byteBegin:file.bytes.size();
        const bool keep=result.document.settings.keepMacros;
        auto definitionAt=[&](const QString &name,qsizetype position) {
            for(int d=macros.size()-1;d>=0;--d)
                if(macros[d].name==name && macros[d].source.byteEnd<=position) return d;
            return -1;
        };
        std::function<QString(int,qsizetype,int,bool &)> expand=[&](int d,qsizetype position,int depth,bool &endless) {
            if(depth>32) { endless=true; return QString(); }
            const auto body=macros[d].body.toUtf8();
            QString text;
            qsizetype copied=0;
            for(const auto &token:tokenize(body)) {
                if(token.kind!=SourceToken::Identifier) continue;
                const auto name=QString::fromUtf8(body.mid(token.byteBegin,token.byteEnd-token.byteBegin));
                const int inner=definitionAt(name,position);
                if(inner<0) continue;
                text+=QString::fromUtf8(body.mid(copied,token.byteBegin-copied))+" "+
                      expand(inner,position,depth+1,endless);
                copied=token.byteEnd;
                if(endless) break;
            }
            return text+QString::fromUtf8(body.mid(copied));
        };
        for(int d=0;d<macros.size();++d)
            for(int e=d-1;e>=0 && macros[d].redefines<0;--e) if(macros[e].name==macros[d].name) macros[d].redefines=e;
        for(const auto &token:file.tokens) {
            if(token.kind!=SourceToken::Identifier) continue;
            const qsizetype position=token.byteBegin;
            const bool inRead=position>=readBegin;
            if(inRead && !keep) continue;
            bool definition=false,inMacro=false;
            for(const auto &macro:macros) {
                if(position>=macro.source.byteBegin && position<macro.bodySource.byteBegin) definition=true;
                if(position>=macro.bodySource.byteBegin && position<macro.bodySource.byteEnd) inMacro=true;
            }
            if(definition) continue;
            const auto name=QString::fromUtf8(file.bytes.mid(position,token.byteEnd-position));
            const int d=definitionAt(name,position);
            if(d<0) continue;
            MacroUse use;
            use.source=link(file,position,token.byteEnd,"macro_use");
            use.inMacro=inMacro; use.inRead=inRead;
            bool endless=false;
            use.expansion=expand(d,position,0,endless).simplified();
            if(endless) {
                macros[d].recursive=true;
                if(!inMacro) issue(result,file,"macro_recursive","Macro "+name+" expands to itself without end; "
                    "the lexer rescans substitutions with no recursion check (doc/datafile.htm#macros)",position);
            }
            macros[d].uses.append(use);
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
    if(!ambiguous.isEmpty())
        result.identityChange="Identity changed: "+ambiguous.join(", ")+" could not be matched to one previous "
                              "node and got a new AuthorId. Selections and bindings to it no longer apply.";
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
    identity=parsed.identityChange;
    includeRecords=parsed.includes;
    opaqueRecords=parsed.opaque;
    aliasRecords=parsed.aliases;
    macroRecords=parsed.macros;
    readRecord=parsed.readSection;
    startupRecords=parsed.startup;
    if(currentValid) {
        lastValid=parsed.document;
        validLinks=parsed.links;
        projectionGeneration=root.generation;
        haveValid=true;
    }
    return currentValid;
}

QStringList SourceDocument::keptSource() const
{
    QStringList kept;
    if(!macroRecords.isEmpty()) kept<<QString("%1 macro definition(s)").arg(macroRecords.size());
    if(readRecord) kept<<(readRecord->hasCode?QString("the read section (a program)"):QString("the read section"));
    if(!includeRecords.isEmpty()) kept<<QString("%1 #include line(s)").arg(includeRecords.size());
    return kept;
}

std::optional<QByteArray> SourceDocument::withMacroBody(int index,const QString &body,QString *why) const
{
    auto refuse=[&](const QString &reason) -> std::optional<QByteArray> {
        if(why) *why=reason;
        return std::nullopt;
    };
    if(index<0 || index>=macroRecords.size()) return refuse("there is no such macro");
    const auto text=body.trimmed().toUtf8();
    if(text.contains('\n') || text.contains('\r')) return refuse("a macro replacement is one line");
    // `//` would end the replacement; a backslash would continue it.
    if(text.contains("//")) return refuse("a macro replacement cannot hold //, which starts a comment");
    if(text.contains('\\')) return refuse("a macro replacement cannot hold a backslash, the line continuation");
    const auto &macro=macroRecords[index];
    auto bytes=root.bytes;
    auto begin=macro.bodySource.byteBegin,end=macro.bodySource.byteEnd;
    // An empty replacement is written after one space.
    const QByteArray insert=(begin==end && begin==macro.nameSource.byteEnd && !text.isEmpty())?" "+text:text;
    bytes.replace(begin,end-begin,insert);
    return bytes;
}

QString doubleAxialGuidance()
{
    return "double_axial_point is named in doc/model.htm (flip_rotate) but src/datafile.lex has no such "
           "keyword: Evolver 2.70a rejects it with datafile error 2105. Use axial_point, the vertex flag "
           "src/check.c tests for points on a symmetry axis. The vertex must be first on each incident edge";
}

FileResolution resolveEngineFile(const QString &spelling,const QString &kind,
                                 const QString &workingDirectory,const QString &evolverPath)
{
    FileResolution result;
    const QDir working(workingDirectory.isEmpty()?QDir::currentPath():workingDirectory);
    QStringList directories;
    for(const auto &entry:evolverPath.split(QDir::listSeparator(),Qt::SkipEmptyParts)) directories<<entry;
    auto candidate=[&](const QString &path) {
        const auto absolute=QFileInfo(working,path).absoluteFilePath();
        result.tried<<QDir::toNativeSeparators(absolute);
        if(result.path.isEmpty() && QFileInfo(absolute).isFile()) result.path=absolute;
    };
    if(kind=="load_library") {
        candidate(spelling);
        for(const auto &directory:directories) candidate(QDir(directory).filePath(spelling));
    } else {
        for(const auto &name:{spelling,spelling+".fe"}) {
            candidate(name);
            for(const auto &directory:directories) candidate(QDir(directory).filePath(name));
        }
    }
    if(result.path.isEmpty())
        result.why=QString("\"%1\" is not in the engine's working directory (%2)%3").arg(spelling,
            QDir::toNativeSeparators(working.absolutePath()),
            directories.isEmpty()?QString(" and EVOLVERPATH is not set"):
                                  QString(" nor on EVOLVERPATH (%1)").arg(directories.join(QDir::listSeparator())));
    return result;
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
    includeRecords=parsed.includes; opaqueRecords=parsed.opaque; aliasRecords=parsed.aliases;
    macroRecords=parsed.macros; readRecord=parsed.readSection; startupRecords=parsed.startup;   // 21e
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

// ---- 21c preserving patches ------------------------------------------------

namespace {

struct PatchNode { QString kind; AuthorId id; QString label; };

const QStringList &patchKinds()
{
    // 21m: extra attributes first, as the emission writes them; 21n: warning
    // controls before them.
    static const QStringList kinds={"warning","attribute","header_array","parameter","constraint","boundary","method_instance","quantity",
                                    "vertex","edge","facet","body"};
    return kinds;
}

QVector<PatchNode> patchNodes(const ModelDocument &d,const QString &kind)
{
    QVector<PatchNode> r;
    if(kind=="warning") for(const auto &x:d.warningControls)
        r.append({kind,x.authorId,QString(x.suppress?"suppress_warning ":"unsuppress_warning ")+QString::number(x.number)});
    if(kind=="attribute") for(const auto &x:d.attributes) r.append({kind,x.authorId,x.name});
    if(kind=="header_array") for(const auto &x:d.headerArrays) r.append({kind,x.authorId,x.name});
    if(kind=="parameter") for(const auto &x:d.parameters) r.append({kind,x.authorId,x.name});
    if(kind=="constraint") for(const auto &x:d.constraints) r.append({kind,x.authorId,x.sourceLabel});
    if(kind=="boundary") for(const auto &x:d.boundaries) r.append({kind,x.authorId,x.sourceLabel});
    if(kind=="method_instance") for(const auto &x:d.methodInstances) r.append({kind,x.authorId,x.name});
    if(kind=="quantity") for(const auto &x:d.quantities) r.append({kind,x.authorId,x.name});
    if(kind=="vertex") for(const auto &x:d.vertices) r.append({kind,x.authorId,x.sourceLabel});
    if(kind=="edge") for(const auto &x:d.edges) r.append({kind,x.authorId,x.sourceLabel});
    if(kind=="facet") for(const auto &x:d.facets) r.append({kind,x.authorId,x.sourceLabel});
    if(kind=="body") for(const auto &x:d.bodies) r.append({kind,x.authorId,x.sourceLabel});
    return r;
}

QString kindName(const QString &kind)
{
    return kind=="method_instance"?"method instance":kind=="attribute"?"extra attribute":
           kind=="header_array"?"header array":
           kind=="warning"?"warning control":kind;
}

// A canonical line without its `// @author` (or midpoint) comment.
QByteArray withoutComment(QByteArray line)
{
    bool quote=false;
    for(qsizetype n=0;n+1<line.size();++n) {
        if(line[n]=='"') quote=!quote;
        if(!quote && line[n]=='/' && line[n+1]=='/') { line.truncate(n); break; }
    }
    while(!line.isEmpty() && isSpace(line.back())) line.chop(1);
    return line;
}

struct CanonicalLine { QString role; QByteArray full; QByteArray code; };

// Each node's canonical lines, by AuthorId; the document's setting lines
// go to `settings`.  A quadratic edge's generated midpoint vertex line is
// derived output (the engine makes it from the edge), not source.
QHash<AuthorId,QVector<CanonicalLine>> canonicalLines(const ModelDocument &d,QVector<CanonicalLine> &settings)
{
    const auto emission=d.emitCanonical();
    QHash<AuthorId,QVector<CanonicalLine>> result;
    for(const auto &span:emission.spans) {
        auto full=emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin);
        while(full.endsWith('\n') || full.endsWith('\r')) full.chop(1);
        if(span.authorId==d.authorId) {
            if(span.role!="section" && span.role!="document" && span.role!="identity" &&
               span.role!="startup_display")   // 21t1: a read-section line, patched on its own
                settings.append({span.role,full,withoutComment(full)});
            continue;
        }
        if(span.role=="midpoint" || span.role=="lagrange_edge_point" ||
           span.role=="lagrange_facet_point") continue;
        result[span.authorId].append({span.role,full,withoutComment(full)});
    }
    return result;
}

// 21m: `exact` units are inserted as their own bytes (an initializer keeps
// its commas), not as their words joined by spaces.
struct Word { QByteArray text; qsizetype begin=0,end=0; QByteArray key={}; bool exact=false; };

// Whitespace-separated words; a parenthesized group or a string is one word,
// as the element readers take a parenthesized value.
QVector<Word> groupedWords(const QByteArray &code,qsizetype base)
{
    QVector<Word> result;
    qsizetype at=0;
    auto separator=[](char ch) { return isSpace(ch) || ch==','; };
    while(at<code.size()) {
        while(at<code.size() && separator(code[at])) ++at;
        if(at==code.size()) break;
        const auto begin=at;
        int depth=0; bool quote=false;
        while(at<code.size()) {
            const char ch=code[at];
            if(quote) { if(ch=='\\') ++at; else if(ch=='"') quote=false; ++at; continue; }
            if(ch=='"') quote=true;
            else if(ch=='(') ++depth;
            else if(ch==')') --depth;
            else if(separator(ch) && depth<=0) break;
            ++at;
        }
        result.append({code.mid(begin,at-begin),base+begin,base+at});
    }
    return result;
}

// Longest common subsequence of two word lists: matched (left, right) pairs.
template<typename Equal>
QVector<QPair<int,int>> commonWords(int n,int m,Equal equal)
{
    QVector<int> table((n+1)*(m+1),0);
    auto cell=[&](int i,int j) -> int & { return table[i*(m+1)+j]; };
    for(int i=n-1;i>=0;--i) for(int j=m-1;j>=0;--j)
        cell(i,j)=equal(i,j)?cell(i+1,j+1)+1:qMax(cell(i+1,j),cell(i,j+1));
    QVector<QPair<int,int>> pairs;
    int i=0,j=0;
    while(i<n && j<m) {
        if(equal(i,j)) { pairs.append({i,j}); ++i; ++j; }
        else if(cell(i+1,j)>=cell(i,j+1)) ++i;
        else ++j;
    }
    return pairs;
}

// A file word and a canonical word name the same thing (keywords ignore
// case; `constraints` is the plural spelling the emission writes singular).
QByteArray normalWord(QByteArray word)
{
    word=canonicalKeyword(word);   // 21d: every alias spelling
    if(word=="colour") return "color";
    return word;
}

// An element property keyword and its value are one unit (`boundary 1`,
// `density 0`); `constraint` takes every label that follows it.  Units are
// compared by their normalized words.  21m: an extra attribute name (lower
// case in `extras`) takes every word of its initializer up to the next
// property word or attribute name.
QVector<Word> propertyUnits(const QVector<Word> &words,const QSet<QByteArray> &extras={})
{
    static const QSet<QByteArray> valued={"boundary","density","color","tag","original","volume",
        "pressure","volconst","method","quantity","wrap","phase","opacity","frontcolor","backcolor",
        "actual_volume","pdelta","scale"};
    QVector<Word> result;
    for(int n=0;n<words.size();++n) {
        Word unit=words[n];
        unit.key=normalWord(unit.text);
        const bool constraint=unit.key=="constraint";
        if(n>0 && extras.contains(unit.text.toLower())) {
            unit.exact=true;
            while(n+1<words.size() && !elementPropertyWord(words[n+1].text) &&
                  !extras.contains(words[n+1].text.toLower())) {
                unit.text+=" "+words[n+1].text; unit.key+=" "+normalWord(words[n+1].text);
                unit.end=words[++n].end;
            }
        } else if(n>0 && (constraint || valued.contains(unit.key))) {
            if(n+1<words.size() && words[n+1].text=="=" && !constraint) {   // pdelta = x
                unit.text+=" ="; unit.key+=" ="; unit.end=words[++n].end;
            }
            while(n+1<words.size() && !elementPropertyWord(words[n+1].text) &&
                  !extras.contains(words[n+1].text.toLower())) {
                unit.text+=" "+words[n+1].text; unit.key+=" "+normalWord(words[n+1].text);
                unit.end=words[++n].end;
                if(!constraint) break;
            }
        }
        // 21m: consecutive constraint units are one list, so `constraint
        // 1,2` in a text matches the emission's `constraint 1  constraint 2`
        // (fe/relaxed.fe); the list's key is its labels in order.
        if(!result.isEmpty() && result.last().key.startsWith("constraint ") && unit.key.startsWith("constraint ") &&
           unit.key!="constraint") {
            auto &list=result.last();
            list.text+=" "+unit.text; list.key+=unit.key.mid(QByteArray("constraint").size());
            list.end=unit.end;
            continue;
        }
        result.append(unit);
    }
    return result;
}

} // namespace

// Large string models spend most of a preserving edit serializing the same
// vertices and edges to JSON twice.  Compare those fields directly, then use
// the existing JSON shape for the small non-element part of the document.
// Other representations keep the original comparison below.
static bool sameModel(const ModelDocument &a,const ModelDocument &b)
{
    if(a.vertices.size()!=b.vertices.size() || a.edges.size()!=b.edges.size()) return false;
    if(!a.facets.isEmpty() || !b.facets.isEmpty() || !a.bodies.isEmpty() || !b.bodies.isEmpty())
        return a.toJson()==b.toJson();
    auto properties=[](const ElementProperties &x,const ElementProperties &y) {
        return x.fixed==y.fixed && x.noRefine==y.noRefine && x.constraints==y.constraints &&
            x.boundary==y.boundary && x.quantities==y.quantities && x.color==y.color &&
            x.frontColor==y.frontColor && x.backColor==y.backColor && x.density==y.density &&
            x.opacity==y.opacity && x.tag==y.tag && x.original==y.original && x.efixed==y.efixed && x.bare==y.bare &&
            x.hitPartner==y.hitPartner && x.axialPoint==y.axialPoint && x.noncontent==y.noncontent &&
            x.noDisplay==y.noDisplay && x.extras==y.extras;
    };
    for(int i=0;i<a.vertices.size();++i) {
        const auto &x=a.vertices[i],&y=b.vertices[i];
        if(x.authorId!=y.authorId || x.sourceLabel!=y.sourceLabel ||
           x.coordinates!=y.coordinates || !properties(x.properties,y.properties))
            return a.toJson()==b.toJson();
    }
    for(int i=0;i<a.edges.size();++i) {
        const auto &x=a.edges[i],&y=b.edges[i];
        if(x.authorId!=y.authorId || x.sourceLabel!=y.sourceLabel || x.tail!=y.tail || x.head!=y.head ||
           x.midpoint!=y.midpoint || x.wrap!=y.wrap || x.wrapCode!=y.wrapCode ||
           x.lagrangePoints!=y.lagrangePoints || !properties(x.properties,y.properties))
            return a.toJson()==b.toJson();
    }
    ModelDocument restA=a,restB=b;
    restA.vertices.clear(); restA.edges.clear();
    restB.vertices.clear(); restB.edges.clear();
    return restA.toJson()==restB.toJson();
}

std::optional<QByteArray> SourceDocument::patchModel(const QByteArray &source,const ModelDocument &from,
                                                     const ModelDocument &to,QString *why,
                                                     const SourceDocument *cachedBase,SourceDocument *readback)
{
    auto refuse=[&](const QString &reason) -> std::optional<QByteArray> {
        if(why) *why=reason;
        return std::nullopt;
    };
    if(to.vertices.size()==from.vertices.size() && to.edges.size()==from.edges.size() &&
       to.facets.size()==from.facets.size() && to.bodies.size()==from.bodies.size() &&
       to.parameters.size()==from.parameters.size() && to.constraints.size()==from.constraints.size() &&
       to.boundaries.size()==from.boundaries.size() && to.methodInstances.size()==from.methodInstances.size() &&
       to.quantities.size()==from.quantities.size() && to.headerArrays.size()==from.headerArrays.size() &&
       to.attributes.size()==from.attributes.size() && to.warningControls.size()==from.warningControls.size() &&
       sameModel(to,from)) {
        if(readback) *readback=cachedBase && cachedBase->sourceBytes()==source?
                               *cachedBase:importRoot(source,{},&from);
        return source;
    }
    const bool trustedBase=cachedBase && cachedBase->currentTextValid() && cachedBase->sourceBytes()==source;
    SourceDocument importedBase;
    if(!trustedBase) importedBase=importRoot(source,{},&from);
    const auto &base=trustedBase?*cachedBase:importedBase;
    if(!base.currentTextValid() || (!trustedBase && !sameModel(base.document(),from)))
        return refuse("the kept text does not import as the current model");

    // A single appended linear vertex or edge needs only its canonical line.
    // Compare the whole unchanged model first, and still import and compare
    // the complete patched file below. More general edits use the patcher.
    if(from.settings.order=="linear" && from.facets.isEmpty() && from.bodies.isEmpty()) {
        const bool vertex=to.vertices.size()==from.vertices.size()+1 && !from.vertices.isEmpty() &&
                          to.edges.size()==from.edges.size();
        const bool edge=to.edges.size()==from.edges.size()+1 && !from.edges.isEmpty() &&
                        to.vertices.size()==from.vertices.size();
        if(vertex || edge) {
            ModelDocument unchanged=to;
            const AuthorId appended=vertex?to.vertices.last().authorId:to.edges.last().authorId;
            const AuthorId sibling=vertex?from.vertices.last().authorId:from.edges.last().authorId;
            if(vertex) unchanged.vertices.removeLast(); else unchanged.edges.removeLast();
            if(sameModel(unchanged,from)) {
                std::optional<SourceLink> primary;
                bool continuation=false;
                for(const auto &link:base.links(sibling)) {
                    if(link.role=="primary") primary=link;
                    if(link.role=="continuation") continuation=true;
                }
                // A following qualifier is part of the sibling's unit,
                // even across blank or comment lines. Leave that case to
                // the general patcher's continuation/comment ownership.
                if(primary) for(int i=primary->tokenEnd;i<base.rootFile().tokens.size();++i) {
                    const auto &token=base.rootFile().tokens[i];
                    if(token.kind==SourceToken::Whitespace || token.kind==SourceToken::Comment) continue;
                    const auto word=source.mid(token.byteBegin,token.byteEnd-token.byteBegin);
                    continuation|=!positiveLabel(word) && !sectionKeyword(canonicalKeyword(word)) &&
                                  canonicalKeyword(word)!="read";
                    break;
                }
                if(primary && !continuation &&
                   !source.mid(primary->byteBegin,primary->byteEnd-primary->byteBegin).contains('\n')) {
                    ModelDocument single=to;
                    single.vertices.clear(); single.edges.clear();
                    if(vertex) single.vertices.append(to.vertices.last());
                    else {
                        const auto &added=to.edges.last();
                        for(const auto &item:to.vertices)
                            if(item.authorId==added.tail || item.authorId==added.head) single.vertices.append(item);
                        single.edges.append(added);
                    }
                    QVector<CanonicalLine> ignored;
                    const auto emitted=canonicalLines(single,ignored).value(appended);
                    if(emitted.size()==1) {
                        auto position=primary->byteEnd;
                        while(position<source.size() && source[position]!='\n') ++position;
                        if(position<source.size()) ++position;
                        const QByteArray newline=source.contains("\r\n")?"\r\n":"\n";
                        QByteArray text=(source.contains("// @author ")?emitted[0].full:emitted[0].code)+newline;
                        if(position>0 && source[position-1]!='\n') text.prepend(newline);
                        QByteArray patched=source;
                        patched.insert(position,text);
                        const auto check=importRoot(patched,{},&to);
                        if(check.currentTextValid() && sameModel(check.document(),to)) {
                            if(readback) *readback=check;
                            return patched;
                        }
                    }
                }
            }
        }
    }
    struct Edit { qsizetype begin,end; QByteArray text; int order; };
    QVector<Edit> edits;
    int order=0;
    auto linkOf=[&](const AuthorId &id,const QString &role) -> std::optional<SourceLink> {
        std::optional<SourceLink> found;
        for(const auto &link:base.links(id)) if(link.role==role) {
            if(found) return std::nullopt;
            found=link;
        }
        return found;
    };

    // ---- 1. linked fields: only their differing middle bytes ------------------
    ModelDocument mid=to;
    auto indices=[](const auto &items) {
        QHash<AuthorId,int> result;
        result.reserve(items.size());
        for(int i=0;i<items.size();++i) result.insert(items[i].authorId,i);
        return result;
    };
    const auto vertexIndices=indices(from.vertices),edgeIndices=indices(from.edges),
               facetIndices=indices(from.facets),bodyIndices=indices(from.bodies);
    auto field=[&](const AuthorId &id,const QString &role,const QString &old,QString &value) {
        if(old==value) return;
        const auto found=linkOf(id,role);
        const auto text=value.toUtf8();
        if(!found || text.trimmed().isEmpty() || text.contains('\n') || text.contains('\r')) return;
        const auto was=source.mid(found->byteBegin,found->byteEnd-found->byteBegin);
        qsizetype prefix=0;
        while(prefix<was.size() && prefix<text.size() && was[prefix]==text[prefix]) ++prefix;
        qsizetype suffix=0;
        while(suffix<was.size()-prefix && suffix<text.size()-prefix &&
              was[was.size()-1-suffix]==text[text.size()-1-suffix]) ++suffix;
        edits.append({found->byteBegin+prefix,found->byteEnd-suffix,text.mid(prefix,text.size()-prefix-suffix),order++});
        value=old;
    };
    for(auto &item:mid.parameters) for(const auto &was:from.parameters)
        if(was.authorId==item.authorId) {
            field(was.authorId,"value",was.value,item.value);
            // 21n: a pdelta or pscale that stays present.
            if(!was.delta.isEmpty() && !item.delta.isEmpty()) field(was.authorId,"delta",was.delta,item.delta);
            if(!was.scale.isEmpty() && !item.scale.isEmpty()) field(was.authorId,"scale",was.scale,item.scale);
        }
    for(auto &item:mid.headerArrays) for(const auto &was:from.headerArrays)
        if(was.authorId==item.authorId && was.sizes==item.sizes && was.type==item.type)
            field(was.authorId,"initializer",was.initializer,item.initializer);
    // 21n: the tolerances and a warning control's number.
    if(!from.settings.constraintTolerance.isEmpty() && !mid.settings.constraintTolerance.isEmpty())
        field(from.authorId,"constraint_tolerance",from.settings.constraintTolerance,mid.settings.constraintTolerance);
    if(!from.settings.scaleLimit.isEmpty() && !mid.settings.scaleLimit.isEmpty())
        field(from.authorId,"scale_limit",from.settings.scaleLimit,mid.settings.scaleLimit);
    if(!from.settings.gravityConstant.isEmpty() && !mid.settings.gravityConstant.isEmpty())
        field(from.authorId,"gravity_constant",from.settings.gravityConstant,mid.settings.gravityConstant);
    for(auto it=from.settings.legacyEnergies.cbegin();it!=from.settings.legacyEnergies.cend();++it)
        if(!it.value().isEmpty() && mid.settings.legacyEnergies.contains(it.key()) &&
           !mid.settings.legacyEnergies.value(it.key()).isEmpty()) {
            auto &now=mid.settings.legacyEnergies[it.key()];
            field(from.authorId,it.key(),it.value(),now);
        }
    for(auto it=from.settings.physicalSettings.cbegin();it!=from.settings.physicalSettings.cend();++it)
        if(!it.value().isEmpty() && mid.settings.physicalSettings.contains(it.key())) {
            auto &now=mid.settings.physicalSettings[it.key()];
            field(from.authorId,it.key(),it.value(),now);
        }
    for(int row=0;row<from.settings.mobilityTensor.size() && row<mid.settings.mobilityTensor.size();++row)
        for(int column=0;column<from.settings.mobilityTensor[row].size() &&
                column<mid.settings.mobilityTensor[row].size();++column) {
            auto &now=mid.settings.mobilityTensor[row][column];
            field(from.authorId,"mobility_tensor:"+QString::number(row)+":"+QString::number(column),
                  from.settings.mobilityTensor[row][column],now);
        }
    // 21u: metric, view and display values of a setting that stays present.
    {
        const auto &was=from.settings.metricView;
        auto &now=mid.settings.metricView;
        auto grid=[&](const QString &role,const QVector<QVector<QString>> &a,QVector<QVector<QString>> &b) {
            if(a.size()!=b.size()) return;
            for(int i=0;i<a.size();++i) if(a[i].size()==b[i].size())
                for(int j=0;j<a[i].size();++j)
                    field(from.authorId,role+":"+QString::number(i)+":"+QString::number(j),a[i][j],b[i][j]);
        };
        auto list=[&](const QString &role,const QVector<QString> &a,QVector<QString> &b) {
            if(a.size()==b.size()) for(int k=0;k<a.size();++k)
                field(from.authorId,role+":"+QString::number(k),a[k],b[k]);
        };
        if(was.metricKind==now.metricKind) {
            grid("metric",was.metric,now.metric);
            if(!was.conformalMetric.isEmpty() && !now.conformalMetric.isEmpty())
                field(from.authorId,"conformal_metric",was.conformalMetric,now.conformalMetric);
        }
        grid("view_matrix",was.viewMatrix,now.viewMatrix);
        grid("clip_coeff",was.clipCoeff,now.clipCoeff);
        list("display_origin",was.displayOrigin,now.displayOrigin);
        list("slice_coeff",was.sliceCoeff,now.sliceCoeff);
        if(!was.zoomVertex.isEmpty() && !now.zoomVertex.isEmpty())
            field(from.authorId,"zoom_vertex",was.zoomVertex,now.zoomVertex);
        if(!was.zoomRadius.isEmpty() && !now.zoomRadius.isEmpty())
            field(from.authorId,"zoom_radius",was.zoomRadius,now.zoomRadius);
    }
    // 21o: an autochop length, diffusion coefficient or scale that stays present.
    {
        const auto &was=from.settings.evolution;
        auto &now=mid.settings.evolution;
        if(!was.autochop.isEmpty() && !now.autochop.isEmpty()) field(from.authorId,"autochop",was.autochop,now.autochop);
        if(!was.diffusion.isEmpty() && !now.diffusion.isEmpty())
            field(from.authorId,"diffusion",was.diffusion,now.diffusion);
        if(!was.scale.isEmpty() && !now.scale.isEmpty()) field(from.authorId,"scale",was.scale,now.scale);
    }
    for(auto &item:mid.warningControls) for(const auto &was:from.warningControls)
        if(was.authorId==item.authorId && was.number!=item.number && was.suppress==item.suppress) {
            QString number=QString::number(item.number);
            field(was.authorId,"number",QString::number(was.number),number);
            if(number==QString::number(was.number)) item.number=was.number;
        }
    for(auto &item:mid.constraints) for(const auto &was:from.constraints)
        if(was.authorId==item.authorId) field(was.authorId,"formula",was.formula,item.formula);
    for(auto &item:mid.boundaries) for(const auto &was:from.boundaries)
        if(was.authorId==item.authorId && was.components.size()==item.components.size())
            for(int k=0;k<item.components.size();++k)
                field(was.authorId,"component_formula:"+QString::number(k),was.components[k],item.components[k]);
    // 21j: integrand components and content_rank of kept blocks.
    auto integrandFields=[&](const AuthorId &id,const DeclarationIntegrands &was,DeclarationIntegrands &item) {
        if(was.energy.size()==item.energy.size())
            for(int k=0;k<item.energy.size();++k)
                field(id,"energy_formula:"+QString::number(k),was.energy[k],item.energy[k]);
        if(was.content.size()==item.content.size())
            for(int k=0;k<item.content.size();++k)
                field(id,"content_formula:"+QString::number(k),was.content[k],item.content[k]);
        if(!was.contentRank.isEmpty() && !item.contentRank.isEmpty())
            field(id,"content_rank",was.contentRank,item.contentRank);
    };
    for(auto &item:mid.constraints) for(const auto &was:from.constraints)
        if(was.authorId==item.authorId) integrandFields(was.authorId,was.integrands,item.integrands);
    for(auto &item:mid.boundaries) for(const auto &was:from.boundaries)
        if(was.authorId==item.authorId) integrandFields(was.authorId,was.integrands,item.integrands);
    for(auto &item:mid.vertices) if(vertexIndices.contains(item.authorId)) {
        const auto &was=from.vertices[vertexIndices.value(item.authorId)];
        if(was.coordinates.size()==item.coordinates.size() &&
           was.properties.boundary==item.properties.boundary) {
            const QString role=was.properties.boundary.isEmpty()?"coordinate:":"boundary_parameter:";
            for(int k=0;k<item.coordinates.size();++k)
                field(was.authorId,role+QString::number(k),was.coordinates[k],item.coordinates[k]);
        }
    }
    for(auto &item:mid.bodies) for(const auto &was:from.bodies)
        if(was.authorId==item.authorId && was.targetVolume && item.targetVolume)
            field(was.authorId,"volume",*was.targetVolume,*item.targetVolume);
    // 21k: element values that stay present are patched in place.
    auto valueField=[&](const AuthorId &id,const QString &role,const QString &was,QString &now) {
        if(!was.isEmpty() && !now.isEmpty()) field(id,role,was,now);
    };
    // 21m: an extra attribute value that stays present on its element.
    auto extraFields=[&](const AuthorId &id,const QVector<AttributeValue> &was,QVector<AttributeValue> &now) {
        for(auto &value:now) for(const auto &old:was)
            if(old.attribute==value.attribute) { valueField(id,"extra:"+value.attribute,old.value,value.value); break; }
    };
    auto elementValueFields=[&](const AuthorId &id,const ElementProperties &was,ElementProperties &now) {
        valueField(id,"color",was.color,now.color); valueField(id,"frontcolor",was.frontColor,now.frontColor);
        valueField(id,"backcolor",was.backColor,now.backColor); valueField(id,"density",was.density,now.density);
        valueField(id,"opacity",was.opacity,now.opacity); valueField(id,"tag",was.tag,now.tag); valueField(id,"original",was.original,now.original);
        extraFields(id,was.extras,now.extras);
    };
    for(auto &item:mid.vertices) if(vertexIndices.contains(item.authorId)) {
        const auto &was=from.vertices[vertexIndices.value(item.authorId)];
        elementValueFields(was.authorId,was.properties,item.properties);
    }
    for(auto &item:mid.edges) if(edgeIndices.contains(item.authorId)) {
        const auto &was=from.edges[edgeIndices.value(item.authorId)];
        elementValueFields(was.authorId,was.properties,item.properties);
    }
    for(auto &item:mid.facets) if(facetIndices.contains(item.authorId)) {
        const auto &was=from.facets[facetIndices.value(item.authorId)];
        elementValueFields(was.authorId,was.properties,item.properties);
    }
    for(auto &item:mid.bodies) if(bodyIndices.contains(item.authorId)) {
        const auto &was=from.bodies[bodyIndices.value(item.authorId)];
        if(was.density && item.density) field(was.authorId,"density",*was.density,*item.density);
        valueField(was.authorId,"pressure",was.pressure,item.pressure);
        valueField(was.authorId,"volconst",was.volconst,item.volconst);
        valueField(was.authorId,"original",was.original,item.original);
        extraFields(was.authorId,was.extras,item.extras);
    }
    // Method integrands: a named instance's, or a quantity's inline method's
    // (roles prefixed method:i:), each component its own field.
    auto integrands=[&](const AuthorId &owner,const QString &prefix,const MethodInstance &was,MethodInstance &item) {
        if(!was.scalarIntegrand.isEmpty() && !item.scalarIntegrand.isEmpty())
            field(owner,prefix+"scalar_formula",was.scalarIntegrand,item.scalarIntegrand);
        if(was.vectorIntegrand.size()==item.vectorIntegrand.size())
            for(int k=0;k<item.vectorIntegrand.size();++k)
                field(owner,prefix+"vector_formula:"+QString::number(k),was.vectorIntegrand[k],item.vectorIntegrand[k]);
        if(was.formIntegrand.size()==item.formIntegrand.size())
            for(int k=0;k<item.formIntegrand.size();++k)
                field(owner,prefix+"form_formula:"+QString::number(k),was.formIntegrand[k],item.formIntegrand[k]);
    };
    for(auto &item:mid.methodInstances) for(const auto &was:from.methodInstances)
        if(was.authorId==item.authorId) integrands(was.authorId,{},was,item);
    // 21p: a function, a lagrange_multiplier and an element_modulus name that
    // stay present; the special normal's components.
    for(auto &item:mid.quantities) for(const auto &was:from.quantities)
        if(was.authorId==item.authorId) {
            if(!was.function.isEmpty() && !item.function.isEmpty()) field(was.authorId,"function",was.function,item.function);
            if(!was.lagrangeMultiplier.isEmpty() && !item.lagrangeMultiplier.isEmpty())
                field(was.authorId,"lagrange_multiplier",was.lagrangeMultiplier,item.lagrangeMultiplier);
            if(was.methods.size()==item.methods.size())
                for(int i=0;i<item.methods.size();++i)
                    if(was.methods[i].inlineInstance && item.methods[i].inlineInstance &&
                       !was.methods[i].instance.elementModulus.isEmpty() && !item.methods[i].instance.elementModulus.isEmpty())
                        field(was.authorId,"method:"+QString::number(i)+":element_modulus",
                              was.methods[i].instance.elementModulus,item.methods[i].instance.elementModulus);
        }
    for(auto &item:mid.methodInstances) for(const auto &was:from.methodInstances)
        if(was.authorId==item.authorId && !was.elementModulus.isEmpty() && !item.elementModulus.isEmpty())
            field(was.authorId,"element_modulus",was.elementModulus,item.elementModulus);
    if(from.settings.hessianNormal.size()==mid.settings.hessianNormal.size())
        for(int k=0;k<mid.settings.hessianNormal.size();++k)
            field(from.authorId,"hessian_normal_formula:"+QString::number(k),from.settings.hessianNormal[k],
                  mid.settings.hessianNormal[k]);
    for(auto &item:mid.quantities) for(const auto &was:from.quantities)
        if(was.authorId==item.authorId && was.methods.size()==item.methods.size())
            for(int i=0;i<item.methods.size();++i)
                if(was.methods[i].inlineInstance && item.methods[i].inlineInstance)
                    integrands(was.authorId,"method:"+QString::number(i)+":",was.methods[i].instance,
                               item.methods[i].instance);

    // Period values are linked fields too.
    auto matrixFields=[&](const QString &role,const QVector<QVector<QString>> &was,QVector<QVector<QString>> &now) {
        if(was.size()!=now.size()) return;
        for(int i=0;i<now.size();++i) if(was[i].size()==now[i].size())
            for(int j=0;j<now[i].size();++j)
                field(from.authorId,role+":"+QString::number(i)+":"+QString::number(j),was[i][j],now[i][j]);
    };
    // 21t1: a startup display mode that stays present changes its word only.
    if(!from.settings.torusDisplay.isEmpty() && !mid.settings.torusDisplay.isEmpty())
        field(from.authorId,"torus_display",from.settings.torusDisplay,mid.settings.torusDisplay);
    matrixFields("period",from.settings.periods,mid.settings.periods);
    matrixFields("display_period",from.settings.displayPeriods,mid.settings.displayPeriods);
    if(from.settings.viewTransforms.size()==mid.settings.viewTransforms.size() &&
       from.settings.viewTransformKind==mid.settings.viewTransformKind)
        for(int k=0;k<mid.settings.viewTransforms.size();++k)
            matrixFields("view_transform:"+QString::number(k),from.settings.viewTransforms[k],
                         mid.settings.viewTransforms[k]);
    // 21t2: a view matrix's color mode.  With the same declaration and
    // shape, a color value is a field and swap_colors / color c is added,
    // changed or dropped in front of its matrix; any other change (kind,
    // count, a declaration added or removed) replaces the declaration's
    // lines with the generated ones.
    {
        const QByteArray eol=source.contains("\r\n")?"\r\n":"\n";
        auto lineStart=[&](qsizetype at) {
            while(at>0 && source[at-1]!='\n') --at;
            return at;
        };
        auto lineEnd=[&](qsizetype at) {
            while(at<source.size() && source[at]!='\n') ++at;
            return at<source.size()?at+1:at;
        };
        auto blank=[&](qsizetype begin,qsizetype end) {
            for(qsizetype k=begin;k<end;++k) if(!isSpace(source[k]) && source[k]!='\r' && source[k]!='\n') return false;
            return true;
        };
        auto &was=from.settings; auto &now=mid.settings;
        bool sameShape=was.viewTransformKind==now.viewTransformKind &&
            was.viewTransforms.size()==now.viewTransforms.size() &&
            was.viewSwapColors.size()==now.viewSwapColors.size() &&
            was.viewTransformColors.size()==now.viewTransformColors.size();
        for(int k=0;sameShape && k<was.viewTransforms.size();++k) sameShape=was.viewTransforms[k]==now.viewTransforms[k];
        if(sameShape) for(int k=0;k<was.viewTransforms.size();++k) {
            const QString index=QString::number(k);
            auto &color=now.viewTransformColors[k];
            if(!was.viewSwapColors[k] && !now.viewSwapColors[k] &&
               !was.viewTransformColors[k].isEmpty() && !color.isEmpty())
                field(from.authorId,"view_transform_color:"+index,was.viewTransformColors[k],color);
            const QString oldMode=was.viewSwapColors[k]?"swap_colors":
                was.viewTransformColors[k].isEmpty()?QString():"color "+was.viewTransformColors[k];
            const QString newMode=now.viewSwapColors[k]?"swap_colors":
                color.isEmpty()?QString():"color "+color.trimmed();
            if(oldMode==newMode) continue;
            if(!oldMode.isEmpty()) {
                const auto mode=linkOf(from.authorId,"view_transform_mode:"+index);
                if(!mode) return refuse("view matrix "+QString::number(k+1)+"'s color mode is not linked to the text");
                qsizetype begin=mode->byteBegin,end=mode->byteEnd;
                if(newMode.isEmpty() && blank(lineStart(begin),begin) && blank(end,lineEnd(end))) {
                    begin=lineStart(begin); end=lineEnd(end);
                }
                edits.append({begin,end,newMode.toUtf8(),order++});
            } else {
                const auto first=linkOf(from.authorId,"view_transform:"+index+":0:0");
                if(!first) return refuse("view matrix "+QString::number(k+1)+" is not linked to the text");
                const auto start=lineStart(first->byteBegin);
                if(blank(start,first->byteBegin)) edits.append({start,start,newMode.toUtf8()+eol,order++});
                else edits.append({first->byteBegin,first->byteBegin,newMode.toUtf8()+" ",order++});
            }
            now.viewSwapColors[k]=was.viewSwapColors[k]; color=was.viewTransformColors[k];
        } else {
            // The generated declaration lines, without their @author comments.
            QByteArray block;
            const auto emission=to.emitCanonical();
            bool inside=false;
            for(const auto &span:emission.spans) {
                if(span.authorId!=to.authorId) { inside=false; continue; }
                auto text=emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin);
                while(text.endsWith('\n') || text.endsWith('\r')) text.chop(1);
                if(span.role=="setting") inside=!now.viewTransformKind.isEmpty() &&
                    text.startsWith(now.viewTransformKind.toUtf8()+" ");
                else if(span.role!="view_transform_color" && span.role!="view_transform_row") inside=false;
                if(inside) block+=withoutComment(text)+eol;
            }
            qsizetype begin=-1,end=-1;
            if(!was.viewTransforms.isEmpty()) {
                const auto kind=linkOf(from.authorId,"view_transform_kind");
                const int last=was.viewTransforms.size()-1;
                const int side=was.viewTransforms[last].size();
                const auto tail=linkOf(from.authorId,"view_transform:"+QString::number(last)+":"+
                                       QString::number(side-1)+":"+QString::number(side-1));
                if(!kind || !tail) return refuse("the view transform declaration is not linked to the text");
                begin=lineStart(kind->byteBegin); end=lineEnd(tail->byteEnd);
                if(!blank(tail->byteEnd,lineEnd(tail->byteEnd)))
                    return refuse("the view transform declaration shares its last line with other text");
            } else {
                // A new declaration: at the end of the header, before the
                // first section (every header setting it reads is above).
                static const QRegularExpression section("(^|\\n)[ \\t]*(vertices|edges|faces|facets|bodies|read)\\b",
                                                        QRegularExpression::CaseInsensitiveOption);
                const auto match=section.match(QString::fromLatin1(source));
                begin=end=match.hasMatch()?match.capturedStart(2):source.size();
                begin=end=lineStart(begin);
                if(!block.isEmpty()) block+=eol;
            }
            edits.append({begin,end,block,order++});
            now.viewTransformKind=was.viewTransformKind; now.viewTransforms=was.viewTransforms;
            now.viewSwapColors=was.viewSwapColors; now.viewTransformColors=was.viewTransformColors;
        }
    }
    // 21e: library and parameter file names are linked fields too.
    if(from.settings.loadLibraries.size()==mid.settings.loadLibraries.size())
        for(int i=0;i<mid.settings.loadLibraries.size();++i)
            field(from.authorId,"load_library:"+QString::number(i),from.settings.loadLibraries[i],
                  mid.settings.loadLibraries[i]);
    for(auto &item:mid.parameters) for(const auto &was:from.parameters)
        if(was.authorId==item.authorId && !was.valueFile.isEmpty() && !item.valueFile.isEmpty())
            field(was.authorId,"value_file",was.valueFile,item.valueFile);

    QVector<CanonicalLine> settingsFrom,settingsMid;
    const auto linesFrom=canonicalLines(from,settingsFrom);
    const auto linesMid=canonicalLines(mid,settingsMid);

    // ---- 3. the text's lines, units and comment owners ------------------------
    QList<SourceDiagnostic> ignored;
    auto fileLines=lines(source,ignored,{});
    joinContinuations(fileLines);
    QHash<qsizetype,int> lineAt;
    for(int i=0;i<fileLines.size();++i) lineAt.insert(fileLines[i].begin,i);
    auto isCode=[&](int i) { return !fileLines[i].code.trimmed().isEmpty(); };
    auto isBlank=[&](int i) {
        return source.mid(fileLines[i].begin,fileLines[i].contentEnd-fileLines[i].begin).trimmed().isEmpty();
    };
    auto primaryLine=[&](const AuthorId &id) {
        const auto link=linkOf(id,QStringLiteral("primary"));
        return link?lineAt.value(link->byteBegin,-1):-1;
    };
    static const QHash<QString,QByteArray> sectionWords={{"vertex","vertices"},{"edge","edges"},
        {"facet","faces"},{"body","bodies"}};
    QSet<int> starts,sectionLines;
    QHash<QString,int> sectionOf;
    int readLine=-1;
    for(int i=0;i<fileLines.size();++i) {
        const auto w=groupedWords(fileLines[i].code,0);
        if(w.isEmpty()) continue;
        const auto first=canonicalKeyword(w[0].text);   // 21d: `faces:`, `facet`, `vertex` ...
        if(first=="read") { readLine=i; starts.insert(i); break; }
        for(auto it=sectionWords.cbegin();it!=sectionWords.cend();++it)
            if(it.value()==first && !sectionOf.contains(it.key())) {
                sectionOf.insert(it.key(),i); starts.insert(i); sectionLines.insert(i);
            }
    }
    for(const auto &kind:patchKinds()) for(const auto &node:patchNodes(from,kind)) {
        const int line=primaryLine(node.id);
        if(line>=0) starts.insert(line);
    }
    static const QStringList continuations={"Constraint energy/content","Boundary energy/content",
        "Continuation of a declaration","Quantity setting not converted","Method instance setting not converted"};
    for(const auto &region:base.opaqueRegions()) {
        if(std::any_of(continuations.cbegin(),continuations.cend(),
                       [&](const QString &label) { return region.label.startsWith(label); })) continue;
        const int line=lineAt.value(region.source.byteBegin,-1);
        if(line>=0) starts.insert(line);
    }
    for(const auto &include:base.includes()) {
        const int line=lineAt.value(include.source.byteBegin,-1);
        if(line>=0) starts.insert(line);
    }
    // 21e: a macro definition, and a setting line the importer converts
    // (keep_macros, load_library ... were source-only lines before), is its
    // own unit; no node's lines take it.
    for(const auto &macro:base.macros()) {
        const int line=lineAt.value(macro.source.byteBegin,-1);
        if(line>=0) starts.insert(line);
    }
    for(const auto &setting:base.links(from.authorId)) {
        if(setting.role=="primary") continue;
        for(int i=0;i<fileLines.size();++i)
            if(setting.byteBegin>=fileLines[i].begin && setting.byteBegin<fileLines[i].end) {
                if(readLine<0 || i<readLine) starts.insert(i);
                break;
            }
    }
    // A unit is its first line and the code lines up to the next unit;
    // comment and blank lines after its last code line are not its own.
    auto lastLine=[&](int first) {
        int last=first;
        for(int k=first+1;k<fileLines.size() && !starts.contains(k);++k) if(isCode(k)) last=k;
        return last;
    };
    // Comment lines directly above a unit (no blank line between) move with
    // it, except a file's opening comments and a section header's.
    auto leadingLine=[&](int first) {
        int k=first;
        while(k>0 && !isCode(k-1) && !isBlank(k-1)) --k;
        if(k==first || k==0 || sectionLines.contains(k-1)) return first;
        bool codeAbove=false;
        for(int n=0;n<k && !codeAbove;++n) codeAbove=isCode(n);
        return codeAbove?k:first;
    };
    const bool annotated=source.contains("// @author ");
    QSet<QByteArray> extraNames;   // 21m: both models' extra attribute names
    for(const auto *document:{&from,&to})
        for(const auto &item:document->attributes) extraNames.insert(item.name.toLower().toUtf8());
    const QByteArray newline=source.contains("\r\n")?"\r\n":"\n";
    auto nodeText=[&](const AuthorId &id) {
        QByteArray text;
        for(const auto &line:linesMid.value(id)) text+=(annotated?line.full:line.code)+newline;
        return text;
    };
    auto atLineStart=[&](qsizetype position,QByteArray text) {
        if(position>0 && source[position-1]!='\n') text.prepend(newline);
        return text;
    };
    // The words of text line `line`, which reads as canonical `before`,
    // changed so it reads as canonical `after`.  Empty, or why not.
    auto patchWords=[&](int line,const QByteArray &before,const QByteArray &after,const QString &name) -> QString {
        const auto &text=fileLines[line];
        const auto a=propertyUnits(groupedWords(text.code,text.begin),extraNames);
        const auto b=propertyUnits(groupedWords(before,0),extraNames);
        const auto c=propertyUnits(groupedWords(after,0),extraNames);
        QVector<int> bToA(b.size(),-1),cToB(c.size(),-1);
        QVector<bool> bKept(b.size(),false),aUsed(a.size(),false);
        for(const auto &pair:commonWords(a.size(),b.size(),[&](int i,int j) { return a[i].key==b[j].key; })) {
            bToA[pair.second]=pair.first; aUsed[pair.first]=true;
        }
        // Properties may stand in another order in the text than in the
        // emission: an unmatched unit pairs with the first equal free one.
        for(int j=0;j<b.size();++j) if(bToA[j]<0)
            for(int i=0;i<a.size();++i) if(!aUsed[i] && a[i].key==b[j].key) {
                bToA[j]=i; aUsed[i]=true; break;
            }
        for(const auto &pair:commonWords(b.size(),c.size(),[&](int i,int j) { return b[i].text==c[j].text; })) {
            cToB[pair.second]=pair.first; bKept[pair.first]=true;
        }
        for(int j=0;j<b.size();++j) {
            if(bKept[j]) continue;
            const int k=bToA[j];
            if(k<0) return name+": the text spells \""+QString::fromUtf8(b[j].text)+"\" in a way the patch cannot find";
            const qsizetype previous=k>0?a[k-1].end:text.begin;
            const auto gap=source.mid(previous,a[k].begin-previous);
            bool plain=k>0 && !gap.isEmpty();
            for(const char ch:gap) plain&=ch==' ' || ch=='\t';
            if(plain) edits.append({previous,a[k].end,{},order++});
            else {
                qsizetype end=a[k].end;
                while(end<text.contentEnd && (source[end]==' ' || source[end]=='\t')) ++end;
                edits.append({a[k].begin,end,{},order++});
            }
        }
        int anchor=-1;
        QByteArrayList pending;
        auto flush=[&]() {
            if(pending.isEmpty()) return;
            int k=-1;
            for(int j=anchor;j>=0 && k<0;--j) if(bKept[j]) k=bToA[j];
            if(k>=0) edits.append({a[k].end,a[k].end," "+pending.join(' '),order++});
            else if(!a.isEmpty()) edits.append({a[0].begin,a[0].begin,pending.join(' ')+" ",order++});
            pending.clear();
        };
        for(int k=0;k<c.size();++k) {
            if(cToB[k]>=0) { flush(); anchor=cToB[k]; }
            else pending<<(c[k].exact?after.mid(c[k].begin,c[k].end-c[k].begin):c[k].text);
        }
        flush();
        return {};
    };

    // ---- 2. model settings: one header line per setting ----------------------
    {
        // Canonical order of the settings the emission writes, and the
        // header words each is spelled with in a datafile.
        static const QVector<QPair<QString,QStringList>> groups={
            {"dimension",{"space_dimension"}},{"representation",{"soapfilm","string","simplex_representation"}},
            {"surface_dimension",{"surface_dimension"}},{"order",{"linear","quadratic","lagrange","lagrange_order"}},
            {"integral_order",{"integral_order"}},{"integral_order_1d",{"integral_order_1d"}},
            {"integral_order_2d",{"integral_order_2d"}},{"periodic",{"torus","torus_filled"}},
            {"symmetry_group",{"symmetry_group"}},{"periods",{"periods","torus_periods"}},
            {"display_periods",{"display_periods"}},{"keep_macros",{"keep_macros"}},
            {"view_transform_kind",{"view_transforms","view_transform_generators"}},
            {"keep_originals",{"keep_originals"}},{"load_library",{"load_library"}},
            {"symmetric_content",{"symmetric_content"}},
            // 21p: the default method names.
            {"length_method_name",{"length_method_name"}},{"area_method_name",{"area_method_name"}},
            {"volume_method_name",{"volume_method_name"}},
            {"constraint_tolerance",{"constraint_tolerance","constraint_tolerance:"}},
            {"scale_limit",{"scale_limit","scale_limit:"}},
            {"gravity_constant",{"gravity_constant","gravity_constant:"}},
            {"wulff",{"wulff","wulff:"}},
            {"approximate_curvature",{"approximate_curvature"}},
            {"square_curvature",{"square_curvature","square_curvature:"}},
            {"square_gaussian_curvature",{"square_gaussian_curvature","square_gaussian_curvature:"}},
            {"mean_curvature_integral",{"mean_curvature_integral","mean_curvature_integral:"}},
            {"gauss_curvature",{"gauss_curvature","gauss_curvature:"}},
            {"conducting_knot_energy",{"conducting_knot_energy","conducting_knot_energy:"}},
            {"insulating_knot_energy",{"insulating_knot_energy","insulating_knot_energy:"}},
            {"temperature",{"temperature","temperature:"}},
            {"merit_factor",{"merit_factor","merit_factor:"}},
            {"gap_constant",{"gap_constant","gap_constant:","spring_constant","spring_constant:"}},
            {"homothety",{"homothety","homothety:"}},
            {"mobility",{"mobility","mobility:"}},
            {"mobility_tensor",{"mobility_tensor","mobility_tensor:"}},
            {"normal_curvature",{"normal_curvature"}},
            {"boundary_curvature",{"boundary_curvature"}},
            {"evolver_version",{"evolver_version"}},
            {"phasefile",{"phasefile"}},
            {"total_time",{"total_time"}},
            // 21o: the evolution settings, after the tolerances.
            {"autopop",{"autopop","autopop:"}},{"autopop_quartic",{"autopop_quartic","autopop_quartic:"}},
            {"autochop",{"autochop","autochop:"}},{"area_normalization",{"area_normalization","area_normalization:"}},
            {"effective_area",{"effective_area","effective_area:"}},{"jiggle",{"jiggle","jiggle:"}},
            {"runge_kutta",{"runge_kutta","runge_kutta:"}},{"diffusion",{"diffusion","diffusion:"}},
            {"scale",{"scale","scale:"}},
            // 21p: the special normal block, after the evolution settings.
            {"hessian_special_normal_vector",{"hessian_special_normal_vector"}},
            // 21u: the metric, view and display defaults, after the special normal.
            {"klein_metric",{"klein_metric"}},{"metric",{"metric","conformal_metric"}},
            {"view_matrix",{"view_matrix"}},{"display_origin",{"display_origin"}},
            {"clip_coeff",{"clip_coeff"}},{"slice_coeff",{"slice_coeff"}},
            {"interp_bdry_param",{"interp_bdry_param"}},{"zoom_vertex",{"zoom_vertex"}},
            {"zoom_radius",{"zoom_radius"}}};
        // 21n/21o: the settings written after the parameters.
        auto afterParameters=[&](int g) {
            static const QStringList names={"constraint_tolerance","scale_limit","autopop","autopop_quartic",
                "gravity_constant","wulff","approximate_curvature","square_curvature",
                "square_gaussian_curvature","mean_curvature_integral","gauss_curvature",
                "conducting_knot_energy","insulating_knot_energy","temperature","merit_factor",
                "gap_constant","homothety","mobility","mobility_tensor","normal_curvature",
                "boundary_curvature","evolver_version","phasefile","total_time","autochop","area_normalization",
                "effective_area","jiggle","runge_kutta","diffusion","scale",
                "hessian_special_normal_vector","klein_metric","metric","view_matrix","display_origin",
                "clip_coeff","slice_coeff","interp_bdry_param","zoom_vertex","zoom_radius"};
            return names.contains(groups[g].first);
        };
        auto groupOf=[&](const QByteArray &word) {
            for(int g=0;g<groups.size();++g)
                if(groups[g].second.contains(QString::fromLatin1(canonicalKeyword(word)))) return g;
            return -1;
        };
        auto grouped=[&](const QVector<CanonicalLine> &settings) {
            QHash<int,QVector<CanonicalLine>> result;
            int current=-1;
            for(const auto &line:settings) {
                if(line.role=="setting") {
                    const auto words=groupedWords(line.code,0);
                    current=words.isEmpty()?-1:groupOf(words[0].text);
                }
                if(current>=0) result[current].append(line);
            }
            return result;
        };
        const auto was=grouped(settingsFrom),now=grouped(settingsMid);
        // The header lines (before the first section) that spell each group.
        int headerEnd=readLine>=0?readLine:fileLines.size();
        for(const int line:sectionLines) headerEnd=qMin(headerEnd,line);
        QHash<int,QVector<int>> spelled;
        int firstCode=-1;
        for(int i=0;i<headerEnd;++i) {
            const auto words=groupedWords(fileLines[i].code,0);
            if(words.isEmpty()) continue;
            if(firstCode<0) firstCode=i;
            const int g=groupOf(words[0].text);
            if(g>=0) spelled[g].append(i);
        }
        for(int g=0;g<groups.size();++g) {
            const auto before=was.value(g),after=now.value(g);
            bool same=before.size()==after.size();
            for(int k=0;same && k<before.size();++k) same=before[k].code==after[k].code;
            if(same) continue;
            const QString name="the "+groups[g].first+" setting";
            // 21p: the special normal block is added or removed whole; its
            // components are fields above.
            const bool block=groups[g].first=="hessian_special_normal_vector" && (before.isEmpty() || after.isEmpty());
            // 21u: a metric or view matrix is replaced, added or removed as a
            // whole: its keyword line through the last line holding one of
            // its values (a comment between its rows goes with it).
            const bool matrixBlock=groups[g].first=="metric" || groups[g].first=="view_matrix";
            const auto lines=spelled.value(g);
            if(matrixBlock && !lines.isEmpty() && !before.isEmpty()) {
                if(lines.size()>1) return refuse(name+" is spelled on more than one line of the text");
                int last=lines[0];
                for(const auto &link:base.links(from.authorId)) {
                    const auto role=link.role.section(':',0,0);
                    if(role!=groups[g].first && role!="metric_kind" && role!="conformal_metric") continue;
                    for(int i=lines[0];i<fileLines.size();++i)
                        if(link.byteBegin>=fileLines[i].begin && link.byteBegin<fileLines[i].end) {
                            last=qMax(last,i); break;
                        }
                }
                QByteArray inserted;
                for(const auto &line:after) inserted+=line.code+newline;
                edits.append({fileLines[lines[0]].begin,fileLines[last].end,inserted,order++});
                continue;
            }
            if(groups[g].first.endsWith("periods") || ((before.size()>1 || after.size()>1) && !block && !matrixBlock))
                return refuse(name+" changes shape; a period matrix is patched value by value only");
            if(lines.size()>1) return refuse(name+" is spelled on more than one line of the text");
            if(!lines.isEmpty()) {
                if(after.isEmpty()) {
                    int last=lines[0];
                    static const QRegularExpression component("^\\s*[cC][0-9]\\s*:?");
                    if(block)
                        while(last+1<headerEnd && component.match(QString::fromUtf8(fileLines[last+1].code)).hasMatch())
                            ++last;
                    edits.append({fileLines[lines[0]].begin,fileLines[last].end,{},order++});
                    continue;
                }
                if(before.isEmpty()) return refuse(name+" is in the text but not in the model");
                const auto problem=patchWords(lines[0],before[0].code,after[0].code,name);
                if(!problem.isEmpty()) return refuse(problem);
                continue;
            }
            if(after.isEmpty()) continue;
            // A new setting line: after the text's line of the nearest earlier
            // setting, else before the first code line of the header.  21n: a
            // tolerance goes after the last parameter line, since its value
            // may read any parameter and the header is read in order.
            // 21o: an evolution setting too; a scale line that would then
            // directly follow a parameter line (which reads it as its pscale)
            // goes above the first parameter when it reads no parameter.
            std::optional<qsizetype> position;
            if(afterParameters(g)) {
                int last=-1,firstParameter=-1,lastSetting=-1;
                for(const auto &node:patchNodes(from,"parameter")) {
                    const int line=primaryLine(node.id);
                    last=qMax(last,line);
                    if(line>=0 && (firstParameter<0 || line<firstParameter)) firstParameter=line;
                }
                for(int e=0;e<groups.size();++e)
                    if(afterParameters(e)) for(const int line:spelled.value(e)) lastSetting=qMax(lastSetting,line);
                if(groups[g].first=="scale" && last>lastSetting && firstParameter>=0 &&
                   !to.evolutionReadsParameter(to.settings.evolution.scale))
                    position=fileLines[leadingLine(firstParameter)].begin;
                // Before the text's first line of a later such setting below the
                // parameters, so the canonical order holds (scale stays last).
                int later=-1;
                for(int e=g+1;e<groups.size();++e)
                    if(afterParameters(e)) for(const int line:spelled.value(e))
                        if(line>last && (later<0 || line<later)) later=line;
                if(!position && later>=0) position=fileLines[leadingLine(later)].begin;
                last=qMax(last,lastSetting);
                if(!position && last>=0) position=fileLines[lastLine(last)].end;
                // 21o: with no parameter or such setting yet, the end of the
                // header (the nearest earlier setting may be a period matrix
                // keyword, whose rows follow it).
                if(!position && headerEnd<fileLines.size()) position=fileLines[leadingLine(headerEnd)].begin;
            }
            for(int e=g-1;e>=0 && !position;--e)
                if(!spelled.value(e).isEmpty()) position=fileLines[spelled.value(e).last()].end;
            if(!position && afterParameters(g) && headerEnd<fileLines.size())
                position=fileLines[leadingLine(headerEnd)].begin;
            if(!position) position=firstCode>=0?fileLines[leadingLine(firstCode)].begin:
                                   headerEnd<fileLines.size()?fileLines[leadingLine(headerEnd)].begin:source.size();
            QByteArray inserted;
            for(const auto &line:after) inserted+=line.code+newline;
            edits.append({*position,*position,atLineStart(*position,inserted),order++});
        }
    }

    QHash<AuthorId,qsizetype> insertedAt;
    for(int kindIndex=0;kindIndex<patchKinds().size();++kindIndex) {
        const auto &kind=patchKinds()[kindIndex];
        const auto was=patchNodes(from,kind),now=patchNodes(mid,kind);
        QSet<AuthorId> wasIds,nowIds;
        for(const auto &node:was) wasIds.insert(node.id);
        for(const auto &node:now) nowIds.insert(node.id);
        QVector<AuthorId> keptWas,keptNow;
        for(const auto &node:was) if(nowIds.contains(node.id)) keptWas<<node.id;
        for(const auto &node:now) if(wasIds.contains(node.id)) keptNow<<node.id;
        if(keptWas!=keptNow) return refuse("the "+kindName(kind)+" order changes; kept text is patched in place, "
                                           "not reordered");

        // ---- 4. removed nodes take their lines and owned comments --------------
        for(const auto &node:was) {
            if(nowIds.contains(node.id)) continue;
            const int line=primaryLine(node.id);
            if(line<0) return refuse(kindName(kind)+" "+node.label+" has no line of its own in the text");
            edits.append({fileLines[leadingLine(line)].begin,fileLines[lastLine(line)].end,{},order++});
        }

        // ---- 5. changed nodes: a word patch of their first line ---------------
        for(const auto &node:now) {
            if(!wasIds.contains(node.id)) continue;
            auto before=linesFrom.value(node.id),after=linesMid.value(node.id);
            const QString name=kindName(kind)+" "+node.label;
            // 21j: a declaration's energy and content blocks are patched as
            // whole blocks: added after the declaration's last line, removed
            // with their lines, or replaced where they stand when their
            // component count changes.  Component text is a field above.
            if(kind=="constraint" || kind=="boundary") {
                auto block=[](const QString &role) { return role.section(':',0,0); };
                auto split=[&](QVector<CanonicalLine> &lines,QHash<QString,QVector<CanonicalLine>> &blocks) {
                    QVector<CanonicalLine> plain;
                    for(const auto &line:lines) {
                        const auto name=block(line.role);
                        if(name=="energy" || name=="content") blocks[name].append(line);
                        else plain.append(line);
                    }
                    lines=plain;
                };
                QHash<QString,QVector<CanonicalLine>> blocksBefore,blocksAfter;
                split(before,blocksBefore); split(after,blocksAfter);
                for(const QString blockName:{QStringLiteral("energy"),QStringLiteral("content")}) {
                    const auto was=blocksBefore.value(blockName),now=blocksAfter.value(blockName);
                    bool equal=was.size()==now.size();
                    for(int k=0;equal && k<was.size();++k) equal=was[k].code==now[k].code;
                    if(equal) continue;
                    if(!was.isEmpty() && !now.isEmpty() && was.size()==now.size())
                        return refuse(name+" "+blockName+" changes in a way that is not one component's text");
                    QVector<int> textLines;
                    for(const auto &link:base.links(node.id)) {
                        const auto role=block(link.role);
                        if(role!=blockName && role!=blockName+"_formula") continue;
                        for(int i=0;i<fileLines.size();++i)
                            if(link.byteBegin>=fileLines[i].begin && link.byteBegin<fileLines[i].end) {
                                if(!textLines.contains(i)) textLines<<i;
                                break;
                            }
                    }
                    std::sort(textLines.begin(),textLines.end());
                    if(!was.isEmpty() && textLines.isEmpty())
                        return refuse(name+" "+blockName+" has no lines of its own in the text");
                    for(const int i:textLines) edits.append({fileLines[i].begin,fileLines[i].end,{},order++});
                    if(now.isEmpty()) continue;
                    QByteArray text;
                    for(const auto &line:now) text+=line.code+newline;
                    qsizetype position;
                    if(!textLines.isEmpty()) position=fileLines[textLines.first()].begin;
                    else {
                        const int line=primaryLine(node.id);
                        if(line<0) return refuse(name+" has no line of its own in the text");
                        position=fileLines[lastLine(line)].end;
                    }
                    edits.append({position,position,atLineStart(position,text),order++});
                }
            }
            bool same=before.size()==after.size();
            for(int k=0;same && k<before.size();++k) same=before[k].code==after[k].code;
            if(same) continue;
            if(before.size()!=after.size() || before.isEmpty())
                return refuse(name+" gains or loses lines; only its first line is patched in kept text");
            for(int k=1;k<before.size();++k)
                if(before[k].code!=after[k].code)
                    return refuse(name+" changes on a continuation line; only its first line is patched in kept text");
            const int line=primaryLine(node.id);
            if(line<0) return refuse(name+" has no line of its own in the text");
            const auto problem=patchWords(line,before[0].code,after[0].code,name);
            if(!problem.isEmpty()) return refuse(problem);
        }

        // ---- 6. inserted nodes follow their previous sibling ------------------
        for(int i=0;i<now.size();++i) {
            if(wasIds.contains(now[i].id)) continue;
            std::optional<qsizetype> position;
            for(int j=i-1;j>=0 && !position;--j) {
                if(insertedAt.contains(now[j].id)) position=insertedAt.value(now[j].id);
                else if(wasIds.contains(now[j].id)) {
                    const int line=primaryLine(now[j].id);
                    if(line<0) return refuse(kindName(kind)+" "+now[j].label+" has no line of its own in the text");
                    position=fileLines[lastLine(line)].end;
                }
            }
            for(int j=i+1;j<now.size() && !position;++j)
                if(wasIds.contains(now[j].id)) {
                    const int line=primaryLine(now[j].id);
                    if(line<0) return refuse(kindName(kind)+" "+now[j].label+" has no line of its own in the text");
                    position=fileLines[leadingLine(line)].begin;
                }
            QByteArray text=nodeText(now[i].id);
            if(!position && sectionWords.contains(kind)) {
                if(sectionOf.contains(kind)) position=fileLines[sectionOf.value(kind)].end;
                else {
                    // The section is new: before the next section, `read` or the end.
                    const QStringList order={"vertex","edge","facet","body"};
                    for(int k=order.indexOf(kind)+1;k<order.size() && !position;++k)
                        if(sectionOf.contains(order[k])) position=fileLines[sectionOf.value(order[k])].begin;
                    if(!position) position=readLine>=0?fileLines[readLine].begin:source.size();
                    text=sectionWords.value(kind)+newline+text+newline;
                }
            }
            if(!position && kind=="warning") {
                // 21n: a first warning control goes above every other line of
                // the header, so the warning is silent for the whole file.
                int first=-1;
                for(int k=0;k<fileLines.size() && first<0;++k) if(isCode(k)) first=k;
                if(first>=0) {
                    position=fileLines[leadingLine(first)].begin;
                    text+=newline;
                }
            }
            if(!position && (kind=="attribute" || kind=="header_array")) {
                // 21m: a first extra attribute goes above every other
                // declaration, so any formula may read it.
                int first=-1;
                for(int k=kindIndex+1;k<patchKinds().size() && !sectionWords.contains(patchKinds()[k]);++k)
                    for(const auto &node:patchNodes(from,patchKinds()[k])) {
                        const int line=primaryLine(node.id);
                        if(line>=0 && (first<0 || line<first)) first=line;
                    }
                if(first>=0) {
                    position=fileLines[leadingLine(first)].begin;
                    text+=newline;
                }
            }
            if(!position) {
                // A first declaration of its kind: after the last declaration of
                // an earlier kind, else before the first section.  21p: the
                // latest such line in the text, since kept text need not follow
                // the canonical kind order (an attribute declared below a
                // parameter must still precede a quantity that reads it).
                int latest=-1;
                for(int k=kindIndex-1;k>=0;--k) {
                    if(sectionWords.contains(patchKinds()[k])) continue;
                    for(const auto &node:patchNodes(from,patchKinds()[k])) {
                        const int line=primaryLine(node.id);
                        if(line>=0) latest=qMax(latest,lastLine(line));
                    }
                }
                if(latest>=0) position=fileLines[latest].end;
                if(!position) {
                    int first=readLine;
                    for(const int line:sectionLines) if(first<0 || line<first) first=line;
                    position=first>=0?fileLines[leadingLine(first)].begin:source.size();
                    text+=newline;
                }
            }
            text=atLineStart(*position,text);
            insertedAt.insert(now[i].id,*position);
            edits.append({*position,*position,text,order++});
        }
    }

    // 21t1: a startup display mode added or removed is the first line of the
    // read section; the kept read program after it is untouched.
    if(from.settings.torusDisplay.isEmpty()!=to.settings.torusDisplay.isEmpty()) {
        if(to.settings.torusDisplay.isEmpty()) {
            const auto found=linkOf(from.authorId,"torus_display");
            int line=-1;
            for(int i=0;found && i<fileLines.size() && line<0;++i)
                if(found->byteBegin>=fileLines[i].begin && found->byteBegin<fileLines[i].end) line=i;
            if(line<0) return refuse("the startup display mode is not a line of the text");
            edits.append({fileLines[line].begin,fileLines[line].end,{},order++});
        } else {
            const auto mode=to.settings.torusDisplay.toUtf8();
            const qsizetype position=readLine>=0?fileLines[readLine].end:source.size();
            const auto text=(readLine>=0?QByteArray():"read"+newline)+mode+newline;
            edits.append({position,position,atLineStart(position,text),order++});
        }
    }

    // 21s: a kept linear file changing to a higher order needs the generated
    // interpolation vertices before its existing edges section. The header,
    // edge and facet lines above remain preserving patches, including a kept
    // read program and unrelated comments.
    if(from.settings.order=="linear" &&
       (to.settings.order=="quadratic" || to.settings.order=="lagrange")) {
        if(!sectionOf.contains("edge")) return refuse("an element-order change needs an edges section");
        QByteArray points;
        const auto emission=to.emitCanonical();
        for(const auto &span:emission.spans)
            if(span.role=="midpoint" || span.role=="lagrange_edge_point" ||
               span.role=="lagrange_facet_point") {
                auto line=emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin);
                while(line.endsWith('\n') || line.endsWith('\r')) line.chop(1);
                points+=(annotated?line:withoutComment(line))+newline;
            }
        if(!points.isEmpty()) {
            const auto position=fileLines[leadingLine(sectionOf.value("edge"))].begin;
            edits.append({position,position,atLineStart(position,points+newline),order++});
        }
    }

    // ---- 7. apply from the end; read back ---------------------------------------
    std::sort(edits.begin(),edits.end(),[](const Edit &x,const Edit &y) {
        if(x.begin!=y.begin) return x.begin>y.begin;
        const bool xDelete=x.end>x.begin,yDelete=y.end>y.begin;
        if(xDelete!=yDelete) return xDelete;
        return x.order>y.order;
    });
    for(int k=1;k<edits.size();++k)
        if(edits[k].end>edits[k-1].begin && !(edits[k].end==edits[k-1].begin))
            return refuse("two changes overlap in the text");
    QByteArray patched=source;
    for(const auto &edit:edits) patched.replace(edit.begin,edit.end-edit.begin,edit.text);
    const auto check=importRoot(patched,{},&to);
    if(!check.currentTextValid()) {
        const auto first=check.diagnostics().isEmpty()?QString():check.diagnostics().first().message;
        return refuse("the patched text is not valid ("+first+")");
    }
    if(!sameModel(check.document(),to)) {
        // The generated interpolation vertices become explicit author
        // vertices on import. That is the intended representation of a
        // kept-text order change; all original nodes and their edits are
        // otherwise the same document.
        ModelDocument settingsOnly=from;
        settingsOnly.settings=to.settings;
        const bool generatedOrder=from.settings.order=="linear" &&
            (to.settings.order=="quadratic" || to.settings.order=="lagrange") &&
            sameModel(settingsOnly,to) &&
            check.document().vertices.size()>=to.vertices.size() &&
            check.document().edges.size()==to.edges.size() &&
            check.document().facets.size()==to.facets.size() &&
            check.document().bodies.size()==to.bodies.size();
        if(!generatedOrder) return refuse("the patched text does not read back as the edited model");
    }
    if(readback) *readback=check;
    return patched;
}

} // namespace Authoring
