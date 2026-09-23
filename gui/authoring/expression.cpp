#include "expression.h"

#include <QHash>
#include <QRegularExpression>
#include <algorithm>
#include <functional>

namespace Authoring {
namespace Expressions {

namespace {

// Precedence levels transcribed from the %left/%right/%nonassoc table of
// src/command.yac (higher binds tighter).  EQUATION is the datafile '=' used by
// constraint formulas; in a command '=' lexes as EQ_ and is a comparison.
enum Level { EQUATION=1, CONDITIONAL=2, OR=3, AND=4, NOT=5, COMPARE=6, ADD=7,
             MULTIPLY=8, NEGATE=9, POWER=10, PRIMARY=11 };

QString lower(const QString &text) { return text.toLower(); }

Expr node(Kind kind,const QString &text)
{
    Expr result; result.kind=kind; result.text=text; return result;
}

bool isCoordinate(const QString &name)
{
    static const QRegularExpression pattern("^([xyzw]|x[1-9][0-9]*)$",
        QRegularExpression::CaseInsensitiveOption);
    return pattern.match(name).hasMatch();
}

} // namespace

int coordinateIndex(const QString &name)
{
    if(!isCoordinate(name)) return 0;
    const auto key=name.toLower();
    if(key.size()==1) return key=="w"?4:key[0].unicode()-'x'+1;
    return key.mid(1).toInt();
}

int boundaryParameterIndex(const QString &name)
{
    // src/datafile.lex: toupper(lexeme[0])=='P' && isdigit(lexeme[1]) && !lexeme[2]
    if(name.size()!=2 || name[0].toLower()!='p' || !name[1].isDigit()) return 0;
    return name[1].digitValue();
}

Expr substituteBoundaryParameters(const Expr &expr,const QVector<Expr> &values)
{
    if(expr.kind==Kind::Symbol) {
        const int index=boundaryParameterIndex(expr.text);
        if(index>=1 && index<=values.size()) return values[index-1];
    }
    Expr result=expr;
    for(auto &child: result.children) child=substituteBoundaryParameters(child,values);
    return result;
}

namespace {

const QHash<QString,QString> &generatorWords()
{
    // src/datafile.lex maps singular and plural spellings to one token.
    static const QHash<QString,QString> words={
        {"vertices","vertex"},{"vertex","vertex"},{"edges","edge"},{"edge","edge"},
        {"facets","facet"},{"facet","facet"},{"faces","facet"},{"face","facet"},
        {"bodies","body"},{"body","body"},{"facetedges","facetedge"},
        {"facetedge","facetedge"},{"facet_edges","facetedge"},{"facet_edge","facetedge"}};
    return words;
}

} // namespace

// ---- catalog --------------------------------------------------------------

const QList<FunctionInfo> &unaryFunctions()
{
    static const QList<FunctionInfo> list={
        {"abs",1,"ABS","absolute value"},{"sqr",1,"SQR","square"},
        {"sqrt",1,"SQRT","square root"},{"sin",1,"SIN","sine"},{"cos",1,"COS","cosine"},
        {"tan",1,"TAN","tangent"},{"asin",1,"ASIN","arcsine"},{"acos",1,"ACOS","arccosine"},
        {"atan",1,"ATAN","arctangent"},{"sinh",1,"SINH","hyperbolic sine"},
        {"cosh",1,"COSH","hyperbolic cosine"},{"tanh",1,"TANH","hyperbolic tangent"},
        {"asinh",1,"ASINH","inverse hyperbolic sine"},{"acosh",1,"ACOSH","inverse hyperbolic cosine"},
        {"atanh",1,"ATANH","inverse hyperbolic tangent"},{"log",1,"LOG","natural logarithm"},
        {"exp",1,"EXP","exponential"},{"ceil",1,"CEIL_","ceiling"},{"floor",1,"FLOOR_","floor"},
        {"ellipticK",1,"ELLIPTICK","complete elliptic integral K"},
        {"ellipticE",1,"ELLIPTICE","complete elliptic integral E"},
        {"wrap_inverse",1,"WRAP_INVERSE_","inverse of a symmetry-group wrap"}};
    return list;
}

const QList<FunctionInfo> &binaryFunctions()
{
    static const QList<FunctionInfo> list={
        {"atan2",2,"ATAN2_","two-argument arctangent atan2(y,x)"},
        {"pow",2,"POW","power pow(x,y)"},{"minimum",2,"MINIMUM_","smaller of two values"},
        {"maximum",2,"MAXIMUM_","larger of two values"},
        {"incompleteEllipticF",2,"INCOMPLETE_ELLIPTICF","incomplete elliptic integral F(phi,m)"},
        {"incompleteEllipticE",2,"INCOMPLETE_ELLIPTICE","incomplete elliptic integral E(phi,m)"},
        {"wrap_compose",2,"WRAP_COMPOSE_","composition of two symmetry-group wraps"}};
    return list;
}

const QList<OperatorInfo> &operators()
{
    static const QList<OperatorInfo> list={
        {"+","plus",ADD,true,false,ValueType::Numeric,"addition"},
        {"-","minus",ADD,true,false,ValueType::Numeric,"subtraction"},
        {"*","times",MULTIPLY,true,false,ValueType::Numeric,"multiplication"},
        {"/","divide",MULTIPLY,true,false,ValueType::Numeric,"division"},
        {"%","mod",MULTIPLY,true,false,ValueType::Numeric,"real modulus (also spelled mod)"},
        {"idiv","idiv",MULTIPLY,true,false,ValueType::Numeric,"integer division"},
        {"imod","imod",MULTIPLY,true,false,ValueType::Numeric,"integer modulus"},
        {"^","power",POWER,true,false,ValueType::Numeric,"power; left associative"},
        {"==","equal",COMPARE,true,true,ValueType::Boolean,"equality test"},
        {"!=","not equal",COMPARE,true,true,ValueType::Boolean,"inequality test"},
        {"<","less",COMPARE,true,true,ValueType::Boolean,"less than"},
        {">","greater",COMPARE,true,true,ValueType::Boolean,"greater than"},
        {"<=","at most",COMPARE,true,true,ValueType::Boolean,"less than or equal"},
        {">=","at least",COMPARE,true,true,ValueType::Boolean,"greater than or equal"},
        {"&&","and",AND,true,false,ValueType::Boolean,"logical and (also spelled and)"},
        {"||","or",OR,true,false,ValueType::Boolean,"logical or (also spelled or)"},
        {"=","equation",EQUATION,true,false,ValueType::Boolean,"datafile formula equation"},
        {"-","negate",NEGATE,false,true,ValueType::Numeric,"unary minus; binds looser than ^"},
        {"+","unary plus",NEGATE,false,true,ValueType::Numeric,"unary plus"},
        {"!","not",NOT,false,true,ValueType::Boolean,"logical not; binds looser than comparisons"}};
    return list;
}

const QList<AttributeInfo> &attributes()
{
    static const QList<AttributeInfo> list={
        {"x",{"vertex","edge","facet"},"first coordinate or component"},
        {"y",{"vertex","edge","facet"},"second coordinate or component"},
        {"z",{"vertex","edge","facet"},"third coordinate or component"},
        {"w",{"vertex","edge","facet"},"fourth coordinate or component"},
        {"length",{"edge"},"edge length"},
        {"area",{"facet"},"facet area"},
        {"volume",{"body"},"actual body volume"},
        {"target",{"body"},"body target volume"},
        {"pressure",{"body"},"body pressure"},
        {"volconst",{"body"},"body volume constant"},
        {"density",{"edge","facet","body"},"surface tension or density"},
        {"valence",{"vertex","edge","facet"},"number of incident edges, facets or edges"},
        {"id",{"vertex","edge","facet","body","facetedge"},"current element id"},
        {"oid",{"vertex","edge","facet","body","facetedge"},"oriented element id"},
        {"original",{"vertex","edge","facet","body"},"datafile element number"},
        {"tag",{"vertex","edge","facet","body"},"user tag"},
        {"fixed",{"vertex","edge","facet","body"},"fixed flag"},
        {"no_refine",{"edge","facet"},"no_refine flag"},
        {"bare",{"vertex","edge"},"bare flag"},
        {"dihedral",{"edge"},"dihedral angle"},
        {"orientation",{"edge","facet"},"orientation sign"},
        {"color",{"edge","facet"},"display color"},
        {"frontcolor",{"facet"},"front display color"},
        {"backcolor",{"facet"},"back display color"},
        {"frontbody",{"facet"},"body on the facet's front"},
        {"backbody",{"facet"},"body on the facet's back"},
        {"mean_curvature",{"vertex"},"mean curvature"},
        {"sq_mean_curvature",{"vertex"},"squared mean curvature"}};
    return list;
}

const QList<SymbolInfo> &constants()
{
    static const QList<SymbolInfo> list={
        {"pi","constant","pi, 3.14159...",false},
        {"e","constant","base of natural logarithms",false},
        {"G","constant","gravitational constant",true}};
    return list;
}

const QList<SymbolInfo> &internalVariables()
{
    // A V06 subset of src/datafile.lex internal_variables; V06a closes the table
    // and verifies each mutability flag.
    static const QList<SymbolInfo> list={
        {"vertex_count","count","number of vertices",false},
        {"edge_count","count","number of edges",false},
        {"facet_count","count","number of facets",false},
        {"body_count","count","number of bodies",false},
        {"facetedge_count","count","number of facetedges",false},
        {"total_energy","energy","total energy",false},
        {"total_area","energy","total facet area",false},
        {"total_length","energy","total edge length",false},
        {"total_time","iteration","elapsed evolution time",true},
        {"iteration_counter","iteration","iteration counter",false},
        {"scale","iteration","current scale factor",true},
        {"space_dimension","model","ambient space dimension",false},
        {"surface_dimension","model","surface dimension",false},
        {"constraint_tolerance","tolerance","constraint tolerance",true},
        {"target_tolerance","tolerance","target tolerance",true},
        {"random","random","uniform random number on [0,1)",false},
        {"clock","timing","process clock seconds",false}};
    return list;
}

const QStringList &aggregateFunctions()
{
    static const QStringList list={"sum","avg","max","min","count"};
    return list;
}

const QStringList &elementGenerators()
{
    static const QStringList list={"vertices","edges","facets","bodies","facetedges"};
    return list;
}

QString elementOfGenerator(const QString &generator)
{
    return generatorWords().value(lower(generator));
}

const FunctionInfo *findFunction(const QString &name)
{
    const auto key=lower(name);
    for(const auto &item: unaryFunctions()) if(lower(item.name)==key) return &item;
    for(const auto &item: binaryFunctions()) if(lower(item.name)==key) return &item;
    return nullptr;
}

const OperatorInfo *findOperator(const QString &op,bool binary)
{
    for(const auto &item: operators()) if(item.op==op && item.binary==binary) return &item;
    return nullptr;
}

const AttributeInfo *findAttribute(const QString &name)
{
    const auto key=lower(name);
    for(const auto &item: attributes()) if(item.name==key) return &item;
    if(isCoordinate(key)) return &attributes().first();
    return nullptr;
}

QString deferredFamily(const QString &keyword)
{
    static const QHash<QString,QString> families={
        {"sizeof","expr.misc"},{"is_defined","expr.misc"},{"valid_element","expr.misc"},
        {"valid_constraint","expr.misc"},{"valid_boundary","expr.misc"},
        {"matrix_multiply","expr.matrix"},{"matrix_inverse","expr.matrix"},
        {"matrix_determinant","expr.matrix"},{"dot_product","expr.matrix"},
        {"new_vertex","program.element_ops"},{"new_edge","program.element_ops"},
        {"new_facet","program.element_ops"},{"new_body","program.element_ops"},
        {"sprintf","lex.strings"},{"date_and_time","lex.strings"},
        {"total","expr.quantity_values"}};
    const auto key=lower(keyword);
    if(families.contains(key)) return families.value(key);
    static const QRegularExpression user("^usr[0-9]+$");
    if(user.match(key).hasMatch()) return "expr.misc";
    return QString();
}

// ---- construction -----------------------------------------------------------

Expr hole() { return node(Kind::Hole,QString()); }

Expr number(const QString &lexeme)
{
    auto result=node(Kind::Number,lexeme);
    result.numberClass=classifyNumber(lexeme);
    return result;
}

Expr string(const QString &quotedLexeme) { return node(Kind::String,quotedLexeme); }

Expr constant(const QString &name)
{
    auto result=node(Kind::Constant,lower(name)=="g"?QString("G"):lower(name));
    if(result.text!=name) result.spelling=name;
    return result;
}

Expr symbol(const QString &name) { return node(Kind::Symbol,name); }

Expr internalVariable(const QString &name)
{
    auto result=node(Kind::InternalVariable,lower(name));
    if(result.text!=name) result.spelling=name;
    return result;
}

Expr attribute(const QString &name,const QString &qualifier)
{
    auto result=node(Kind::Attribute,name);
    result.qualifier=qualifier;
    return result;
}

Expr elementAttribute(const QString &element,Expr index,const QString &name)
{
    auto result=node(Kind::Attribute,name);
    result.element=elementOfGenerator(element);
    if(result.element!=element) result.spelling=element;
    result.children={std::move(index)};
    return result;
}

Expr unary(const QString &op,Expr operand)
{
    const bool word=lower(op)=="not";
    auto result=node(Kind::Unary,word?QString("!"):op);
    if(word) result.spelling=op;
    result.children={std::move(operand)};
    return result;
}

Expr binary(const QString &op,Expr left,Expr right)
{
    static const QHash<QString,QString> words={{"and","&&"},{"or","||"},{"mod","%"}};
    const auto key=lower(op);
    auto result=node(Kind::Binary,words.value(key,key));
    if(words.contains(key)) result.spelling=op;
    result.children={std::move(left),std::move(right)};
    return result;
}

Expr conditional(Expr test,Expr then,Expr otherwise)
{
    auto result=node(Kind::Conditional,"?:");
    result.children={std::move(test),std::move(then),std::move(otherwise)};
    return result;
}

Expr call(const QString &function,QVector<Expr> arguments)
{
    const auto *info=findFunction(function);
    auto result=node(Kind::Call,info?info->name:function);
    if(info && info->name!=function) result.spelling=function;
    result.children=std::move(arguments);
    return result;
}

Expr aggregate(const QString &function,const QString &generator,Expr body,
               std::optional<Expr> predicate,const QString &binding)
{
    auto result=node(Kind::Aggregate,lower(function));
    if(result.text!=function) result.spelling=function;
    result.generator=generator;
    result.binding=binding;
    result.children={std::move(body)};
    if(predicate) { result.hasPredicate=true; result.children.append(std::move(*predicate)); }
    return result;
}

Expr functionCall(const QString &name,QVector<Expr> arguments)
{
    auto result=node(Kind::FunctionCall,name);
    result.children=std::move(arguments);
    return result;
}

Expr arrayElement(const QString &name,QVector<Expr> indices)
{
    auto result=node(Kind::ArrayElement,name);
    result.children=std::move(indices);
    return result;
}

void assignIds(Expr &expr)
{
    if(expr.authorId.isEmpty()) expr.authorId=newAuthorId();
    for(auto &child: expr.children) assignIds(child);
}

// ---- literals ---------------------------------------------------------------

QString classifyNumber(const QString &lexeme)
{
    static const QRegularExpression hex("^0x[0-9A-Fa-f]+$");
    static const QRegularExpression bin("^[01]+[Bb]$");
    static const QRegularExpression integer("^[0-9]+$");
    static const QRegularExpression real(
        "^(([0-9]+\\.[0-9]*|[0-9]*\\.[0-9]+)([DdEe][+-]?[0-9]+)?|[0-9]+[DdEe][+-]?[0-9]+)$");
    if(hex.match(lexeme).hasMatch()) return "hex";
    if(bin.match(lexeme).hasMatch()) return "binary";
    if(integer.match(lexeme).hasMatch()) return "integer";
    if(real.match(lexeme).hasMatch()) return "real";
    return QString();
}

int significantDigits(const QString &lexeme)
{
    if(classifyNumber(lexeme)!="real" && classifyNumber(lexeme)!="integer") return 0;
    QString mantissa=lexeme.section(QRegularExpression("[DdEe]"),0,0);
    mantissa.remove('.');
    while(mantissa.startsWith('0')) mantissa.remove(0,1);
    while(mantissa.endsWith('0')) mantissa.chop(1);
    return mantissa.size();
}

// ---- parser -----------------------------------------------------------------

namespace {

struct Token {
    enum Type { End, Number, Identifier, String, Operator, Backquote, Bad } type=End;
    QString text;
    int begin=0,end=0;
};

class Parser {
public:
    Parser(const QString &source,const Context &context):text(source),context(context),bindings(context.elements) {}
    ParseResult run();
private:
    const QString &text;
    const Context &context;
    QVector<Token> tokens;
    int position=0;
    QString failure;
    int failureAt=-1;
    QVector<QPair<QString,QString>> bindings;  // name -> element

    void tokenize();
    const Token &peek(int ahead=0) const {
        return tokens[qMin(position+ahead,tokens.size()-1)];
    }
    Token take() { auto t=peek(); if(position<tokens.size()-1) ++position; return t; }
    bool isOp(const QString &op,int ahead=0) const {
        return peek(ahead).type==Token::Operator && peek(ahead).text==op;
    }
    bool isWord(const QString &word,int ahead=0) const {
        return peek(ahead).type==Token::Identifier && lower(peek(ahead).text)==word;
    }
    bool fail(const QString &message,int at) {
        if(failure.isEmpty()) { failure=message; failureAt=at; }
        return false;
    }
    std::optional<Expr> expression(int minimum);
    std::optional<Expr> prefix();
    std::optional<Expr> identifier();
    std::optional<Expr> aggregateNode(const Token &function);
    std::optional<Expr> opaqueFrom(int startToken,const QString &coverage);
    int binaryLevel(const Token &token,QString *op,bool *right) const;
    int matching(int openToken) const;
};

void Parser::tokenize()
{
    int i=0; const int n=text.size();
    auto push=[&](Token::Type type,int begin,int end) {
        tokens.append({type,text.mid(begin,end-begin),begin,end});
    };
    while(i<n) {
        const QChar c=text.at(i);
        if(c.isSpace()) { ++i; continue; }
        if(c=='/' && i+1<n && text.at(i+1)=='/') break;
        if(c=='/' && i+1<n && text.at(i+1)=='*') {
            const int close=text.indexOf("*/",i+2);
            if(close<0) { push(Token::Bad,i,n); return; }
            i=close+2; continue;
        }
        const int begin=i;
        if(c.isDigit() || (c=='.' && i+1<n && text.at(i+1).isDigit())) {
            if(c=='0' && i+1<n && text.at(i+1)=='x') {
                i+=2; while(i<n && (text.at(i).isDigit() ||
                        QString("abcdefABCDEF").contains(text.at(i)))) ++i;
            } else {
                int j=i; while(j<n && (text.at(j)=='0' || text.at(j)=='1')) ++j;
                if(j>i && j<n && (text.at(j)=='b' || text.at(j)=='B') &&
                   !(j+1<n && (text.at(j+1).isLetterOrNumber() || text.at(j+1)=='_'))) {
                    i=j+1;
                } else {
                    while(i<n && text.at(i).isDigit()) ++i;
                    if(i<n && text.at(i)=='.') { ++i; while(i<n && text.at(i).isDigit()) ++i; }
                    if(i<n && QString("DdEe").contains(text.at(i))) {
                        int k=i+1;
                        if(k<n && (text.at(k)=='+' || text.at(k)=='-')) ++k;
                        if(k<n && text.at(k).isDigit()) {
                            while(k<n && text.at(k).isDigit()) ++k;
                            i=k;
                        }
                    }
                }
            }
            push(Token::Number,begin,i); continue;
        }
        if(c.isLetter() || c=='_') {
            while(i<n && (text.at(i).isLetterOrNumber() || text.at(i)=='_')) ++i;
            push(Token::Identifier,begin,i); continue;
        }
        if(c=='"') {
            ++i;
            while(i<n && text.at(i)!='"') { if(text.at(i)=='\\') ++i; ++i; }
            if(i>=n) { push(Token::Bad,begin,n); return; }
            ++i; push(Token::String,begin,i); continue;
        }
        if(c=='`') { ++i; push(Token::Backquote,begin,i); continue; }
        static const QStringList two={"==","!=","<=",">=","&&","||"};
        if(i+1<n && two.contains(text.mid(i,2))) { i+=2; push(Token::Operator,begin,i); continue; }
        if(QString("+-*/%^<>!?:()[],.=").contains(c)) { ++i; push(Token::Operator,begin,i); continue; }
        push(Token::Bad,begin,i+1); ++i;
    }
    tokens.append({Token::End,QString(),n,n});
}

int Parser::matching(int openToken) const
{
    int depth=0;
    for(int k=openToken;k<tokens.size();++k) {
        const auto &t=tokens[k];
        if(t.type==Token::Operator && (t.text=="(" || t.text=="[")) ++depth;
        if(t.type==Token::Operator && (t.text==")" || t.text=="]") && --depth==0) return k;
        if(t.type==Token::End) break;
    }
    return -1;
}

std::optional<Expr> Parser::opaqueFrom(int startToken,const QString &coverage)
{
    // Capture one balanced primary: the keyword/identifier chain plus any
    // bracketed argument lists and member suffixes, exactly as written.
    int last=startToken;
    position=startToken+1;
    for(;;) {
        if(isOp("(") || isOp("[")) {
            const int close=matching(position);
            if(close<0) { fail("Unbalanced brackets",peek().begin); return std::nullopt; }
            last=close; position=close+1; continue;
        }
        if(isOp(".") && peek(1).type==Token::Identifier) { last=position+1; position+=2; continue; }
        break;
    }
    auto result=node(Kind::Opaque,text.mid(tokens[startToken].begin,
                                           tokens[last].end-tokens[startToken].begin));
    result.coverageId=coverage;
    result.begin=tokens[startToken].begin; result.end=tokens[last].end;
    return result;
}

std::optional<Expr> Parser::aggregateNode(const Token &function)
{
    const int start=position-1;
    take(); // (
    if(peek().type!=Token::Identifier || elementOfGenerator(peek().text).isEmpty()) {
        fail("An aggregate needs an element generator such as facets",peek().begin);
        return std::nullopt;
    }
    const auto generator=take();
    // Indexed or relative generators (edge[1].vertices ...) are selector syntax
    // owned by V10a; keep the whole aggregate as a labelled opaque node.
    if(isOp("[") || isOp(".")) return opaqueFrom(start,"expr.aggregate");
    QString binding;
    if(peek().type==Token::Identifier && !isWord("where")) binding=take().text;
    bindings.append({binding,elementOfGenerator(generator.text)});
    std::optional<Expr> predicate;
    if(isWord("where")) {
        take();
        predicate=expression(EQUATION);
        if(!predicate) { bindings.removeLast(); return std::nullopt; }
    }
    if(!isOp(",")) {
        bindings.removeLast();
        fail("Aggregate syntax is "+lower(function.text)+"(generator [name] [where condition], expression)",
             peek().begin);
        return std::nullopt;
    }
    take();
    auto body=expression(EQUATION);
    bindings.removeLast();
    if(!body) return std::nullopt;
    if(!isOp(")")) { fail("Missing ')' after aggregate expression",peek().begin); return std::nullopt; }
    const auto close=take();
    auto result=aggregate(function.text,generator.text,*body,predicate,binding);
    result.begin=function.begin; result.end=close.end;
    return result;
}

std::optional<Expr> Parser::identifier()
{
    const int start=position;
    const auto token=take();
    const auto key=lower(token.text);
    auto located=[&](Expr e) { e.begin=token.begin; e.end=tokens[position-1].end; return e; };

    if(key=="dot_product") { fail("dot_product is an infix matrix operator",token.begin); return std::nullopt; }
    const auto deferred=deferredFamily(key);
    if(!deferred.isEmpty()) return opaqueFrom(start,deferred);

    if(const auto *info=findFunction(key)) {
        if(!isOp("(")) { fail(info->name+" needs a parenthesized argument list",peek().begin); return std::nullopt; }
        take();
        QVector<Expr> arguments;
        if(!isOp(")")) for(;;) {
            auto argument=expression(EQUATION);
            if(!argument) return std::nullopt;
            arguments.append(*argument);
            if(isOp(",")) { take(); continue; }
            break;
        }
        if(!isOp(")")) { fail("Missing ')' after function arguments",peek().begin); return std::nullopt; }
        take();
        return located(call(token.text,arguments));
    }
    if(aggregateFunctions().contains(key) && isOp("(")) return aggregateNode(token);
    if(key=="pi" || key=="e" || key=="g") return located(constant(token.text));
    if(!elementOfGenerator(key).isEmpty() && isOp("[")) {
        take();
        auto index=expression(EQUATION);
        if(!index) return std::nullopt;
        if(!isOp("]")) { fail("Missing ']' after element index",peek().begin); return std::nullopt; }
        take();
        if(!isOp(".") || peek(1).type!=Token::Identifier) {
            // A bare element reference or a relative generator is V10a syntax.
            position=start; return opaqueFrom(start,"expr.attributes");
        }
        take();
        const auto name=take();
        // edge[1].vertices and chained member access are generators (V10a).
        if(isOp(".") || isOp("[") || !elementOfGenerator(name.text).isEmpty()) {
            position=start; return opaqueFrom(start,"expr.attributes");
        }
        return located(elementAttribute(token.text,*index,name.text));
    }
    for(const auto &variable: internalVariables())
        if(variable.name==key) return located(internalVariable(token.text));
    if(isOp(".") && peek(1).type==Token::Identifier) {
        for(const auto &binding: bindings)
            if(!binding.first.isEmpty() && binding.first==token.text) {
                take(); const auto name=take();
                return located(attribute(name.text,token.text));
            }
        return opaqueFrom(start,"expr.quantity_values");
    }
    // V11: name(args) is a user-defined function call and name[i]... an
    // array element (the lexer's FUNCTION_IDENT_ and ARRAYIDENT_).  An
    // attribute keyword followed by '[' is extra-attribute array syntax,
    // which stays labelled (card V10a).
    if(isOp("(")) {
        take();
        QVector<Expr> arguments;
        if(!isOp(")")) for(;;) {
            auto argument=expression(EQUATION);
            if(!argument) return std::nullopt;
            arguments.append(*argument);
            if(isOp(",")) { take(); continue; }
            break;
        }
        if(!isOp(")")) { fail("Missing ')' after function arguments",peek().begin); return std::nullopt; }
        take();
        return located(functionCall(token.text,arguments));
    }
    if(isOp("[")) {
        if(findAttribute(key) && !context.parameters.contains(token.text)) return opaqueFrom(start,"expr.attributes");
        QVector<Expr> indices;
        while(isOp("[")) {
            take();
            auto index=expression(EQUATION);
            if(!index) return std::nullopt;
            if(!isOp("]")) { fail("Missing ']' after array index",peek().begin); return std::nullopt; }
            take();
            indices.append(*index);
        }
        if(isOp(".")) { position=start; return opaqueFrom(start,"expr.attributes"); }
        return located(arrayElement(token.text,indices));
    }
    // Attribute words and coordinates are keywords in src/datafile.lex, so a
    // declared parameter cannot share their spelling.
    if(findAttribute(key) && !context.parameters.contains(token.text))
        return located(attribute(token.text));
    return located(symbol(token.text));
}

std::optional<Expr> Parser::prefix()
{
    const auto token=peek();
    switch(token.type) {
    case Token::Number: {
        take();
        auto result=number(token.text);
        result.begin=token.begin; result.end=token.end;
        if(result.numberClass.isEmpty()) {
            fail("'"+token.text+"' is not one Evolver numeric token",token.begin);
            return std::nullopt;
        }
        return result;
    }
    case Token::String: {
        take(); auto result=string(token.text);
        result.begin=token.begin; result.end=token.end; return result;
    }
    case Token::Identifier:
        if(isWord("not")) {
            take(); auto operand=expression(COMPARE);
            if(!operand) return std::nullopt;
            auto result=unary(token.text,*operand);
            result.begin=token.begin; result.end=operand->end; return result;
        }
        return identifier();
    case Token::Backquote: {
        int k=position+1;
        while(k<tokens.size() && tokens[k].type!=Token::Backquote && tokens[k].type!=Token::End) ++k;
        if(tokens[k].type!=Token::Backquote) { fail("Unterminated backquoted command",token.begin); return std::nullopt; }
        auto result=node(Kind::Opaque,text.mid(token.begin,tokens[k].end-token.begin));
        result.coverageId="program.exec"; result.begin=token.begin; result.end=tokens[k].end;
        position=k+1; return result;
    }
    case Token::Operator:
        if(token.text=="(") {
            take(); auto inner=expression(EQUATION);
            if(!inner) return std::nullopt;
            if(!isOp(")")) { fail("Missing ')'",peek().begin); return std::nullopt; }
            take(); return inner;
        }
        if(token.text=="-" || token.text=="+" || token.text=="!") {
            take();
            auto operand=expression(token.text=="!"?COMPARE:POWER);
            if(!operand) return std::nullopt;
            auto result=unary(token.text,*operand);
            result.begin=token.begin; result.end=operand->end; return result;
        }
        break;
    case Token::End:
        fail("The expression ends where an operand is needed",token.begin);
        return std::nullopt;
    default: break;
    }
    fail("Unexpected '"+token.text+"'",token.begin);
    return std::nullopt;
}

int Parser::binaryLevel(const Token &token,QString *op,bool *right) const
{
    *right=false;
    if(token.type==Token::Identifier) {
        const auto key=lower(token.text);
        if(key=="and") { *op="&&"; return AND; }
        if(key=="or") { *op="||"; return OR; }
        if(key=="mod") { *op="%"; return MULTIPLY; }
        if(key=="idiv" || key=="imod") { *op=key; return MULTIPLY; }
        return 0;
    }
    if(token.type!=Token::Operator) return 0;
    const auto &t=token.text;
    if(t=="=") {
        if(context.where==Context::Command) { *op="=="; *right=true; return COMPARE; }
        *op="="; return EQUATION;
    }
    if(t=="?") { *op="?"; *right=true; return CONDITIONAL; }
    if(t=="||") { *op=t; return OR; }
    if(t=="&&") { *op=t; return AND; }
    if(t=="==" || t=="!=" || t=="<" || t==">" || t=="<=" || t==">=") { *op=t; *right=true; return COMPARE; }
    if(t=="+" || t=="-") { *op=t; return ADD; }
    if(t=="*" || t=="/" || t=="%") { *op=t; return MULTIPLY; }
    if(t=="^") { *op=t; return POWER; }
    return 0;
}

std::optional<Expr> Parser::expression(int minimum)
{
    auto left=prefix();
    if(!left) return std::nullopt;
    for(;;) {
        QString op; bool right=false;
        const auto token=peek();
        const int level=binaryLevel(token,&op,&right);
        if(level==0 || level<minimum) break;
        take();
        if(op=="?") {
            auto then=expression(EQUATION);
            if(!then) return std::nullopt;
            if(!isOp(":")) { fail("A conditional needs ':' after its first branch",peek().begin); return std::nullopt; }
            take();
            auto otherwise=expression(CONDITIONAL);
            if(!otherwise) return std::nullopt;
            const int begin=left->begin;
            left=conditional(*left,*then,*otherwise);
            left->begin=begin; left->end=otherwise->end;
            continue;
        }
        auto rhs=expression(right?level:level+1);
        if(!rhs) return std::nullopt;
        const int begin=left->begin;
        auto combined=binary(op,*left,*rhs);
        if(token.type==Token::Identifier || (token.text=="=" && op=="=="))
            combined.spelling=token.text;
        combined.begin=begin; combined.end=rhs->end;
        left=combined;
    }
    return left;
}

ParseResult Parser::run()
{
    ParseResult result;
    tokenize();
    for(const auto &t: tokens) if(t.type==Token::Bad) {
        result.diagnostics.append({Diagnostic::Error,"syntax","Unrecognized text '"+t.text+"'",{},"expression"});
        result.errorOffset=t.begin; return result;
    }
    for(const auto &t: tokens) if(t.type==Token::Identifier && lower(t.text)=="dot_product") {
        // An array-valued infix operator: the whole expression is matrix syntax.
        auto opaque=node(Kind::Opaque,text.trimmed());
        opaque.coverageId="expr.matrix"; opaque.begin=0; opaque.end=text.size();
        assignIds(opaque); result.expr=opaque; return result;
    }
    auto expr=expression(EQUATION);
    if(!expr && failure.isEmpty()) fail("Incomplete expression",0);
    if(expr && peek().type!=Token::End)
        fail("Unexpected '"+peek().text+"' after a complete expression",peek().begin);
    if(!failure.isEmpty()) {
        result.diagnostics.append({Diagnostic::Error,"syntax",failure,{},"expression"});
        result.errorOffset=failureAt; return result;
    }
    assignIds(*expr);
    result.expr=expr;
    return result;
}

} // namespace

ParseResult parse(const QString &text,const Context &context)
{
    return Parser(text,context).run();
}

// ---- emission and display ----------------------------------------------------

namespace {

int levelOf(const Expr &e)
{
    switch(e.kind) {
    case Kind::Unary: return e.text=="!"?NOT:NEGATE;
    case Kind::Binary: {
        if(e.text=="=") return EQUATION;
        if(const auto *info=findOperator(e.text,true)) return info->precedence;
        return PRIMARY;
    }
    case Kind::Conditional: return CONDITIONAL;
    default: return PRIMARY;
    }
}

bool rightAssociative(const QString &op)
{
    const auto *info=findOperator(op,true);
    return info && info->rightAssociative;
}

struct Printer {
    bool pretty=false;

    QString op(const Expr &e) const {
        if(!pretty) {
            if(e.kind==Kind::Binary && !e.spelling.isEmpty() && e.spelling!="=") return e.spelling;
            if(e.kind==Kind::Unary && !e.spelling.isEmpty()) return e.spelling;
            return e.text;
        }
        static const QHash<QString,QString> symbols={
            {"*",QString::fromUtf8("·")},{"<=",QString::fromUtf8("≤")},
            {">=",QString::fromUtf8("≥")},{"!=",QString::fromUtf8("≠")},
            {"==","="},{"&&",QString::fromUtf8("∧")},{"||",QString::fromUtf8("∨")},
            {"%","mod"},{"idiv","div"},{"imod","imod"},{"=","="}};
        if(e.kind==Kind::Unary) return e.text=="!"?QString::fromUtf8("¬"):
                                       e.text=="-"?QString::fromUtf8("−"):e.text;
        return symbols.value(e.text,e.text);
    }

    QString wrap(const Expr &child,bool parens) const {
        const auto body=print(child);
        return parens?"("+body+")":body;
    }

    QString print(const Expr &e) const {
        switch(e.kind) {
        case Kind::Hole: return pretty?QString::fromUtf8("□"):QString("<?>");
        case Kind::Number: case Kind::String: case Kind::Opaque: case Kind::Symbol:
            return e.text;
        case Kind::Constant:
            if(pretty && e.text=="pi") return QString::fromUtf8("π");
            return e.spelling.isEmpty()?e.text:e.spelling;
        case Kind::InternalVariable: return e.spelling.isEmpty()?e.text:e.spelling;
        case Kind::Attribute:
            if(!e.element.isEmpty())
                return (e.spelling.isEmpty()?e.element:e.spelling)+"["+print(e.children.value(0))+"]."+e.text;
            return e.qualifier.isEmpty()?e.text:e.qualifier+"."+e.text;
        case Kind::Unary: {
            const auto &operand=e.children.value(0);
            bool parens=levelOf(operand)<levelOf(e) ||
                (operand.kind==Kind::Unary);
            if(e.text=="!" && (operand.kind==Kind::Binary || operand.kind==Kind::Conditional)) parens=true;
            const auto symbol=op(e);
            return symbol+(symbol.size()>1 && symbol.at(0).isLetter()?" ":"")+wrap(operand,parens);
        }
        case Kind::Binary: {
            const int level=levelOf(e);
            const bool right=rightAssociative(e.text) && e.text!="=";
            const auto &l=e.children.value(0),&r=e.children.value(1);
            const bool lp=levelOf(l)<level || (levelOf(l)==level && right);
            const bool rp=levelOf(r)<level || (levelOf(r)==level && !right) ||
                          (e.text=="^" && r.kind==Kind::Unary);
            return wrap(l,lp)+" "+op(e)+" "+wrap(r,rp);
        }
        case Kind::Conditional: {
            const auto &t=e.children.value(0),&a=e.children.value(1),&b=e.children.value(2);
            if(pretty) return "if "+print(t)+" then "+print(a)+" else "+print(b);
            return wrap(t,levelOf(t)<=CONDITIONAL)+" ? "+wrap(a,levelOf(a)<=CONDITIONAL)+
                   " : "+wrap(b,levelOf(b)<CONDITIONAL);
        }
        case Kind::FunctionCall: {
            QStringList arguments;
            for(const auto &child: e.children) arguments<<print(child);
            return e.text+"("+arguments.join(", ")+")";
        }
        case Kind::ArrayElement: {
            QString text=e.text;
            for(const auto &child: e.children) text+="["+print(child)+"]";
            return text;
        }
        case Kind::Call: {
            QStringList arguments;
            for(const auto &child: e.children) arguments<<print(child);
            if(pretty && e.text=="sqrt" && e.children.size()==1)
                return QString::fromUtf8("√(")+arguments.value(0)+")";
            if(pretty && e.text=="abs" && e.children.size()==1) return "|"+arguments.value(0)+"|";
            return (e.spelling.isEmpty()?e.text:e.spelling)+"("+arguments.join(", ")+")";
        }
        case Kind::Aggregate: {
            QString generator=e.generator;
            if(!e.binding.isEmpty()) generator+=" "+e.binding;
            if(e.hasPredicate) generator+=(pretty?" | ":" where ")+print(e.children.value(1));
            const auto name=e.spelling.isEmpty()?e.text:e.spelling;
            if(pretty) {
                const auto head=e.text=="sum"?QString::fromUtf8("Σ"):
                                e.text=="count"?QString("#"):e.text;
                return head+"["+generator+"]("+print(e.children.value(0))+")";
            }
            return name+"("+generator+", "+print(e.children.value(0))+")";
        }
        }
        return QString();
    }
};

void describeInto(const Expr &e,int depth,QStringList &lines)
{
    static const QHash<int,QString> names={
        {int(Kind::Hole),"Hole"},{int(Kind::Number),"Number"},{int(Kind::String),"String"},
        {int(Kind::Constant),"Constant"},{int(Kind::Symbol),"Symbol"},
        {int(Kind::InternalVariable),"InternalVariable"},{int(Kind::Attribute),"Attribute"},
        {int(Kind::Unary),"Unary"},{int(Kind::Binary),"Binary"},
        {int(Kind::Conditional),"Conditional"},{int(Kind::Call),"Call"},
        {int(Kind::Aggregate),"Aggregate"},{int(Kind::Opaque),"Opaque"},
        {int(Kind::FunctionCall),"FunctionCall"},{int(Kind::ArrayElement),"ArrayElement"}};
    QString line=QString(depth*2,' ')+names.value(int(e.kind))+" "+e.text;
    if(e.kind==Kind::Number) line+=" ["+e.numberClass+"]";
    if(!e.element.isEmpty()) line+=" of "+e.element;
    if(!e.qualifier.isEmpty()) line+=" of "+e.qualifier;
    if(e.kind==Kind::Aggregate) line+=" over "+e.generator+(e.binding.isEmpty()?"":" "+e.binding)+
                                       (e.hasPredicate?" where":"");
    if(!e.coverageId.isEmpty()) line+=" ("+e.coverageId+")";
    if(!e.spelling.isEmpty()) line+=" spelled '"+e.spelling+"'";
    lines<<line;
    for(const auto &child: e.children) describeInto(child,depth+1,lines);
}

} // namespace

QString emitSource(const Expr &expr,bool listSafe)
{
    const auto text=Printer{false}.print(expr);
    // A space or a leading sign would split one datafile list item in two.
    if(listSafe && (text.contains(' ') || text.startsWith('-') || text.startsWith('+')))
        return "("+text+")";
    return text;
}

QString display(const Expr &expr) { return Printer{true}.print(expr); }

QString describe(const Expr &expr)
{
    QStringList lines; describeInto(expr,0,lines); return lines.join('\n');
}

bool structurallyEqual(const Expr &a,const Expr &b)
{
    if(a.kind!=b.kind || a.text!=b.text || a.element!=b.element || a.qualifier!=b.qualifier ||
       lower(a.generator)!=lower(b.generator) || a.binding!=b.binding ||
       a.hasPredicate!=b.hasPredicate || a.children.size()!=b.children.size()) return false;
    for(int i=0;i<a.children.size();++i)
        if(!structurallyEqual(a.children[i],b.children[i])) return false;
    return true;
}

// ---- types and validation -----------------------------------------------------

ValueType typeOf(const Expr &e)
{
    switch(e.kind) {
    case Kind::Hole: case Kind::Opaque: return ValueType::Unknown;
    case Kind::String: return ValueType::String;
    case Kind::Unary: return e.text=="!"?ValueType::Boolean:ValueType::Numeric;
    case Kind::Binary:
        if(const auto *info=findOperator(e.text,true)) return info->result;
        return ValueType::Unknown;
    case Kind::Conditional: {
        const auto a=typeOf(e.children.value(1)),b=typeOf(e.children.value(2));
        return a==b?a:ValueType::Numeric;
    }
    default: return ValueType::Numeric;
    }
}

QString typeName(ValueType type)
{
    switch(type) {
    case ValueType::Numeric: return "numeric";
    case ValueType::Boolean: return "boolean";
    case ValueType::String: return "string";
    default: return "unknown";
    }
}

namespace {

struct Validator {
    const Context &context;
    QList<Diagnostic> out;
    QVector<QPair<QString,QString>> scope;   // binding -> element
    const Expr *root=nullptr;
    bool datafile() const { return context.where!=Context::Command; }

    void error(const Expr &e,const QString &code,const QString &message,
               Diagnostic::Severity severity=Diagnostic::Error) {
        out.append({severity,code,message,e.authorId,"expression"});
    }
    void numeric(const Expr &parent,const Expr &child,const QString &role) {
        if(typeOf(child)==ValueType::String)
            error(child,"type_mismatch","A string cannot be the "+role+" of "+
                  (parent.kind==Kind::Call?parent.text+"()":"'"+parent.text+"'")+
                  "; a numeric or boolean value is required");
    }
    void attribute(const Expr &e) {
        const auto *info=findAttribute(e.text);
        QString element;
        if(!e.element.isEmpty()) {
            element=e.element;
            if(datafile())
                error(e,"attribute_context","Element attributes do not exist while the datafile is read");
        } else if(!e.qualifier.isEmpty()) {
            for(int i=scope.size()-1;i>=0;--i) if(scope[i].first==e.qualifier) { element=scope[i].second; break; }
            if(element.isEmpty()) {
                error(e,"attribute_scope","'"+e.qualifier+"' is not an element name bound by an enclosing aggregate");
                return;
            }
        } else if(!scope.isEmpty()) {
            element=scope.last().second;
        } else if((context.where==Context::ConstraintFormula || context.where==Context::MethodIntegrand) &&
                  isCoordinate(e.text)) {
            const int axis=coordinateIndex(e.text);
            const int limit=context.where==Context::MethodIntegrand && context.integrandCoordinates>0
                            ?context.integrandCoordinates:context.spaceDimension;
            if(limit>0 && axis>limit)
                error(e,"coordinate_dimension","'"+e.text+"' is coordinate "+QString::number(axis)+
                      ", but the "+(limit==context.spaceDimension?QString("model has"):QString("integrand has"))+
                      " only "+QString::number(limit)+" coordinates (x1..x"+QString::number(limit)+")");
            return;
        } else if(context.where==Context::BoundaryComponent && isCoordinate(e.text)) {
            error(e,"boundary_coordinate","A boundary coordinate function depends only on its "
                  "parameters p1..p"+QString::number(qMax(1,context.boundaryParameters))+
                  "; '"+e.text+"' is a space coordinate");
            return;
        } else {
            error(e,"attribute_scope","'"+e.text+"' is an element attribute: use it inside an aggregate "
                  "or as element[index]."+e.text);
            return;
        }
        if(!info) {
            error(e,"attribute_unknown","'"+e.text+"' is not a built-in attribute; a user extra attribute "
                  "is checked by the engine (V08c)",Diagnostic::Warning);
            return;
        }
        if(!info->elements.contains(element))
            error(e,"attribute_element","'"+e.text+"' is not an attribute of a "+element+
                  "; it applies to "+info->elements.join(", "));
    }
    void visit(const Expr &e) {
        switch(e.kind) {
        case Kind::Hole:
            error(e,"incomplete","An operand is still empty"); return;
        case Kind::Number:
            if(e.numberClass.isEmpty() || classifyNumber(e.text)!=e.numberClass)
                error(e,"invalid_number","'"+e.text+"' is not one Evolver numeric literal");
            // src/datafile.lex accepts a D exponent but converts the lexeme
            // with atof(): measured in V06, Windows reads 1.5D+2 as 150 and
            // glibc as 1.5.  The lexeme is kept; the user is told.
            else if(e.numberClass=="real" && e.text.contains(QRegularExpression("[Dd]")))
                error(e,"exponent_portability","'"+e.text+"' uses a D exponent, which the engine's C "
                      "library may read differently (Windows: 150 for 1.5D+2, glibc: 1.5); use E for a "
                      "portable value",Diagnostic::Warning);
            return;
        case Kind::String: return;
        case Kind::Constant: case Kind::InternalVariable: return;
        case Kind::Symbol: {
            const int parameter=boundaryParameterIndex(e.text);
            if(parameter>0 || (e.text.size()==2 && e.text[0].toLower()=='p' && e.text[1]=='0')) {
                if(context.where==Context::BoundaryComponent) {
                    if(parameter<1 || parameter>context.boundaryParameters)
                        error(e,"boundary_parameter","'"+e.text+"' is not a parameter of this boundary; it "
                              "has "+QString::number(context.boundaryParameters)+" parameter"+
                              (context.boundaryParameters==1?"":"s")+" (p1..p"+
                              QString::number(context.boundaryParameters)+")");
                    return;
                }
                if(datafile()) {
                    error(e,"boundary_parameter","'"+e.text+"' is a boundary parameter; only a parametric "
                          "boundary's coordinate functions can use p1..p9");
                    return;
                }
            }
            bool known=false;
            for(const auto &name: context.parameters) if(name.compare(e.text,Qt::CaseInsensitive)==0) known=true;
            if(!known) error(e,"unknown_symbol","'"+e.text+"' is not a declared parameter or variable",
                             context.allowUnknownSymbols?Diagnostic::Warning:Diagnostic::Error);
            return;
        }
        case Kind::Attribute:
            if(!e.element.isEmpty()) { visit(e.children.value(0)); numeric(e,e.children.value(0),"index"); }
            attribute(e); return;
        case Kind::Unary:
            if(e.children.size()!=1) { error(e,"arity","'"+e.text+"' takes one operand"); return; }
            visit(e.children[0]); numeric(e,e.children[0],"operand"); return;
        case Kind::Binary:
            if(e.children.size()!=2) { error(e,"arity","'"+e.text+"' takes two operands"); return; }
            if(e.text=="=" && context.where!=Context::ConstraintFormula)
                error(e,"equation_context","A formula equation belongs in a datafile constraint");
            else if(e.text=="=" && context.where==Context::ConstraintFormula && &e!=root)
                error(e,"equation_context","A constraint formula has at most one '=', at its top level");
            visit(e.children[0]); visit(e.children[1]);
            numeric(e,e.children[0],"left operand"); numeric(e,e.children[1],"right operand");
            return;
        case Kind::Conditional:
            if(e.children.size()!=3) { error(e,"arity","A conditional has a test and two branches"); return; }
            for(const auto &child: e.children) visit(child);
            numeric(e,e.children[0],"test");
            return;
        case Kind::Call: {
            const auto *info=findFunction(e.text);
            if(!info) { error(e,"unknown_function","'"+e.text+"' is not a registered math function"); return; }
            if(e.children.size()!=info->arity)
                error(e,"arity",info->name+" takes "+QString::number(info->arity)+" argument"+
                      (info->arity==1?"":"s")+", not "+QString::number(e.children.size()));
            for(const auto &child: e.children) { visit(child); numeric(e,child,"argument"); }
            return;
        }
        case Kind::Aggregate: {
            if(!aggregateFunctions().contains(e.text))
                error(e,"unknown_aggregate","'"+e.text+"' is not an aggregate function");
            const auto element=elementOfGenerator(e.generator);
            if(element.isEmpty()) {
                error(e,"generator","'"+e.generator+"' is not an element generator"); return;
            }
            if(datafile())
                error(e,"aggregate_context","Aggregates over elements are commands, not datafile values");
            if(e.children.isEmpty()) { error(e,"arity","An aggregate needs an expression"); return; }
            scope.append({e.binding,element});
            if(e.hasPredicate) { visit(e.children.value(1)); numeric(e,e.children.value(1),"where condition"); }
            visit(e.children[0]); numeric(e,e.children[0],"expression");
            scope.removeLast();
            return;
        }
        case Kind::Opaque:
            error(e,"opaque","Not converted to a visual node; owned by coverage row "+e.coverageId+
                  ". The engine validates this text.",Diagnostic::Warning);
            return;
        case Kind::FunctionCall: {
            if(datafile()) error(e,"function_context","A user-defined function is called in commands, not in "
                                 "datafile values");
            int arity=-2;
            for(const auto &f: context.functions) if(f.first.compare(e.text,Qt::CaseInsensitive)==0) arity=f.second;
            if(arity==-2)
                error(e,"unknown_function","'"+e.text+"' is not a function defined before this point; the "
                      "engine reads it as an unexpected new identifier (engine error 2381)",
                      context.allowUnknownSymbols?Diagnostic::Warning:Diagnostic::Error);
            else if(arity>=0 && arity!=e.children.size())
                error(e,"arity","Function '"+e.text+"' needs "+QString::number(arity)+" argument"+
                      (arity==1?"":"s")+"; the call has "+QString::number(e.children.size())+" (engine error 2620)");
            for(const auto &child: e.children) { visit(child); numeric(e,child,"argument"); }
            return;
        }
        case Kind::ArrayElement: {
            int dimensions=-2;
            for(const auto &a: context.arrays) if(a.first.compare(e.text,Qt::CaseInsensitive)==0) dimensions=a.second;
            if(dimensions==-2)
                error(e,"unknown_array","'"+e.text+"' is not an array defined before this point; the engine "
                      "reads it as an unexpected new identifier (engine error 2381)",
                      context.allowUnknownSymbols?Diagnostic::Warning:Diagnostic::Error);
            else if(dimensions>0 && dimensions!=e.children.size())
                error(e,"array_indexes","Array '"+e.text+"' needs "+QString::number(dimensions)+" index"+
                      (dimensions==1?"":"es")+"; this has "+QString::number(e.children.size())+" (engine error 3268)");
            for(const auto &child: e.children) {
                visit(child); numeric(e,child,"index");
                // Indexing starts at 1 (engine error 2238 for 0, measured).
                if(child.kind==Kind::Number && child.text.toDouble()<1)
                    error(child,"array_index_positive","An array index starts at 1; "+child.text+
                          " is not positive (engine error 2238)");
                if(child.kind==Kind::Unary && child.text=="-")
                    error(child,"array_index_positive","An array index must be positive (engine error 2238)");
            }
            return;
        }
        }
    }
};

void collectOpaque(const Expr &e,QStringList &rows)
{
    if(e.kind==Kind::Opaque && !rows.contains(e.coverageId)) rows<<e.coverageId;
    for(const auto &child: e.children) collectOpaque(child,rows);
}

} // namespace

QList<Diagnostic> validate(const Expr &expr,const Context &context)
{
    Validator validator{context,{},context.elements,&expr};
    validator.visit(expr);
    if(context.where!=Context::Command && typeOf(expr)==ValueType::String)
        validator.error(expr,"type_mismatch","A datafile value must be numeric");
    return validator.out;
}

bool hasErrors(const QList<Diagnostic> &diagnostics)
{
    return std::any_of(diagnostics.begin(),diagnostics.end(),
                       [](const Diagnostic &d) { return d.severity==Diagnostic::Error; });
}

QStringList opaqueCoverage(const Expr &expr)
{
    QStringList rows; collectOpaque(expr,rows); return rows;
}

const Expr *at(const Expr &root,const Path &path)
{
    const Expr *current=&root;
    for(int index: path) {
        if(index<0 || index>=current->children.size()) return nullptr;
        current=&current->children[index];
    }
    return current;
}

Expr *at(Expr &root,const Path &path)
{
    Expr *current=&root;
    for(int index: path) {
        if(index<0 || index>=current->children.size()) return nullptr;
        current=&current->children[index];
    }
    return current;
}

// ---- builder --------------------------------------------------------------------

Builder::Builder()
{
    auto start=hole(); assignIds(start);
    states.append({start,{},"New expression"});
}

void Builder::push(Expr root,Path selection,const QString &action)
{
    assignIds(root);
    states.resize(cursor+1);
    states.append({std::move(root),std::move(selection),action});
    cursor=states.size()-1;
    constexpr int limit=256;
    if(states.size()>limit) { states.remove(0,states.size()-limit); cursor=states.size()-1; }
}

void Builder::select(const Path &path)
{
    if(at(root(),path)) states[cursor].selection=path;
}

void Builder::reset(Expr root,const QString &action)
{
    assignIds(root);
    states={{std::move(root),{},action}};
    cursor=0;
}

bool Builder::replaceSelected(Expr replacement,const QString &action)
{
    auto next=root();
    auto *target=at(next,selection());
    if(!target) return false;
    *target=std::move(replacement);
    push(next,selection(),action);
    return true;
}

bool Builder::setLiteral(const QString &lexeme)
{
    const auto trimmed=lexeme.trimmed();
    if(!classifyNumber(trimmed).isEmpty()) return replaceSelected(number(trimmed),"Set literal "+trimmed);
    if((trimmed.startsWith('-') || trimmed.startsWith('+')) && !classifyNumber(trimmed.mid(1)).isEmpty())
        return replaceSelected(unary(trimmed.left(1),number(trimmed.mid(1))),"Set literal "+trimmed);
    return false;
}

bool Builder::wrapUnary(const QString &op)
{
    if(!findOperator(lower(op)=="not"?QString("!"):op,false) || !selected()) return false;
    return replaceSelected(unary(op,*selected()),"Apply "+op);
}

bool Builder::wrapBinary(const QString &op,bool selectionOnLeft)
{
    const auto key=lower(op);
    const QString canonical=key=="and"?"&&":key=="or"?"||":key=="mod"?"%":key;
    if(!findOperator(canonical,true) || !selected()) return false;
    auto current=*selected();
    auto combined=selectionOnLeft?binary(op,current,hole()):binary(op,hole(),current);
    if(!replaceSelected(combined,"Combine with "+op)) return false;
    auto path=selection(); path.append(selectionOnLeft?1:0);
    states[cursor].selection=path;
    return true;
}

bool Builder::wrapCall(const QString &function)
{
    const auto *info=findFunction(function);
    if(!info || !selected()) return false;
    QVector<Expr> arguments={*selected()};
    while(arguments.size()<info->arity) arguments.append(hole());
    if(!replaceSelected(call(info->name,arguments),"Apply "+info->name)) return false;
    if(info->arity>1) { auto path=selection(); path.append(1); states[cursor].selection=path; }
    return true;
}

bool Builder::wrapConditional()
{
    if(!selected()) return false;
    if(!replaceSelected(conditional(*selected(),hole(),hole()),"Make conditional")) return false;
    auto path=selection(); path.append(1); states[cursor].selection=path;
    return true;
}

bool Builder::wrapAggregate(const QString &function,const QString &generator,
                            const QString &binding,bool withPredicate)
{
    if(!aggregateFunctions().contains(lower(function)) || elementOfGenerator(generator).isEmpty() ||
       !selected()) return false;
    std::optional<Expr> predicate;
    if(withPredicate) predicate=hole();
    if(!replaceSelected(aggregate(lower(function),generator,*selected(),predicate,binding),
                        "Aggregate "+lower(function)+" over "+generator)) return false;
    if(withPredicate) { auto path=selection(); path.append(1); states[cursor].selection=path; }
    return true;
}

bool Builder::wrapFunctionCall(const QString &name,int arity)
{
    if(name.trimmed().isEmpty() || !selected() || arity<0) return false;
    QVector<Expr> arguments;
    if(arity>0) arguments.append(*selected());
    while(arguments.size()<arity) arguments.append(hole());
    if(!replaceSelected(functionCall(name,arguments),"Call "+name)) return false;
    if(arity>1) { auto path=selection(); path.append(1); states[cursor].selection=path; }
    return true;
}

bool Builder::wrapArrayElement(const QString &name,int dimensions)
{
    if(name.trimmed().isEmpty() || !selected() || dimensions<1) return false;
    QVector<Expr> indices={*selected()};
    while(indices.size()<dimensions) indices.append(hole());
    if(!replaceSelected(arrayElement(name,indices),"Index "+name)) return false;
    if(dimensions>1) { auto path=selection(); path.append(1); states[cursor].selection=path; }
    return true;
}

bool Builder::clearSelected() { return replaceSelected(hole(),"Clear operand"); }

bool Builder::importText(const QString &text,const Context &context,QList<Diagnostic> *diagnostics)
{
    auto result=parse(text,context);
    if(diagnostics) *diagnostics=result.diagnostics;
    if(!result.expr) return false;
    return replaceSelected(*result.expr,"Import text");
}

bool Builder::selectNextHole()
{
    std::function<bool(const Expr &,Path &)> find=[&](const Expr &e,Path &path) {
        if(e.kind==Kind::Hole) return true;
        for(int i=0;i<e.children.size();++i) {
            path.append(i);
            if(find(e.children[i],path)) return true;
            path.removeLast();
        }
        return false;
    };
    Path path;
    if(!find(root(),path)) return false;
    states[cursor].selection=path;
    return true;
}

bool Builder::undo() { if(!canUndo()) return false; --cursor; return true; }
bool Builder::redo() { if(!canRedo()) return false; ++cursor; return true; }

QStringList Builder::history() const
{
    QStringList list; for(const auto &state: states) list<<state.action; return list;
}

} // namespace Expressions
} // namespace Authoring
