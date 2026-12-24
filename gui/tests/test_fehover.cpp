// Editor workspace Task 16: hover records (D-238, plan 5.5).
#include "unit.h"
#include "ide/fehover.h"

#include <QFile>
#include <QRegularExpression>

using namespace Ide;

namespace {
QString readFe(const QString &name)
{
    QFile f(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe/")+name);
    return f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readAll()):QString();
}
QString rowValue(const HoverRecord &h,const QString &label)
{
    for(const auto &r:h.rows) if(r.label==label) return r.value;
    return {};
}
bool hasRow(const HoverRecord &h,const QString &label)
{
    for(const auto &r:h.rows) if(r.label==label) return true;
    return false;
}
}

UNIT_SUITE(fehover)
{
    const QString mound=readFe("mound.fe");
    const auto ix=FeIndex::build(mound,"mound.fe",false,1);
    const auto manual=ManualIndex::load(QStringLiteral(EVOLVER_SOURCE_ROOT "/doc"));
    const QChar arrow(0x2192), minus(0x2212);

    // The main window's hover on -10 in face 2 (line 52).
    const auto h=hoverAt(ix,mound,51,13,&manual);
    u.check(h.valid && h.kind=="element" && h.title==QString("edge 10  2 %1 6").arg(arrow),"the title is edge 10  2 -> 6: "+h.title);
    u.check(h.subtitle.contains("line 42") && h.subtitle.contains("used reversed here"),"subtitle: "+h.subtitle);
    const QString inFace=QString(minus)+"10 runs vertex 6 "+arrow+" vertex 2 and closes the loop at vertex 2";
    u.check(rowValue(h,"In face 2")==inFace,"In face 2: "+rowValue(h,"In face 2"));
    u.check(rowValue(h,"Also used")==QString("face 1 as +10 (2 %1 6)").arg(arrow),"Also used: "+rowValue(h,"Also used"));
    u.check(rowValue(h,"Attributes")=="none","Attributes: none");
    u.check(!hasRow(h,"Session"),"no session row when the text is not in sync");
    u.check(h.footerActions.size()==3 && h.footerActions[0]=="Go to definition|F12","the footer lists the actions and keys");
    const auto synced=hoverAt(ix,mound,51,13,&manual,true,"engine edge 10 · length 1");
    u.check(rowValue(synced,"Session").startsWith("engine edge 10"),"a session row when in sync");

    // Macro WALLT: its expansion text only, never a value.
    const auto macro=hoverAt(ix,mound,13,7,&manual,true,"0.0");
    u.check(macro.kind=="macro" && macro.title=="WALLT" && macro.rows.size()==1 &&
            rowValue(macro,"Expands to")=="(-cos(angle*pi/180))","WALLT expands to (-cos(angle*pi/180)) with no value");

    // A broken loop says where it breaks.
    {   QString broken=mound; broken.replace("2   2 11 -6 -10","2   2 11 6 -10");
        const auto bx=FeIndex::build(broken,"mound.fe",false,2);
        const auto b=hoverAt(bx,broken,51,9,&manual);
        bool fails=false; for(const auto &r:b.rows) if(r.label=="In face 2" && r.state==-1) fails=true;
        u.check(b.title.startsWith("edge 6") && fails,"the hover on 6 says the loop breaks: "+rowValue(b,"In face 2")); }

    // Keywords: the manual excerpt and its anchor.
    const auto kw=hoverAt(ix,mound,64,40,&manual);   // "hessian" in gogo
    u.check(kw.kind=="keyword" && kw.title=="hessian" && kw.manualAnchor=="commands.htm#hessian" && !kw.rows.isEmpty() &&
            kw.rows[0].value.contains("Newton"),"hessian hovers with commands.htm#hessian: "+(kw.rows.isEmpty()?QString():kw.rows[0].value.left(60)));
    u.check(keywordAt(mound,false,64,40)=="hessian","keywordAt gives hessian for F1");
    // Card I: a method without a Hessian in the file is named.
    {   QString t=mound; t.replace("gravity_constant 0","quantity wet energy method facet_2form_sq_integral");
        const auto qx=FeIndex::build(t,"mound.fe",false,3);
        const auto w=hoverAt(qx,t,64,40,&manual);
        bool warned=false; for(const auto &r:w.rows) if(r.state==2 && r.value.contains("wet") && r.value.contains("no Hessian")) warned=true;
        u.check(warned,"hessian warns that quantity wet's method has no Hessian"); }
    // A constraint and a parameter.
    const auto c=hoverAt(ix,mound,18,29,&manual);   // "constraint 1" on vertex 1: the 1
    u.check(c.title=="constraint 1" && rowValue(c,"Formula")=="x3 = 0" && rowValue(c,"Used by")=="4 edge, 4 vertex",
            "constraint 1: "+rowValue(c,"Formula")+" / "+rowValue(c,"Used by"));
    const auto p=hoverAt(ix,mound,8,24,&manual);    // angle in #define WALLT
    u.check(p.title=="angle" && rowValue(p,"Declared")=="= 90" && !hasRow(p,"Session"),"angle: declared = 90");
    // FIX-021: every keyword of both lexer tables reaches a manual section with text, by hover and by F1.
    QFile lex(QStringLiteral(EVOLVER_SOURCE_ROOT "/src/lexyy.c"));
    const QString source=lex.open(QIODevice::ReadOnly)?QString::fromLatin1(lex.readAll()):QString();
    for(const bool script:{false,true}) {
        const QString name=script?"command_keywords[]":"datafile_keywords[]";
        const qsizetype from=source.indexOf(name), to=source.indexOf("};",from);
        QStringList words,missed;
        static const QRegularExpression entry(R"re(\{\s*"([^"]+)"\s*,)re");
        if(from>=0 && to>from)
            for(auto it=entry.globalMatch(source.mid(from,to-from));it.hasNext();) words<<it.next().captured(1).toLower();
        words.removeDuplicates();
        for(const auto &w:words) {
            const auto wx=FeIndex::build(w+'\n',script?"hover.cmd":"hover.fe",script,0);
            const auto wh=hoverAt(wx,w+'\n',0,1,&manual);
            bool text=false; for(const auto &r:wh.rows) text|=!r.value.trimmed().isEmpty();
            if(!manual.find(w) || !wh.valid || wh.manualAnchor.isEmpty() || !text) missed<<QString("%1 (%2 %3)").arg(w,wh.kind,wh.manualAnchor);
        }
        u.check(words.size()>100 && missed.isEmpty(),QString("%1: %2 keywords, without a manual topic: %3").arg(name).arg(words.size()).arg(missed.join(' ')));
    }
}
