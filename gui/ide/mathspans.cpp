// Editor math view Task 3: expression spans of datafile lines (D-242, D-312).
#include "ide/mathspans.h"
#include "ide/mathtree.h"
#include "ide/fekeywords.h"

namespace Ide {

namespace {

bool isWord(Tok k)
{
    return k==Tok::Identifier || k==Tok::Keyword || k==Tok::Attribute || k==Tok::Command ||
           k==Tok::MathFunction;
}

// Keywords whose `:` (or `=`) introduces an expression; the families are
// those measured in planning/ide/validation/math-task-1/checks.txt.
bool isExpressionKeyword(const QString &lower)
{
    if(lower==u"formula" || lower==u"function" || lower==u"scalar_integrand" ||
       lower==u"form_integrand")
        return true;
    if(lower.size()==2) {
        const QChar f=lower[0], d=lower[1];
        return (f==u'x' || f==u'e' || f==u'c' || f==u'q') && d>=u'1' && d<=u'9';
    }
    return false;
}

// Index of the next token after i that is not a space, or -1.
int nextSolid(const QVector<Token> &tokens,int i)
{
    for(int j=i+1;j<tokens.size();++j) if(tokens[j].kind!=Tok::Space) return j;
    return -1;
}

// A single `:` or `=` operator token, not part of `:=`, `==` or `::`.
bool isIntroducer(QStringView line,const QVector<Token> &tokens,int i,bool colonAllowed)
{
    if(i<0 || tokens[i].kind!=Tok::Operator || tokens[i].length!=1) return false;
    const QChar c=line[tokens[i].begin];
    if(c!=u'=' && !(colonAllowed && c==u':')) return false;
    if(i+1<tokens.size() && tokens[i+1].kind==Tok::Operator &&
       tokens[i+1].begin==tokens[i].begin+1) {
        const QChar n=line[tokens[i+1].begin];
        if(n==u'=' || n==u':') return false;
    }
    return true;
}

bool isBareNumber(const MathTree &t)
{
    const MathNode &r=t.nodes[t.root];
    if(r.kind==MathNode::Kind::Number) return true;
    return r.kind==MathNode::Kind::Unary && r.children.size()==1 &&
           t.nodes[r.children[0]].kind==MathNode::Kind::Number;
}

// A number or a name, signed or not: there is nothing to typeset.
bool isBareValue(const MathTree &t)
{
    const MathNode &r=t.nodes[t.root];
    if(r.kind==MathNode::Kind::Name || isBareNumber(t)) return true;
    return r.kind==MathNode::Kind::Unary && t.nodes[r.children[0]].kind==MathNode::Kind::Name;
}

struct Scan {
    QStringView line;
    const QVector<Token> &tk;
    int lineNumber;
    QVector<MathSpan> out;

    QStringView text(int i) const { return line.mid(tk[i].begin,tk[i].length); }
    int end(int i) const { return tk[i].begin+tk[i].length; }
    bool op(int i,QChar c) const
    { return i>=0 && i<tk.size() && tk[i].kind==Tok::Operator && line[tk[i].begin]==c; }

    bool add(int b,int e,const QString &context,bool named)
    {
        while(b<e && line[b].isSpace()) ++b;
        while(e>b && line[e-1].isSpace()) --e;
        if(b>=e) return false;
        const MathTree tree=MathTree::parse(line.mid(b,e-b));
        if(!tree.ok()) return false;
        if(!(named?isBareNumber(tree):isBareValue(tree))) out.append({lineNumber,b,e,context});
        return true;
    }

    // Coordinates, parameters p1.., constants and the word operators are part
    // of an expression although the lexer calls them keywords.
    bool isOperand(int i) const
    {
        const Token &t=tk[i];
        if(t.kind==Tok::Number || t.kind==Tok::MathFunction || t.kind==Tok::Identifier || t.kind==Tok::Macro) return true;
        if(t.kind!=Tok::Keyword) return false;
        const QString w=text(i).toString().toLower();
        if(w.size()==1) return QStringView(u"xyzwe").contains(w[0]);
        if(w.size()==2 && (w[0]==u'x' || w[0]==u'p') && w[1]>=u'1' && w[1]<=u'9') return true;
        return inTable(KeywordTable::Constant,w);
    }
    bool isWordOperator(int i) const
    {
        const QString w=text(i).toString().toLower();
        return w==u"and" || w==u"or" || w==u"idiv" || w==u"imod";
    }

    // The values of tokens [from,to), separated as the datafile lexer does:
    // by juxtaposition, a comma, a colon, `=`, a keyword, or a sign with a
    // blank before it and none after it ("1 -2" is two values). A value next
    // to anything MathTree does not read (`[`, `.`, a string) stays raw.
    void values(int from,int to,const QString &context)
    {
        int b=-1, e=-1, depth=0, questions=0;
        bool operand=false, raw=false;
        auto finish=[&] {
            if(b>=0 && !raw) add(b,e,context,false);
            b=-1; depth=0; questions=0; operand=false; raw=false;
        };
        auto take=[&](int i) { if(b<0) b=tk[i].begin; e=end(i); };
        for(int i=from;i<to;++i) {
            const Token &t=tk[i];
            if(t.kind==Tok::Space) continue;
            if(t.kind==Tok::Comment) {
                // An expression cut by a comment stays raw on both sides.
                const int next=nextSolid(tk,i);
                const bool cut=b>=0 && (!operand || depth>0 ||
                    (next>=0 && next<to && tk[next].kind==Tok::Operator && !op(next,u',') && !op(next,u':') && !op(next,u';')));
                if(cut) raw=true; else finish();
                continue;
            }
            const QChar c=line[t.begin];
            if(t.kind==Tok::Bracket && (c==u'{' || c==u'}')) { finish(); continue; }
            if(t.kind==Tok::Bracket && (c==u')' || c==u']')) {
                if(b<0) continue;
                take(i); if(depth>0) --depth; else raw=true;
                operand=true; continue;
            }
            if(t.kind==Tok::Bracket) {
                // A call or an index touches its name; "a (b)" is two values.
                const bool touches=i>from && end(i-1)==t.begin && tk[i-1].kind!=Tok::Space;
                if(operand && depth==0 && !(touches && tk[i-1].kind!=Tok::Number)) finish();
                take(i); ++depth; if(c==u'[') raw=true;
                operand=false; continue;
            }
            if(t.kind==Tok::Operator) {
                if(c==u';') { finish(); continue; }
                if(depth==0 && c==u',') { finish(); continue; }
                if(c==u':' && questions==0) { if(depth==0) finish(); else raw=true; continue; }
                if(c==u':') --questions;
                if(c==u'?') ++questions;
                const QChar before=i>0 && end(i-1)==t.begin && tk[i-1].kind==Tok::Operator?line[tk[i-1].begin]:QChar();
                if(depth==0 && c==u'=' && !op(i+1,u'=') && !QStringView(u"=<>!").contains(before)) { finish(); continue; }
                if((c==u'-' || c==u'+') && operand && depth==0 && i>from && tk[i-1].kind==Tok::Space &&
                   i+1<to && tk[i+1].kind!=Tok::Space) finish();
                take(i); operand=false;
                if(!QStringView(u"+-*/%^<>=!?:&|,").contains(c)) { raw=true; operand=true; }
                continue;
            }
            if(isWord(t.kind) && isWordOperator(i) && operand) { take(i); operand=false; continue; }
            if(!isOperand(i)) {
                // A string or a stray character next to a value spoils it; a
                // keyword ends it.
                if(isWord(t.kind) || t.kind==Tok::SectionWord) {
                    if(depth>0) { take(i); raw=true; operand=true; } else finish();
                } else { take(i); raw=true; operand=true; }
                continue;
            }
            if(operand && depth==0) {
                const bool touches=end(i-1)==t.begin && tk[i-1].kind!=Tok::Space;
                if(!(raw && touches)) finish();
            }
            take(i); operand=true;
        }
        finish();
    }
};

}

QVector<MathSpan> mathSpans(QStringView line,const LexedLine &lexed,const LineState &begin,int lineNumber)
{
    const Region region=begin.region;
    // A .cmd script has no fields; continued expressions stay raw (plan
    // "Expression spans (v1)").
    if(region==Region::Script || lexed.end.region!=region || lexed.sectionLine) return {};
    if(begin.spliced || begin.parenDepth>0 || begin.inBlockComment) return {};
    if(lexed.end.parenDepth>0 || lexed.end.spliced || lexed.end.inBlockComment) return {};

    const QVector<Token> &tk=lexed.tokens;
    const int n=int(tk.size());
    Scan scan{line,tk,lineNumber,{}};
    const int first=nextSolid(tk,-1);
    if(first<0) return {};

    if(region==Region::Read) {
        // `name := expression`, up to `;`, `}` or the line end.
        for(int i=0;i<n;++i) {
            if(!scan.op(i,u':') || !scan.op(i+1,u'=')) continue;
            int name=i-1; while(name>=0 && tk[name].kind==Tok::Space) --name;
            if(name<0 || !isWord(tk[name].kind)) continue;
            int stop=i+2;
            bool commands=false;
            for(;stop<n;++stop) {
                if(tk[stop].kind==Tok::Comment || scan.op(stop,u';')) break;
                if(tk[stop].kind==Tok::Bracket && line[tk[stop].begin]==u'}') break;
                // `pi` is in the engine's command table too.
                commands|=tk[stop].kind==Tok::Command && !scan.isWordOperator(stop) &&
                          !inTable(KeywordTable::Constant,scan.text(stop).toString().toLower());
            }
            // Code after a /* */ comment would be cut off: keep it raw.
            if(stop<n && tk[stop].kind==Tok::Comment) {
                const int after=nextSolid(tk,stop);
                if(after>=0 && tk[after].kind!=Tok::Comment) continue;
            }
            if(!commands) scan.add(scan.end(i+1),stop<n?tk[stop].begin:int(line.size()),QStringLiteral("assignment"),false);
            i=stop;
        }
        return scan.out;
    }
    if(region!=Region::Header) {
        scan.values(lexed.rowStart?first+1:first,n,QStringLiteral("element"));
        return scan.out;
    }

    const QString lead=scan.text(first).toString().toLower();
    if(tk[first].kind==Tok::Macro) {
        // `#define NAME body` (src/datafile.lex: the rest of the line).
        const int name=nextSolid(tk,first);
        if(lead==u"#define" && name>=0) scan.values(name+1,n,QStringLiteral("define"));
        return scan.out;
    }

    // From after an introducer to before the next one, a trailing comment or
    // the line end: one expression when it reads as one, else its values.
    auto expression=[&](int intro,int stop,const QString &context) {
        int e=stop;
        for(int j=intro+1;j<stop;++j) {
            if(tk[j].kind!=Tok::Comment) continue;
            // Code after a /* */ comment would be cut off: keep the line raw.
            for(int k=j+1;k<stop;++k)
                if(tk[k].kind!=Tok::Space && tk[k].kind!=Tok::Comment) return;
            e=j; break;
        }
        if(!scan.add(scan.end(intro),e<n?tk[e].begin:int(line.size()),context,true))
            scan.values(intro+1,e,context);
    };
    if(lead==u"parameter" || lead==u"optimizing_parameter" || lead==u"optimising_parameter") {
        // `parameter name = expr` (src/datafile.lex PARAMETER_TOK).
        const int name=nextSolid(tk,first);
        const int eq=name>=0 && isWord(tk[name].kind) ? nextSolid(tk,name) : -1;
        if(isIntroducer(line,tk,eq,false)) expression(eq,n,QStringLiteral("parameter"));
        return scan.out;
    }
    struct Part { int word, intro; QString context; };
    QVector<Part> parts;
    int questions=0;
    for(int i=0;i<n;++i) {
        if(scan.op(i,u'?')) ++questions;
        if(scan.op(i,u':') && questions) --questions;
        if(!isWord(tk[i].kind) || questions) continue;
        const QString lower=scan.text(i).toString().toLower();
        if(!isExpressionKeyword(lower)) continue;
        const int colon=nextSolid(tk,i);
        // After the first one only `:` introduces: "formula: x3 = 0" is one.
        if(!isIntroducer(line,tk,colon,true) || (!parts.isEmpty() && !scan.op(colon,u':'))) continue;
        parts.append({i,colon,lower});
    }
    scan.values(first,parts.isEmpty()?n:parts[0].word,QStringLiteral("field"));
    for(int k=0;k<parts.size();++k)
        expression(parts[k].intro,k+1<parts.size()?parts[k+1].word:n,parts[k].context);
    return scan.out;
}

}
