// Editor workspace (D-238): see feformat.h. The rules are mockup card F and
// Task 25: element rows line up per section (labels right-justified, vertex
// coordinates on their decimal points, references right-justified, then the
// attributes), declaration block parts are indented 4, and lines inside
// { } in read or a script are indented 4 per depth. A line inside a block
// comment, a continued or spliced line, a row holding a string and a row
// written as an expression with spaces are left as they are.
#include "ide/feformat.h"
#include "ide/felexer.h"
#include "ide/fekeywords.h"

#include <QStringList>

#include <algorithm>

namespace Ide {
namespace {

struct Line { QString text; bool cr=false; LineState begin; LexedLine lex; };
struct Field { int begin=0, end=0; QString text; Tok first=Tok::Space; bool number=false; };
struct Row {
    int line=-1; bool ok=false;
    QString label; QVector<Field> columns, attributes;
    int codeEnd=0, comment=-1;        // the comment's column, -1 if none
};

QVector<Line> lexAll(const QString &text,bool script)
{
    const QStringList raw=text.split(u'\n');
    QVector<Line> lines(raw.size());
    FeLexer lexer(script); LineState state=lexer.initialState();
    for(int i=0;i<raw.size();++i) {
        Line &l=lines[i]; l.text=raw[i];
        if(l.text.endsWith(u'\r')) { l.text.chop(1); l.cr=true; }
        l.begin=state; l.lex=lexer.lexLine(l.text,state); state=l.lex.end;
    }
    return lines;
}

bool isSignedInteger(const QString &s,bool sign)
{
    int i=0;
    if(sign && (s.startsWith(u'-') || s.startsWith(u'+'))) i=1;
    if(i>=s.size()) return false;
    for(;i<s.size();++i) if(s[i]<u'0' || s[i]>u'9') return false;
    return true;
}

bool balanced(const QString &s)
{
    int depth=0;
    for(QChar c:s) { if(c==u'(' || c==u'[') ++depth; else if(c==u')' || c==u']') { if(--depth<0) return false; } }
    return depth==0;
}

// One element row line split into its space-separated fields.
Row parseRow(const Line &l,int index,Region region,int dimension)
{
    Row row; row.line=index;
    if(!l.lex.rowStart || l.begin.inBlockComment || l.lex.end.inBlockComment || l.begin.spliced) return row;
    QVector<Field> fields;
    bool open=false;
    for(const auto &t:l.lex.tokens) {
        if(t.kind==Tok::String || t.kind==Tok::Continuation || t.kind==Tok::Invalid) return row;
        if(t.kind==Tok::Comment) { if(row.comment<0) row.comment=t.begin; open=false; continue; }
        if(t.kind==Tok::Space) { open=false; continue; }
        if(row.comment>=0) return row;                  // code after a comment
        // A number field is one Number, optionally after a sign ("-1.0").
        const bool sign=t.kind==Tok::Operator && (l.text[t.begin]==u'-' || l.text[t.begin]==u'+');
        if(!open) { fields.append({t.begin,t.begin+t.length,QString(),t.kind,t.kind==Tok::Number || sign}); open=true; }
        else {
            Field &f=fields.last();
            f.number=f.number && f.first==Tok::Operator && f.end-f.begin==1 && t.kind==Tok::Number;
            f.end=t.begin+t.length;
        }
        row.codeEnd=t.begin+t.length;
    }
    for(auto &f:fields) f.text=l.text.mid(f.begin,f.end-f.begin);
    if(fields.isEmpty()) return row;
    row.label=fields[0].text;
    int k=1;
    if(region==Region::Vertices) {
        while(k<fields.size() && row.columns.size()<dimension && fields[k].first!=Tok::Attribute &&
              !lookup(fields[k].text.toLower(),Context::VertexAttr)) {
            if(!balanced(fields[k].text)) return row;
            row.columns.append(fields[k++]);
        }
    } else {
        const bool sign=region!=Region::Edges;
        while(k<fields.size() && isSignedInteger(fields[k].text,sign) && (region!=Region::Edges || row.columns.size()<2))
            row.columns.append(fields[k++]);
    }
    for(;k<fields.size();++k) row.attributes.append(fields[k]);
    row.ok=true;
    return row;
}

// Integer digits and the rest from the decimal point (".5e-3"); a word or an
// expression is all integer part, so it lines up on its right end.
QPair<int,int> decimalParts(const Field &f)
{
    if(!f.number) return {int(f.text.size()),0};
    const int dot=f.text.indexOf(u'.');
    return dot<0?QPair<int,int>{int(f.text.size()),0}:QPair<int,int>{dot,int(f.text.size())-dot};
}

void formatSection(QVector<Line> &lines,QStringList &out,int from,int to,Region region,int dimension,int begin,int end)
{
    QVector<Row> rows;
    for(int i=begin;i<end;++i) {
        Row r=parseRow(lines[i],i,region,dimension);
        if(r.ok) rows.append(r);
    }
    if(rows.isEmpty()) return;
    int label=0, columns=0;
    for(const auto &r:rows) { label=qMax(label,int(r.label.size())); columns=qMax(columns,int(r.columns.size())); }
    QVector<int> intWidth(columns,0), fracWidth(columns,0);
    for(const auto &r:rows) for(int c=0;c<r.columns.size();++c) {
        const auto p=region==Region::Vertices?decimalParts(r.columns[c]):QPair<int,int>{int(r.columns[c].text.size()),0};
        intWidth[c]=qMax(intWidth[c],p.first); fracWidth[c]=qMax(fracWidth[c],p.second);
    }
    for(const auto &r:rows) {
        if(r.line<from || r.line>to) continue;
        QString s=QString(label-r.label.size(),u' ')+r.label;
        QStringList cols;
        for(int c=0;c<r.columns.size();++c) {
            const auto p=region==Region::Vertices?decimalParts(r.columns[c]):QPair<int,int>{int(r.columns[c].text.size()),0};
            cols<<QString(intWidth[c]-p.first,u' ')+r.columns[c].text+QString(fracWidth[c]-p.second,u' ');
        }
        if(!cols.isEmpty()) s+=QStringLiteral("  ")+cols.join(u' ');
        if(!r.attributes.isEmpty()) {
            QStringList words; for(const auto &a:r.attributes) words<<a.text;
            s+=QStringLiteral("  ")+words.join(u' ');
        }
        const QString &text=lines[r.line].text;
        if(r.comment>=0) {
            const int gap=qMax(2,r.comment-r.codeEnd);
            int keep=int(s.size()); while(keep>0 && s[keep-1]==u' ') --keep; s.truncate(keep);
            s+=QString(gap,u' ')+text.mid(r.comment);
        } else {
            int keep=int(s.size()); while(keep>0 && s[keep-1]==u' ') --keep; s.truncate(keep);
        }
        out[r.line]=s;
    }
}

int indentOf(const QString &s) { int i=0; while(i<s.size() && (s[i]==u' ' || s[i]==u'\t')) ++i; return i; }

QString reindent(const QString &text,int columns) { return QString(columns,u' ')+text.mid(indentOf(text)); }

bool isPartLine(const Line &l)
{
    QVector<Token> code;
    for(const auto &t:l.lex.tokens) if(t.kind!=Tok::Space && t.kind!=Tok::Comment) code.append(t);
    if(code.size()<2) return false;
    const bool word=code[0].kind==Tok::Identifier || code[0].kind==Tok::Keyword || code[0].kind==Tok::Attribute;
    if(!word || l.text.mid(code[1].begin,code[1].length)!=u":" || code[1].begin!=code[0].begin+code[0].length) return false;
    return code.size()<3 || l.text.mid(code[2].begin,code[2].length)!=u"=" || code[2].begin!=code[1].begin+1;
}

}

bool sameTokens(const QString &a,const QString &b,bool script)
{
    auto stream=[script](const QString &text) {
        QStringList out;
        for(const auto &l:lexAll(text,script))
            for(const auto &t:l.lex.tokens) if(t.kind!=Tok::Space)
                out<<QString::number(int(t.kind))+u':'+l.text.mid(t.begin,t.length);
        return out;
    };
    return stream(a)==stream(b);
}

FormatResult format(const QString &text,const FeIndex &ix,int fromLine,int toLine)
{
    FormatResult result; result.text=text;
    QVector<Line> lines=lexAll(text,ix.script);
    const int from=fromLine<0?0:fromLine, to=toLine<0?int(lines.size())-1:toLine;
    QStringList out; for(const auto &l:lines) out<<l.text;

    // Element sections.
    for(int i=0;i<lines.size();) {
        const Region r=lines[i].lex.sectionLine?lines[i].lex.end.region:lines[i].begin.region;
        if(!FeLexer::isElementRegion(r) || ix.script) { ++i; continue; }
        int j=i+1;
        while(j<lines.size() && !lines[j].lex.sectionLine && lines[j].begin.region==r) ++j;
        formatSection(lines,out,from,to,r,qMax(1,ix.shape.spaceDimension),i,j);
        i=j;
    }

    // Header declarations, then { } bodies in read and scripts.
    bool inBlock=false, afterOperator=false;
    for(int i=0;i<lines.size();++i) {
        const Line &l=lines[i];
        const Region region=l.begin.region;
        QVector<Token> code;
        for(const auto &t:l.lex.tokens) if(t.kind!=Tok::Space && t.kind!=Tok::Comment) code.append(t);
        const bool untouchable=l.begin.inBlockComment || l.begin.spliced || l.begin.parenDepth>0 ||
            std::any_of(l.lex.tokens.begin(),l.lex.tokens.end(),[](const Token &t) { return t.kind==Tok::Continuation; });
        const bool inRange=i>=from && i<=to;
        if(region==Region::Header && !l.lex.sectionLine && !ix.script) {
            const bool continued=afterOperator;
            if(!code.isEmpty()) {
                const Token &last=code.last();
                afterOperator=last.kind==Tok::Operator && l.text.mid(last.begin,last.length)!=u":";
            }
            if(code.isEmpty() || untouchable || continued) continue;
            const QString first=l.text.mid(code[0].begin,code[0].length).toLower();
            if(isPartLine(l)) { if(inBlock && inRange) out[i]=reindent(l.text,4); continue; }
            if(code[0].kind==Tok::Keyword || code[0].kind==Tok::Macro) {
                inBlock=first==u"constraint" || first==u"boundary" || first==u"quantity" || first==u"method_instance";
                if(inRange) out[i]=reindent(l.text,0);
            }
            continue;
        }
        if((region==Region::Read || region==Region::Script) && l.begin.braceDepth>0 && !untouchable && inRange) {
            if(l.text.trimmed().isEmpty()) continue;
            int depth=l.begin.braceDepth;
            for(const auto &t:code) { if(l.text.mid(t.begin,t.length)==u"}" && depth>0) --depth; else break; }
            out[i]=reindent(l.text,4*depth);
        }
    }

    QString formatted;
    for(int i=0;i<out.size();++i) { if(i) formatted+=u'\n'; formatted+=out[i]; if(lines[i].cr) formatted+=u'\r'; }
    if(!sameTokens(text,formatted,ix.script)) { result.refusal=QStringLiteral("format would change tokens"); return result; }
    result.text=formatted; result.changed=formatted!=text;
    return result;
}

}
