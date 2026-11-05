// Editor workspace Task 23: local checks and quick fixes (D-238, plan 5.7).
#include "unit.h"
#include "ide/felint.h"
#include "authoring/methodcatalog.h"

#include <QDir>
#include <QFile>

using namespace Ide;

namespace {
QString readFe(const QString &name)
{
    QFile f(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe/")+name);
    return f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readAll()):QString();
}
QVector<LintIssue> lintOf(const QString &text,bool script=false)
{
    return lint(text,FeIndex::build(text,script?"t.cmd":"mound.fe",script,1));
}
QVector<LintIssue> withCode(const QVector<LintIssue> &all,const QString &code)
{
    QVector<LintIssue> out;
    for(const auto &i:all) if(i.code==code) out<<i;
    return out;
}
QString edited(QString text,const QString &from,const QString &to) { return text.replace(from,to); }
QString fixed(const QString &text,const LintIssue &issue,int fix)
{
    bool ok=false;
    const QString out=applyEdits(text,issue.fixes.value(fix).second,&ok);
    return ok?out:QString();
}
}

UNIT_SUITE(felint)
{
    const QString mound=readFe("mound.fe");
    const auto clean=lintOf(mound);
    for(const char *code:{"IDE-L01","IDE-L02","IDE-L03","IDE-L04","IDE-L05","IDE-L07","IDE-L09","IDE-L10","IDE-L11","IDE-L12"})
        u.check(withCode(clean,code).isEmpty(),QString("mound.fe has no %1").arg(code));

    // IDE-L01: the mockup's first Problems row, on the real line 46.
    const QString typo=edited(mound,"14 10 11 no_refine","14 10 11 no_refne");
    const auto l01=withCode(lintOf(typo),"IDE-L01");
    u.check(l01.size()==1 && l01[0].severity==LintWarning && l01[0].range.line==45 && l01[0].range.column==9,
            "no_refne is a warning at line 46, column 10, as in the engine (2110)");
    u.check(l01.value(0).message=="Unknown edge attribute no_refne. Closest datafile keyword: no_refine.",
            "the message follows the mockup: "+l01.value(0).message);
    u.check(!l01.isEmpty() && l01[0].fixes.value(0).first=="Replace with no_refine" && fixed(typo,l01[0],0)==mound,
            "Replace with no_refine restores the bytes");
    const QString header=edited(mound,"gravity_constant 0","gravity_constnt 0");
    const auto h01=withCode(lintOf(header),"IDE-L01");
    u.check(h01.size()==1 && h01[0].range.line==6 && h01[0].message.contains("gravity_constant"),
            "a misspelt header keyword is an error with its nearest spelling");
    u.check(withCode(lintOf(edited(mound,"no_refine  fixed  /*","WALLT  fixed  /*")),"IDE-L01").isEmpty(),
            "a defined macro in an element row is not unknown");

    // IDE-L02: undefined constraint, boundary and quantity references.
    const auto c02=withCode(lintOf(edited(mound,"4   0.0  1.0 0.0  constraint 1","4   0.0  1.0 0.0  constraint 9")),"IDE-L02");
    u.check(c02.size()==1 && c02[0].range.line==21 && c02[0].message=="Undefined constraint 9.","constraint 9 is undefined on line 22");
    const auto b02=withCode(lintOf(edited(mound,"4   0.0  1.0 0.0  constraint 1","4   0.0  1.0 0.0  boundary 2")),"IDE-L02");
    u.check(b02.size()==1 && b02[0].message=="Undefined boundary 2.","boundary 2 is undefined");
    const auto q02=withCode(lintOf(edited(mound,"5   5  6  7   8","5   5  6  7   8 quantity nosuch")),"IDE-L02");
    u.check(q02.size()==1 && q02[0].severity==LintWarning && q02[0].message=="Undefined quantity nosuch.","quantity nosuch is undefined");
    const QString vane=readFe("vanetank-zero-thickness.fe");
    u.check(withCode(lintOf(vane),"IDE-L02").isEmpty(),"named constraints (constraint tankout) resolve");
    const auto n02=withCode(lintOf(edited(vane,"1  0 0 HC+BB fixed constraints tankout","1  0 0 HC+BB fixed constraints tankou")),"IDE-L02");
    u.check(n02.size()==1 && n02[0].message=="Undefined constraint tankou.","a misspelt constraint name is undefined");

    // IDE-L03: an edge to a vertex that does not exist.
    const auto e03=withCode(lintOf(edited(mound,"12  4 8","12  4 99")),"IDE-L03");
    u.check(e03.size()==1 && e03[0].range.line==43 && e03[0].message=="Edge 12 uses vertex 99, which is not defined in this file.",
            "edge 12 to vertex 99: "+e03.value(0).message);
    const auto f03=withCode(lintOf(edited(mound,"5   5  6  7   8","5   5  6  7   -88")),"IDE-L03");
    u.check(f03.size()==1 && f03[0].message=="Face 5 uses edge 88, which is not defined in this file.","face 5 to edge -88");

    // IDE-L04: a duplicate label.
    const auto d04=withCode(lintOf(edited(mound,"7  13 14 15  16","5  13 14 15  16")),"IDE-L04");
    u.check(d04.size()==1 && d04[0].range.line==55 && d04[0].message=="Face 5 is defined twice; the first is on line 55.",
            "face 5 twice: "+d04.value(0).message);

    // IDE-L05: card D with its fix order.
    const QString broken=edited(mound,"2   2 11 -6 -10","2   2 11 6 -10");
    const auto d05=withCode(lintOf(broken),"IDE-L05");
    u.check(d05.size()==1 && d05[0].severity==LintError && d05[0].range.line==51,"face 2 breaks on line 52");
    u.check(d05.value(0).message.startsWith("Face 2 loop breaks at vertex 7. Edge 11 ends at vertex 7;"),"card D message: "+d05.value(0).message);
    u.check(d05.value(0).fixes.size()==2 && d05[0].fixes[0].first==QString("Change 6 to %1").arg(QChar(0x2212))+"6" &&
            d05[0].fixes[1].first=="Reverse the whole loop","card D's fix order: flip sign, then reverse the loop");
    u.check(!d05.isEmpty() && fixed(broken,d05[0],0)==mound,"flip sign restores the bytes");

    // IDE-L06: mound's body is open at the table top (info only); cube's closes.
    const auto o06=withCode(clean,"IDE-L06");
    u.check(o06.size()==1 && o06[0].severity==LintInfo,"mound's open body is info");
    u.check(withCode(lintOf(readFe("cube.fe")),"IDE-L06").isEmpty(),"cube's body closes");

    // IDE-L07: an edge no face uses.
    const auto u07=withCode(lintOf(edited(mound,"16 12  9 no_refine  fixed","16 12  9 no_refine  fixed\n17 1 3")),"IDE-L07");
    u.check(u07.size()==1 && u07[0].severity==LintInfo && u07[0].message=="Edge 17 is used by no face.","edge 17 is unused");

    // IDE-L08: the mockup's skipped face 6, with Renumber.
    const QString skipped=edited(mound,"7  13 14 15  16","8  13 14 15  16");
    const auto s08=withCode(lintOf(skipped),"IDE-L08");
    u.check(s08.size()==1 && s08[0].severity==LintInfo && s08[0].range.line==55 &&
            s08[0].message=="Face labels skip 6"+QString(QChar(0x2013))+"7. The engine renumbers faces on load unless it runs with -i.",
            "faces skip 6-7: "+s08.value(0).message);
    u.check(!s08.isEmpty() && s08[0].fixes.value(0).first.startsWith("Renumber faces"),"Renumber faces is offered");
    const auto again=lintOf(fixed(skipped,s08.value(0),0));
    u.check(withCode(again,"IDE-L08").isEmpty() && withCode(again,"IDE-L03").isEmpty(),"after Renumber no label is skipped");
    u.check(withCode(clean,"IDE-L08").size()==1 && withCode(clean,"IDE-L08")[0].message.startsWith("Face labels skip 6."),
            "mound itself skips face 6 (the mockup row)");

    // IDE-L09: an energy: block with a missing component.
    const auto b09=withCode(lintOf(edited(mound,"e3: 0 ","")),"IDE-L09");
    u.check(b09.size()==1 && b09[0].severity==LintWarning && b09[0].range.line==10 && b09[0].message.startsWith("constraint 1 is missing e3."),
            "constraint 1 misses e3: "+b09.value(0).message);

    // IDE-L10: hessian with a method that has no Hessian.
    const Authoring::MethodInfo *none=nullptr;
    for(const auto &m:Authoring::methodCatalog()) if(m.gradient && !m.hessian && m.element==u"vertex" && !m.scalarIntegrand() &&
                                                       !m.vectorIntegrand() && !m.formIntegrand()) { none=&m; break; }
    u.check(none!=nullptr,"the catalog has a vertex method without a Hessian");
    if(none) {
        const QString q=edited(mound,"gravity_constant 0","gravity_constant 0\nquantity qq energy method "+none->name+" global");
        const auto h10=withCode(lintOf(q),"IDE-L10");
        u.check(h10.size()==8 && h10[0].severity==LintWarning && h10[0].message.contains("qq ("+none->name+")"),
                QString("each hessian in read warns (%1)").arg(h10.size()));
        u.check(withCode(lintOf(edited(q,"hessian","r")),"IDE-L10").isEmpty(),"no hessian, no warning");
    }

    // IDE-L11: #define after read.
    const auto r11=withCode(lintOf(mound+"\n#define X 1\n"),"IDE-L11");
    u.check(r11.size()==1 && r11[0].severity==LintWarning,"#define after read is a warning, as in the engine (2853)");
    u.check(withCode(lintOf("#define X 1\n",true),"IDE-L11").isEmpty(),"a .cmd file is not checked for it");

    // IDE-L12: single-letter and keyword names.
    const auto n12=withCode(lintOf(edited(mound,"PARAMETER angle","PARAMETER k")),"IDE-L12");
    u.check(n12.size()==1 && n12[0].severity==LintWarning && n12[0].range.line==4,"parameter k warns");
    u.check(withCode(lintOf(edited(mound,"gogo :=","volume :=")),"IDE-L12").size()==1,"a procedure named volume warns");
    u.check(withCode(lintOf(vane),"IDE-L12").isEmpty(),"setting target_tolerance := 1e-7 is not a new name");
    u.check(withCode(lintOf(readFe("slidestr.fe")),"IDE-L09").isEmpty(),"a string model's content: needs c1 only");

    // Every sample datafile is accepted by the engine: no local error there.
    QDir dir(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe"));
    int files=0;
    for(const auto &name:dir.entryList({"*.fe"},QDir::Files,QDir::Name)) {
        const auto all=lintOf(readFe(name));
        ++files;
        for(const auto &i:all) if(i.severity==LintError)
            u.check(false,QString("%1:%2: %3 %4").arg(name).arg(i.range.line+1).arg(i.code,i.message));
    }
    u.check(files>=30,QString("every fe/*.fe was checked (%1)").arg(files));
}
