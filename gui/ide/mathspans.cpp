// Editor math view Task 3: expression spans of header lines (D-242).
#include "ide/mathspans.h"
#include "ide/mathtree.h"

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

}

QVector<MathSpan> mathSpans(QStringView line,const LexedLine &lexed,const LineState &begin,int lineNumber)
{
    QVector<MathSpan> out;
    // Header region only; continued expressions stay raw in v1 (plan "Expression spans (v1)").
    if(begin.region!=Region::Header || lexed.end.region!=Region::Header || lexed.sectionLine) return out;
    if(begin.spliced || begin.parenDepth>0 || begin.inBlockComment) return out;
    if(lexed.end.parenDepth>0 || lexed.end.spliced) return out;

    const QVector<Token> &tk=lexed.tokens;
    int intro=-1; QString context;
    const int first=nextSolid(tk,-1);
    if(first>=0 && isWord(tk[first].kind) &&
       line.mid(tk[first].begin,tk[first].length).compare(u"parameter",Qt::CaseInsensitive)==0) {
        // `parameter name = expr` (src/datafile.lex PARAMETER_TOK).
        const int name=nextSolid(tk,first);
        const int eq=name>=0 && isWord(tk[name].kind) ? nextSolid(tk,name) : -1;
        if(!isIntroducer(line,tk,eq,false)) return out;
        intro=eq; context=QStringLiteral("parameter");
    } else {
        for(int i=0;i<tk.size() && intro<0;++i) {
            if(tk[i].kind==Tok::Comment) break;
            if(!isWord(tk[i].kind)) continue;
            const QString lower=line.mid(tk[i].begin,tk[i].length).toString().toLower();
            if(!isExpressionKeyword(lower)) continue;
            const int op=nextSolid(tk,i);
            if(isIntroducer(line,tk,op,true)) { intro=op; context=lower; }
        }
        if(intro<0) return out;
    }

    // From after the introducer to before a trailing comment or the line end.
    int b=tk[intro].begin+tk[intro].length;
    int e=int(line.size());
    for(int j=intro+1;j<tk.size();++j) {
        if(tk[j].kind!=Tok::Comment) continue;
        // Code after a /* */ comment would be cut off: keep the line raw.
        for(int k=j+1;k<tk.size();++k)
            if(tk[k].kind!=Tok::Space && tk[k].kind!=Tok::Comment) return out;
        e=tk[j].begin; break;
    }
    while(b<e && line[b].isSpace()) ++b;
    while(e>b && line[e-1].isSpace()) --e;
    if(b>=e) return out;

    const MathTree tree=MathTree::parse(line.mid(b,e-b));
    if(!tree.ok() || isBareNumber(tree)) return out;
    out.append({lineNumber,b,e,context});
    return out;
}

}
