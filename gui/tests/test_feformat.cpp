// Editor workspace Task 25: the formatter and its token guard (D-238, card F).
#include "unit.h"
#include "ide/feformat.h"
#include "ide/documentstate.h"

#include <QDir>
#include <QFile>

using namespace Ide;

namespace {
QByteArray readBytes(const QString &name)
{
    QFile f(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe/")+name);
    return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
FormatResult run(const QString &text,int from=-1,int to=-1,bool script=false)
{
    return format(text,FeIndex::build(text,script?"t.cmd":"t.fe",script,1),from,to);
}
QStringList linesOf(const QString &text) { return text.split(u'\n'); }
}

UNIT_SUITE(feformat)
{
    // Card F, before and after.
    const QString before="edges\n13 9 10 no_refine  fixed\n14 10 11    no_refine fixed\n15  11 12 no_refine   fixed\n16 12  9 no_refine fixed\n";
    const QString after="edges\n13   9 10  no_refine fixed\n14  10 11  no_refine fixed\n15  11 12  no_refine fixed\n16  12  9  no_refine fixed\n";
    const auto f=run(before);
    u.check(f.refusal.isEmpty() && f.changed && f.text==after,"card F: "+f.text);
    u.check(run(after).text==after && !run(after).changed,"formatting card F's result again changes nothing");

    // mound.fe through DocumentState: CRLF stays, the guard holds, twice equals once.
    const QByteArray bytes=readBytes("mound.fe");
    const DocumentState state=DocumentState::fromBytes(bytes,"mound.fe");
    const auto once=run(state.text());
    u.check(once.refusal.isEmpty() && once.changed,"mound.fe formats");
    u.check(run(once.text).text==once.text,"formatting mound.fe twice equals once");
    const QByteArray saved=state.toBytes(once.text);
    u.check(saved.count("\r\n")==bytes.count("\r\n") && saved.count('\n')==bytes.count('\n'),
            QString("CRLF is preserved through DocumentState (%1 CRLF)").arg(saved.count("\r\n")));
    const QStringList m=linesOf(once.text);
    u.check(m.value(18)==" 1   0.0  0.0 0.0  constraint 1  /* 4 vertices on plane */","vertex 1 lines up: '"+m.value(18)+"'");
    u.check(m.value(27)=="10   2.0 -1.0 0.0  fixed","vertex 10 lines up on the decimal points: '"+m.value(27)+"'");
    u.check(m.value(44)=="13   9 10  no_refine fixed  /* for table top */","edge 13 as in card F, comment kept: '"+m.value(44)+"'");
    u.check(m.value(50)=="1   1 10 -5  -9","face 1 references right-justified (face 7 lists 13, faces 2-4 list -10..-12): '"+m.value(50)+"'");
    u.check(m.value(11)=="    formula: x3 = 0" && m.value(13)=="    e1: -(WALLT*y)" && m.value(10).startsWith("constraint 1"),
            "constraint parts are indented 4, the block keyword stays at column 0");
    const QStringList original=linesOf(state.text());
    bool readSame=true; for(int i=60;i<original.size();++i) readSame=readSame && m.value(i)==original[i];
    u.check(readSame,"single-line procedures in read are left alone");
    u.check(m.value(9)==original[9],"a whitespace-only line is left alone");

    // A range changes only its lines, with the widths of the whole section.
    const auto range=run(state.text(),44,45);
    const QStringList r=linesOf(range.text);
    bool only=true;
    for(int i=0;i<original.size();++i) if(i!=44 && i!=45 && r.value(i)!=original[i]) only=false;
    u.check(only && r.value(44)==m.value(44) && r.value(45)==m.value(45),"a range format changes only lines 45-46");

    // Read and script bodies: 4 per { depth; a closing brace steps back.
    const QString proc="read\nfoo := {\nx := 1;\n  if x then {\nprint x;\n}\n  }\nbar := { g; }\n";
    const auto p=run(proc);
    u.check(p.text=="read\nfoo := {\n    x := 1;\n    if x then {\n        print x;\n    }\n}\nbar := { g; }\n","read bodies: "+p.text);
    const auto s=run("foo := {\n\tg 5;\n}\n",-1,-1,true);
    u.check(s.text=="foo := {\n    g 5;\n}\n","a .cmd body: "+s.text);

    // Lines that are never touched.
    const QString keep="vertices\n1 0 0  0 /* a\n2 0 0 0 */\n3   0  0 \\\n 1\nedges\n1 1 2 color \"x\"\n";
    const auto k=run(keep);
    u.check(linesOf(k.text).value(2)=="2 0 0 0 */" && linesOf(k.text).value(1)=="1 0 0  0 /* a","rows inside a block comment stay");
    u.check(linesOf(k.text).value(3)=="3   0  0 \\" && linesOf(k.text).value(4)==" 1","a spliced row and its continuation stay");
    u.check(linesOf(k.text).value(6)=="1 1 2 color \"x\"","a row with a string stays");
    const auto expr=run("vertices\n1 (1 + 2) 0 0\n22 1 0 0\n");
    u.check(linesOf(expr.text).value(1)=="1 (1 + 2) 0 0","a coordinate written with spaces leaves its row alone");

    // The guard.
    u.check(sameTokens("a  b // c","a b    // c",false),"spaces are not tokens");
    u.check(!sameTokens("a b","ab",false),"joining two words changes the tokens");
    u.check(!sameTokens("a // one","a // two",false),"a changed comment changes the tokens");
    u.check(!sameTokens("x := 1.0","x := 1.00",true),"a number keeps its spelling");

    // Every sample datafile passes the guard and is stable.
    QDir dir(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe"));
    int files=0;
    for(const auto &name:dir.entryList({"*.fe","*.cmd"},QDir::Files,QDir::Name)) {
        const bool script=name.endsWith(".cmd");
        const QString text=DocumentState::fromBytes(readBytes(name),name).text();
        const auto a=run(text,-1,-1,script);
        ++files;
        if(!a.refusal.isEmpty()) { u.check(false,name+": "+a.refusal); continue; }
        const auto b=run(a.text,-1,-1,script);
        if(b.text!=a.text) u.check(false,name+": formatting twice differs from once");
        // EVOLVER_FORMAT_OUT=<dir> writes the formatted bytes for a CLI comparison (Task 25 evidence).
        const QString outDir=qEnvironmentVariable("EVOLVER_FORMAT_OUT");
        if(!outDir.isEmpty()) {
            QFile o(outDir+u'/'+name);
            if(o.open(QIODevice::WriteOnly)) o.write(DocumentState::fromBytes(readBytes(name),name).toBytes(a.text));
        }
    }
    u.check(files>=80,QString("every fe/*.fe and fe/*.cmd was formatted (%1)").arg(files));
}
