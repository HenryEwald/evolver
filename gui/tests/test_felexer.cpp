// Editor workspace Task 4: the per-line datafile tokenizer (D-238, IDE-3a).
#include "unit.h"
#include "ide/felexer.h"

#include <QFile>
#include <QStringList>

using namespace Ide;

namespace {
QString kinds(const LexedLine &line,QStringView text)
{
    QStringList out;
    for(const auto &t:line.tokens) if(t.kind!=Tok::Space)
        out<<QString::number(int(t.kind))+":"+text.mid(t.begin,t.length).toString();
    return out.join(' ');
}
Tok kindOf(const LexedLine &line,QStringView text,const QString &word)
{
    for(const auto &t:line.tokens) if(text.mid(t.begin,t.length)==word) return t.kind;
    return Tok::Space;
}
QStringList moundLines()
{
    QFile f(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe/mound.fe"));
    if(!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll()).replace("\r\n","\n").split('\n');
}
}

UNIT_SUITE(felexer)
{
    FeLexer lexer; const LineState header=lexer.initialState();

    {   const QString t="x = 1 // note \"not a string\"";
        const auto l=lexer.lexLine(t,header);
        u.check(l.tokens.last().kind==Tok::Comment && t.mid(l.tokens.last().begin)==u"// note \"not a string\"",
                "// runs to end of line, also over quotes"); }
    {   const QString t="s := \"a // b\"";
        LineState read=header; read.region=Region::Read;
        const auto l=lexer.lexLine(t,read);
        u.check(kindOf(l,t,"\"a // b\"")==Tok::String,"// inside a string is not a comment"); }
    {   const QString a="foo /* open", b="still */ 3";
        const auto la=lexer.lexLine(a,header);
        u.check(la.end.inBlockComment,"/* without */ continues the block comment");
        const auto lb=lexer.lexLine(b,la.end);
        u.check(!lb.end.inBlockComment && lb.tokens.first().kind==Tok::Comment &&
                kindOf(lb,b,"3")==Tok::Number,"block comment ends at the first */"); }
    {   const QString t="print \"a\\\"b\" \"open";
        LineState read=header; read.region=Region::Read;
        const auto l=lexer.lexLine(t,read);
        u.check(kindOf(l,t,"\"a\\\"b\"")==Tok::String && l.tokens.last().kind==Tok::Invalid,
                "strings honour \\\" and an unterminated string is invalid to the end"); }
    {   const QString t="1 2.5 3e4 1.5D-3 .25 0x1F 101b 7e";
        const auto l=lexer.lexLine(t,header);
        u.check(kinds(l,t)=="2:1 2:2.5 2:3e4 2:1.5D-3 2:.25 2:0x1F 2:101b 2:7 5:e",
                "decimal, real, D exponent, hex and binary numbers: "+kinds(l,t)); }
    {   const QString t="FACES:";
        const auto l=lexer.lexLine(t,header);
        u.check(l.sectionLine && l.end.region==Region::Faces,"section words ignore case and a trailing colon"); }
    {   const QString t="gravity_constant 0";
        const auto l=lexer.lexLine(t,header);
        u.check(kindOf(l,t,"gravity_constant")==Tok::Keyword,"datafile keywords in the header"); }
    {   LineState edges=header; edges.region=Region::Edges;
        const QString t="13  9 10 NO_REFINE fixed color red";
        const auto l=lexer.lexLine(t,edges);
        u.check(l.rowStart && l.label==13 && kindOf(l,t,"NO_REFINE")==Tok::Attribute &&
                kindOf(l,t,"fixed")==Tok::Attribute && kindOf(l,t,"red")==Tok::Keyword,
                "element rows: label, attributes and colours"); }
    {   LineState vertices=header; vertices.region=Region::Vertices;
        const QString t="1   0.0  0.0 0.0  constraint 1  /* 4 vertices on plane */";
        const auto l=lexer.lexLine(t,vertices);
        u.check(kindOf(l,t,"constraint")==Tok::Attribute,"vertex rows: constraint is an attribute ("+kinds(l,t)+")"); }
    {   LineState edges=header; edges.region=Region::Edges;
        const QString t="   constraint 1";
        const auto l=lexer.lexLine(t,edges);
        u.check(!l.rowStart && l.label==-1,"a line without a leading integer continues the row above"); }
    {   LineState read=header; read.region=Region::Read;
        const QString t="gogo := { refine edges; g 5; hessian; sqrt(2) }";
        const auto l=lexer.lexLine(t,read);
        u.check(kindOf(l,t,"refine")==Tok::Command && kindOf(l,t,"hessian")==Tok::Command &&
                kindOf(l,t,"sqrt")==Tok::MathFunction && kindOf(l,t,"gogo")==Tok::Identifier &&
                l.end.braceDepth==0,"read section commands, functions and balanced braces"); }
    {   LineState read=header; read.region=Region::Read;
        const QString t="vertices";
        const auto l=lexer.lexLine(t,read);
        u.check(!l.sectionLine && l.end.region==Region::Read,"section words do not leave the read section"); }
    {   const QString t="#define WALLT  (-cos(angle*pi/180))";
        const auto l=lexer.lexLine(t,header);
        u.check(kindOf(l,t,"#define")==Tok::Macro && kindOf(l,t,"WALLT")==Tok::Macro &&
                kindOf(l,t,"cos")==Tok::MathFunction && l.end.parenDepth==0,"#define and its name are macros"); }
    {   LineState edges=header; edges.region=Region::Edges;
        const QString a="1 2 3 \\  // spliced", b="4 constraint 1";
        const auto la=lexer.lexLine(a,edges);
        u.check(la.end.spliced && kindOf(la,a,"\\")==Tok::Continuation,"a code backslash before // splices");
        const auto lb=lexer.lexLine(b,la.end);
        u.check(!lb.rowStart && !lb.end.spliced,"a spliced line does not start a row");
        const QString c="1 \\ 2";
        u.check(kindOf(lexer.lexLine(c,edges),c,"\\")==Tok::Invalid,"a backslash inside a line is invalid"); }
    {   const QString t="{ ( [ ) ] } }";
        LineState read=header; read.region=Region::Read;
        const auto l=lexer.lexLine(t,read);
        u.check(l.end.braceDepth==0 && l.end.parenDepth==0,"bracket depths never go below zero"); }
    {   FeLexer script(true);
        const auto l=script.lexLine(u"vertices",script.initialState());
        u.check(!l.sectionLine && l.end.region==Region::Script,".cmd files never change region"); }
    {   LineState s; s.region=Region::Bodies; s.inBlockComment=true; s.spliced=true; s.braceDepth=17; s.parenDepth=4095;
        u.check(LineState::unpack(s.pack())==s,"line state packs into 32 bits"); }

    const QStringList lines=moundLines();
    u.check(lines.size()>70,"fe/mound.fe is readable");
    QVector<LexedLine> first; LineState state=header;
    for(const auto &line:lines) { first.append(lexer.lexLine(line,state)); state=first.last().end; }
    auto sectionAt=[&](int lineNumber,Region region) {
        return lineNumber-1<first.size() && first[lineNumber-1].sectionLine &&
               first[lineNumber-1].end.region==region;
    };
    u.check(sectionAt(18,Region::Vertices) && sectionAt(32,Region::Edges) && sectionAt(50,Region::Faces) &&
            sectionAt(58,Region::Bodies) && sectionAt(61,Region::Read),
            "mound.fe sections start on lines 18, 32, 50, 58 and 61");
    u.check(first.size()>51 && first[51].rowStart && first[51].label==2,"mound.fe line 52 is face 2");
    int rows=0; for(const auto &l:first) if(l.rowStart) ++rows;
    u.check(rows==12+16+6+1,"mound.fe has 35 element rows ("+QString::number(rows)+")");
    bool same=true;
    for(int i=0;i<first.size();++i) {
        const LineState from=i?first[i-1].end:header;
        const auto again=lexer.lexLine(lines[i],LineState::unpack(from.pack()));
        same=same && again.end==first[i].end && again.tokens.size()==first[i].tokens.size();
    }
    u.check(same,"lexing from cached line states repeats the whole-file result");
}
