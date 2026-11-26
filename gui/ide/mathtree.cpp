// Editor math view (D-242, Task 2): see mathtree.h. The grammar is the
// expression part of src/command.yac with the datafile lexer of
// src/datafile.lex: `=` is the datafile equation (lowest, %left), `**` lexes
// as `^`, keywords ignore case. Anything outside that subset (brackets, `.`,
// strings, assignments, aggregates) makes parse() give up rather than guess.
#include "ide/mathtree.h"
#include "ide/felexer.h"

#include <QHash>
#include <QSet>
#include <QStringList>
#include <utility>

namespace Ide {
namespace {

// src/command.yac 198-213, lowest first; UMINUS_TOK sits between '*' and '^'.
constexpr int kEquation=1, kConditional=2, kNot=5, kUnaryMinus=10, kAtom=100;

const QSet<QString> &rightAssociative()
{
    // %right '?' ':', %right NOT_TOK, %right EQ_TOK '>' '<' LE_TOK GE_TOK NE_TOK.
    static const QSet<QString> set{"?",":","not","!","==","<",">","<=",">=","!="};
    return set;
}

bool isWordOperator(const QString &lower)
{
    return lower==u"and" || lower==u"or" || lower==u"not" || lower==u"idiv" || lower==u"imod";
}

bool isRelation(const QString &lower)
{
    return lower==u"=" || lower==u"==" || lower==u"!=" || lower==u"<" || lower==u">" ||
           lower==u"<=" || lower==u">=";
}

bool isIdentStart(QChar c) { return c.isLetter() || c==u'_'; }
bool isIdentChar(QChar c) { return c.isLetterOrNumber() || c==u'_'; }
bool isDigit(QChar c) { return c>=u'0' && c<=u'9'; }

// Same number rule as FeLexer (src/datafile.lex, lex.numbers).
int numberLength(QStringView t,int i)
{
    const int n=int(t.size());
    auto identAfter=[&](int j) { return j<n && isIdentChar(t[j]); };
    if(i+1<n && t[i]==u'0' && (t[i+1]==u'x' || t[i+1]==u'X')) {
        int j=i+2; while(j<n && (isDigit(t[j]) || (t[j].toLower()>=u'a' && t[j].toLower()<=u'f'))) ++j;
        if(j>i+2 && !identAfter(j)) return j-i;
    }
    int j=i; while(j<n && (t[j]==u'0' || t[j]==u'1')) ++j;
    if(j>i && j<n && (t[j]==u'b' || t[j]==u'B') && !identAfter(j+1)) return j+1-i;
    j=i; bool digits=false;
    while(j<n && isDigit(t[j])) { ++j; digits=true; }
    if(j<n && t[j]==u'.') { ++j; while(j<n && isDigit(t[j])) { ++j; digits=true; } }
    if(!digits) return 0;
    if(j<n && (t[j]==u'e' || t[j]==u'E' || t[j]==u'd' || t[j]==u'D')) {
        int k=j+1; if(k<n && (t[k]==u'+' || t[k]==u'-')) ++k;
        if(k<n && isDigit(t[k])) { while(k<n && isDigit(t[k])) ++k; j=k; }
    }
    return j-i;
}

struct Lexeme {
    enum Kind { Number, Ident, Op, End, Bad } kind=End;
    QString text; int begin=0, end=0;
};

// Whitespace, // and /* */ comments and a backslash line splice separate
// tokens (lex.comments, lex.lines); they stay in the source slices.
QVector<Lexeme> lex(QStringView s)
{
    QVector<Lexeme> out;
    const int n=int(s.size());
    int i=0;
    auto push=[&](Lexeme::Kind k,int b,int e) { out.append({k,s.mid(b,e-b).toString(),b,e}); };
    while(i<n) {
        const QChar c=s[i];
        if(c.isSpace()) { ++i; continue; }
        if(c==u'\\') {
            int j=i+1; if(j<n && s[j]==u'\r') ++j;
            if(j<n && s[j]==u'\n') { i=j+1; continue; }
            if(j>=n) { i=j; continue; }
            push(Lexeme::Bad,i,i+1); return out;
        }
        if(c==u'/' && i+1<n && s[i+1]==u'/') { while(i<n && s[i]!=u'\n') ++i; continue; }
        if(c==u'/' && i+1<n && s[i+1]==u'*') {
            const int close=int(s.indexOf(u"*/",i+2));
            if(close<0) { push(Lexeme::Bad,i,n); return out; }
            i=close+2; continue;
        }
        if(const int len=numberLength(s,i)) { push(Lexeme::Number,i,i+len); i+=len; continue; }
        if(isIdentStart(c)) {
            int j=i+1; while(j<n && isIdentChar(s[j])) ++j;
            push(Lexeme::Ident,i,j); i=j; continue;
        }
        // Longest operator first; assignments, ++/--, >> and :: are rejected.
        static const char *const bad[]={":::=","::=",":=",";=","+=","-=","*=","/=","++","--",">>"};
        static const char *const two[]={"**","==","!=","<=",">=","||","&&"};
        bool rejected=false;
        for(const char *b:bad) if(s.mid(i).startsWith(QLatin1String(b))) rejected=true;
        if(rejected) { push(Lexeme::Bad,i,i+1); return out; }
        bool matched=false;
        for(const char *t:two) if(s.mid(i).startsWith(QLatin1String(t))) { push(Lexeme::Op,i,i+2); i+=2; matched=true; break; }
        if(matched) continue;
        if(QStringView(u"+-*/%^<>=!?:(),").contains(c)) { push(Lexeme::Op,i,i+1); ++i; continue; }
        push(Lexeme::Bad,i,i+1); return out;
    }
    out.append({Lexeme::End,QString(),n,n});
    return out;
}

class Parser {
public:
    Parser(MathTree &tree,const QVector<Lexeme> &lexemes) : tree(tree), toks(lexemes) {}
    int parseAll()
    {
        if(toks.isEmpty() || toks.last().kind!=Lexeme::End) return -1;
        const int root=expr(kEquation);
        if(root<0 || peek().kind!=Lexeme::End) return -1;
        return root;
    }
private:
    MathTree &tree;
    const QVector<Lexeme> &toks;
    int pos=0;

    const Lexeme &peek() const { return toks[pos]; }
    QString peekLower() const { return peek().text.toLower(); }
    bool peekOp(QStringView op) const { return peek().kind==Lexeme::Op && peek().text==op; }

    int add(MathNode::Kind kind,const QString &text,QVector<int> children,int begin,int end)
    {
        MathNode node; node.kind=kind; node.text=text; node.children=std::move(children);
        node.begin=begin; node.end=end;
        tree.nodes.append(node);
        return int(tree.nodes.size())-1;
    }

    // The binary operator at the cursor, or empty when the token is not one.
    QString binaryOperator() const
    {
        const Lexeme &t=peek();
        if(t.kind==Lexeme::Op) {
            if(t.text==u"!" || t.text==u"(" || t.text==u")" || t.text==u"," || t.text==u":") return {};
            return t.text;
        }
        if(t.kind==Lexeme::Ident) {
            const QString lower=t.text.toLower();
            if(lower==u"and" || lower==u"or" || lower==u"idiv" || lower==u"imod") return lower;
        }
        return {};
    }

    // Precedence climbing: a %left operator parses its right side one level
    // up, a %right one at its own level, as yacc resolves the conflicts.
    int expr(int minPrec)
    {
        int lhs=prefix();
        while(lhs>=0) {
            const QString op=binaryOperator();
            if(op.isEmpty()) break;
            const int p=precedence(op);
            if(p==0 || p<minPrec) break;
            const QString spelling=peek().text;
            ++pos;
            if(op==u"?") {
                const int middle=expr(kEquation);
                if(middle<0 || !peekOp(u":")) return -1;
                ++pos;
                const int other=expr(kConditional);
                if(other<0) return -1;
                lhs=add(MathNode::Kind::Conditional,QStringLiteral("?"),{lhs,middle,other},
                        tree.nodes[lhs].begin,tree.nodes[other].end);
                continue;
            }
            const int rhs=expr(rightAssociative().contains(op)?p:p+1);
            if(rhs<0) return -1;
            lhs=add(isRelation(op)?MathNode::Kind::Relation:MathNode::Kind::Binary,spelling,{lhs,rhs},
                    tree.nodes[lhs].begin,tree.nodes[rhs].end);
        }
        return lhs;
    }

    int prefix()
    {
        const Lexeme t=peek();
        if(t.kind==Lexeme::Number) { ++pos; return add(MathNode::Kind::Number,t.text,{},t.begin,t.end); }
        if(t.kind==Lexeme::Op && (t.text==u"-" || t.text==u"+")) {
            ++pos;   // %nonassoc UMINUS_TOK UPLUS_TOK: the operand takes only '^'
            const int operand=expr(kUnaryMinus+1);
            if(operand<0) return -1;
            return add(MathNode::Kind::Unary,t.text,{operand},t.begin,tree.nodes[operand].end);
        }
        if((t.kind==Lexeme::Op && t.text==u"!") || (t.kind==Lexeme::Ident && t.text.toLower()==u"not")) {
            ++pos;   // %right NOT_TOK
            const int operand=expr(kNot);
            if(operand<0) return -1;
            return add(MathNode::Kind::Unary,t.text,{operand},t.begin,tree.nodes[operand].end);
        }
        if(t.kind==Lexeme::Op && t.text==u"(") {
            ++pos;
            const int inner=expr(kEquation);
            if(inner<0 || !peekOp(u")")) return -1;
            const int close=peek().end; ++pos;
            return add(MathNode::Kind::Group,QStringLiteral("("),{inner},t.begin,close);
        }
        if(t.kind==Lexeme::Ident) {
            const QString lower=t.text.toLower();
            if(isWordOperator(lower)) return -1;
            ++pos;
            if(!peekOp(u"(")) return add(MathNode::Kind::Name,t.text,{},t.begin,t.end);
            return call(t,lower);
        }
        return -1;
    }

    // mathfunc_keywords take one argument and mathfunc2_keywords two; any
    // other identifier before '(' is a user function unless it is a command
    // or datafile word (aggregates such as sum(facets,area) are not maths).
    int call(const Lexeme &name,const QString &lower)
    {
        const bool one=inTable(KeywordTable::MathFunction,lower);
        const bool two=inTable(KeywordTable::MathFunction2,lower);
        if(!one && !two && (inTable(KeywordTable::Command,lower) || inTable(KeywordTable::Datafile,lower)))
            return -1;
        ++pos;   // '('
        QVector<int> args;
        if(!peekOp(u")")) {
            for(;;) {
                const int arg=expr(kEquation);
                if(arg<0) return -1;
                args.append(arg);
                if(peekOp(u",")) { ++pos; continue; }
                break;
            }
        }
        if(!peekOp(u")")) return -1;
        if((one && !two && args.size()!=1) || (two && !one && args.size()!=2)) return -1;
        const int close=peek().end; ++pos;
        return add(MathNode::Kind::Call,name.text,args,name.begin,close);
    }
};

int binding(const MathNode &n)
{
    switch(n.kind) {
    case MathNode::Kind::Unary: return (n.text==u"-" || n.text==u"+") ? kUnaryMinus : kNot;
    case MathNode::Kind::Binary: case MathNode::Kind::Relation: return precedence(n.text);
    case MathNode::Kind::Conditional: return kConditional;
    default: return kAtom;
    }
}

// Whether child `slot` of `parent` must be parenthesised to keep its shape.
bool needsParens(const MathTree &t,int parent,int slot)
{
    const MathNode &p=t.nodes[parent];
    const MathNode &c=t.nodes[p.children[slot]];
    const int cp=binding(c);
    switch(p.kind) {
    case MathNode::Kind::Binary: case MathNode::Kind::Relation: {
        const int pp=precedence(p.text);
        const bool right=rightAssociative().contains(p.text.toLower());
        if(slot==0) return right ? cp<=pp : cp<pp;
        return right ? cp<pp : cp<=pp;
    }
    case MathNode::Kind::Unary:
        if(c.kind==MathNode::Kind::Unary) return true;   // "--" would lex as a decrement
        return cp<binding(p);
    case MathNode::Kind::Conditional:
        if(slot==0) return cp<=kConditional;
        if(slot==2) return cp<kConditional;
        return false;
    default: return false;
    }
}

QString canonical(const MathTree &t,int index)
{
    const MathNode &n=t.nodes[index];
    auto child=[&](int slot) {
        const QString s=t.printNode(n.children[slot]);
        return needsParens(t,index,slot) ? QStringLiteral("(")+s+QStringLiteral(")") : s;
    };
    switch(n.kind) {
    case MathNode::Kind::Number: case MathNode::Kind::Name: return n.text;
    case MathNode::Kind::Group: return QStringLiteral("(")+child(0)+QStringLiteral(")");
    case MathNode::Kind::Call: {
        QStringList args; for(int i=0;i<n.children.size();++i) args<<child(i);
        return n.text+QStringLiteral("(")+args.join(QStringLiteral(", "))+QStringLiteral(")");
    }
    case MathNode::Kind::Unary:
        return n.text+(n.text.at(0).isLetter()?QStringLiteral(" "):QString())+child(0);
    case MathNode::Kind::Binary: case MathNode::Kind::Relation:
        if(n.text==u"^" || n.text==u"**") return child(0)+n.text+child(1);
        return child(0)+QStringLiteral(" ")+n.text+QStringLiteral(" ")+child(1);
    case MathNode::Kind::Conditional:
        return child(0)+QStringLiteral(" ? ")+child(1)+QStringLiteral(" : ")+child(2);
    }
    return n.text;
}

QString latexName(const QString &name)
{
    if(name.toLower()==u"pi") return QStringLiteral("\\pi");
    if(name.size()==1) return name;
    QString escaped=name; escaped.replace(u'_',QStringLiteral("\\_"));
    return QStringLiteral("\\mathrm{")+escaped+QStringLiteral("}");
}

// The operand of a fraction, root or exponent is already delimited: drop one
// source group around it.
int ungroup(const MathTree &t,int index)
{
    return t.nodes[index].kind==MathNode::Kind::Group ? t.nodes[index].children[0] : index;
}

QString latexNode(const MathTree &t,int index)
{
    const MathNode &n=t.nodes[index];
    auto child=[&](int slot) {
        const QString s=latexNode(t,n.children[slot]);
        return needsParens(t,index,slot) ? QStringLiteral("\\left(")+s+QStringLiteral("\\right)") : s;
    };
    auto bare=[&](int slot) { return latexNode(t,ungroup(t,n.children[slot])); };
    const QString lower=n.text.toLower();
    switch(n.kind) {
    case MathNode::Kind::Number: return n.text;
    case MathNode::Kind::Name: return latexName(n.text);
    case MathNode::Kind::Group: return QStringLiteral("\\left(")+latexNode(t,n.children[0])+QStringLiteral("\\right)");
    case MathNode::Kind::Call: {
        if(lower==u"sqrt" && n.children.size()==1) return QStringLiteral("\\sqrt{")+bare(0)+QStringLiteral("}");
        if(lower==u"abs" && n.children.size()==1) return QStringLiteral("\\left|")+bare(0)+QStringLiteral("\\right|");
        static const QSet<QString> named{"sin","cos","tan","sinh","cosh","tanh","exp","log"};
        QStringList args; for(int i=0;i<n.children.size();++i) args<<latexNode(t,n.children[i]);
        QString escaped=n.text; escaped.replace(u'_',QStringLiteral("\\_"));
        const QString head=named.contains(lower) ? QStringLiteral("\\")+lower
                                                 : QStringLiteral("\\operatorname{")+escaped+QStringLiteral("}");
        return head+QStringLiteral("\\left(")+args.join(QStringLiteral(", "))+QStringLiteral("\\right)");
    }
    case MathNode::Kind::Unary:
        if(lower==u"not" || lower==u"!") return QStringLiteral("\\lnot ")+child(0);
        return n.text+child(0);
    case MathNode::Kind::Binary: case MathNode::Kind::Relation: {
        if(lower==u"/") return QStringLiteral("\\frac{")+bare(0)+QStringLiteral("}{")+bare(1)+QStringLiteral("}");
        if(lower==u"^" || lower==u"**") {
            const int base=n.children[0];
            const bool atomBase=binding(t.nodes[base])==kAtom && t.nodes[base].kind!=MathNode::Kind::Call;
            const QString b=latexNode(t,base);
            return (atomBase ? b : QStringLiteral("\\left(")+b+QStringLiteral("\\right)"))+
                   QStringLiteral("^{")+bare(1)+QStringLiteral("}");
        }
        static const QHash<QString,QString> ops{{"*"," \\cdot "},{"==","="},{"!=","\\ne "},{"<=","\\le "},
            {">=","\\ge "},{"and"," \\land "},{"&&"," \\land "},{"or"," \\lor "},{"||"," \\lor "},
            {"%"," \\bmod "},{"imod"," \\bmod "},{"idiv"," \\operatorname{idiv} "}};
        return child(0)+ops.value(lower,n.text)+child(1);
    }
    case MathNode::Kind::Conditional:
        return QStringLiteral("\\begin{cases}")+latexNode(t,n.children[1])+QStringLiteral(" & ")+
               latexNode(t,n.children[0])+QStringLiteral("\\\\ ")+latexNode(t,n.children[2])+
               QStringLiteral(" & \\text{otherwise}\\end{cases}");
    }
    return n.text;
}

}

int precedence(const QString &op)
{
    static const QHash<QString,int> table{
        {"=",kEquation},{"?",kConditional},{":",kConditional},{"or",3},{"||",3},{"and",4},{"&&",4},
        {"not",kNot},{"!",kNot},{"==",6},{"!=",6},{"<",6},{">",6},{"<=",6},{">=",6},
        {"+",7},{"-",7},{"%",8},{"imod",8},{"*",9},{"/",9},{"idiv",9},
        {"u-",kUnaryMinus},{"u+",kUnaryMinus},{"^",11},{"**",11}};
    return table.value(op.toLower(),0);
}

MathTree MathTree::parse(QStringView expression)
{
    MathTree tree;
    tree.source=expression.toString();
    const QVector<Lexeme> lexemes=lex(tree.source);
    for(const Lexeme &l:lexemes) if(l.kind==Lexeme::Bad) return tree;
    Parser parser(tree,lexemes);
    tree.root=parser.parseAll();
    if(tree.root<0) tree.nodes.clear();
    return tree;
}

QString MathTree::printNode(int index) const
{
    if(index<0 || index>=nodes.size()) return {};
    const MathNode &n=nodes[index];
    if(n.edited) return canonical(*this,index);
    // Splice: keep the source between children and reprint each child, so an
    // untouched node returns its exact bytes and an edited one appears in place.
    QString out; int at=n.begin;
    for(int slot=0;slot<n.children.size();++slot) {
        const MathNode &c=nodes[n.children[slot]];
        out+=QStringView(source).mid(at,c.begin-at);
        const QString text=printNode(n.children[slot]);
        // A sign printed right after a source sign would lex as ++ or --,
        // which src/datafile.lex reads as increment and decrement.
        const auto sign=[](QChar q) { return q==u'-' || q==u'+'; };
        // Only a child printed differently from its slice can form one; the
        // source itself lexed, so an untouched child keeps its bytes (IDE-8).
        const bool changed=c.edited || text!=QStringView(source).mid(c.begin,c.end-c.begin);
        const bool joins=changed && !out.isEmpty() && !text.isEmpty() && sign(out.back()) && sign(text.front());
        out+=((c.edited && needsParens(*this,index,slot)) || joins) ? QStringLiteral("(")+text+QStringLiteral(")") : text;
        at=c.end;
    }
    out+=QStringView(source).mid(at,n.end-at);
    return out;
}

QString MathTree::print() const
{
    if(!ok()) return source;
    const MathNode &r=nodes[root];
    return source.left(r.begin)+printNode(root)+source.mid(r.end);
}

QString MathTree::latex() const
{
    if(!ok()) return {};
    return latexNode(*this,root);
}

}
