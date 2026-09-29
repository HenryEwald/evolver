// 21x-targets gate: named attribute assignments (a quantity's target,
// modulus, tolerance or volconst, a method instance's modulus, a variable's
// pdelta or pscale) as typed Assignment blocks, the dock target picker,
// and real-engine replay.
//
//  1. a handwritten fixture (other spellings and spacing) imports as typed
//     blocks with no opaque region, keeps its bytes, and an edit rewrites
//     only the edited block;
//  2. the dock builds the same program from pickers; each Manual link
//     reaches its anchor; Undo and Redo keep the AuthorId;
//  3. Run in the active engine, the handwritten file and the generated file
//     in the CLI print the same attribute values, and the engine's published
//     quantity state agrees;
//  4. wrong owner/attribute pairs and operators are refused with the
//     engine's error, confirmed by the CLI;
//  5. the sample corpus has no source-only block of these forms, and the
//     canonical knotty read section sets the same moduli as the original.
#include "authoring/programdocument.h"
#include "authoring/programsource.h"
#include "engine.h"
#include "programs.h"
#include "shell.h"

#include <QComboBox>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>
#include <functional>

using namespace Authoring;

namespace {

// Lines that start with `21x-targets `, prompts removed.
QStringList targetLines(const QByteArray &bytes)
{
    QStringList lines;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        if(line.startsWith("21x-targets ")) lines<<line;
    }
    return lines;
}

void walkAll(const QVector<Statement> &list,const std::function<void(const Statement &)> &visit)
{
    for(const auto &s: list) {
        visit(s);
        walkAll(s.body,visit); walkAll(s.elseBody,visit); walkAll(s.init,visit); walkAll(s.step,visit);
    }
}

const QRegularExpression targetForm("\\b[A-Za-z_][A-Za-z0-9_]*\\s*\\.\\s*(target|modulus|tolerance|volconst|pdelta|"
                                    "pscale|scale)\\s*(:=|\\+=|-=|\\*=|/=)",QRegularExpression::CaseInsensitiveOption);

}

int verifyTargets(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
{
    Q_UNUSED(engineExecutable);
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition,int timeout=60000) {
        QElapsedTimer elapsed; elapsed.start();
        while(!condition() && elapsed.elapsed()<timeout) QTest::qWait(20);
        return condition();
    };
    auto click=[&](QPushButton *button) { QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(10); };
    const QDir root(active.workingDirectory().isEmpty()?QDir::currentPath():active.workingDirectory());
    auto evidence=[&](const QString &name) { return QDir(directory).absoluteFilePath(name); };
    auto readPath=[&](const QString &path) {
        QFile file(QDir::isAbsolutePath(path)?path:root.filePath(path));
        return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
    };
    auto writePath=[&](const QString &path,const QByteArray &bytes) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(bytes)==bytes.size();
    };
    QDir().mkpath(evidence("cli"));
    const auto evolverPath=QDir::toNativeSeparators(root.filePath("fe"))+";"+QDir::toNativeSeparators(root.filePath("doc"));
    auto cliOn=[&](const QString &name,const QString &datafile,const QStringList &commands) {
        QProcess process;
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("EVOLVERPATH",evolverPath);
        process.setProcessEnvironment(environment);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.setWorkingDirectory(root.absolutePath());
        process.setProgram(root.filePath("bin/evolver.exe"));
        process.setArguments({"-p1",datafile});
        process.start();
        process.write((commands.join('\n')+"\nq\nq\n").toUtf8());
        process.closeWriteChannel();
        if(!process.waitForFinished(180000)) { process.kill(); process.waitForFinished(5000); }
        const auto out=process.readAll();
        writePath(evidence("cli/"+name+".txt"),out+"\n[exit code "+QByteArray::number(process.exitCode())+"]\n");
        return out;
    };

    for(const auto &prior: {QStringLiteral("planning/gui/validation/21i-references/checks.txt"),
                            QStringLiteral("planning/gui/validation/21x-variables/checks.txt")})
        check(readPath(prior).contains("RESULT PASS"),"prerequisite gate records RESULT PASS: "+prior);
    check(wait([&] { return active.ready && active.haveState; }),"active real engine reaches a ready boundary");

    // The 21i measurement model with qvol a fixed quantity (it has a target)
    // and an optimizing parameter.
    auto modelText=readPath("planning/gui/validation/21i-references/q21i.fe");
    modelText.replace("\r\n","\n"); // Checkout may convert the committed LF fixture to CRLF.
    modelText.replace("// 21i measurement model","// 21x-targets measurement model, from the 21i model");
    modelText.replace("quantity qvol info_only","quantity qvol fixed=0.5");
    modelText.replace("parameter side21 = 3\n","parameter side21 = 3\noptimizing_parameter opt21 = 2 pdelta = 0.01 pscale = 1\n");
    const auto model=evidence("targets.fe");
    check(modelText.contains("fixed=0.5") && modelText.contains("opt21") && writePath(model,modelText),
          "measurement model saved (quantities qarea and qvol, method instance elen, variables side21 and opt21)");

    // ---- 1. handwritten import -------------------------------------------------------------------
    const QByteArray handwritten=
        "// 21x-targets handwritten reference: other spellings and spacing\n"
        "QVol.Target := 0.75\n"
        "QArea.Modulus := 3\n"
        "qarea . modulus *= 2\n"
        "qvol.TOLERANCE := 0.001\n"
        "qvol.volconst:=0.25\n"
        "ELEN.modulus  :=  4\n"
        "opt21.pdelta := 0.02\n"
        "opt21.scale := 5\n"
        "side21.pdelta := 0.3\n"
        "side21.PScale += 2\n"
        "printf \"21x-targets %g %g %g %g %g %g %g %g %g\\n\", qvol.target, qarea.modulus, qvol.tolerance, "
        "qvol.volconst, elen.modulus, opt21.pdelta, opt21.pscale, side21.pdelta, side21.pscale\n";
    writePath(evidence("handwritten.cmd"),handwritten);
    const auto imported=importProgramText(handwritten);
    int targets=0;
    QStringList typedForms;
    walkAll(imported.program.statements,[&](const Statement &s) {
        if(!s.attributeTarget()) return;
        ++targets; typedForms<<s.callee+"."+s.attribute+" "+s.assignOperator;
    });
    log<<"typed: "<<typedForms.join(" | ")<<'\n';
    check(imported.valid && imported.opaque.isEmpty() && targets==10 && imported.emission.source==handwritten,
          "the handwritten fixture imports as 10 typed attribute assignments with owner and attribute spelling "
          "kept, no opaque region, and the same bytes");

    // ---- 2. the model in the Author document and the active engine; dock gestures ---------------
    QString why;
    shell.confirmDiscard=[&](const QString &what) { log<<"consent asked: "<<what<<'\n'; return true; };
    const bool authored=shell.openAuthorModel(model,&why);
    const auto generation=active.stateGeneration;
    const bool opened=shell.openModel(model) &&
        wait([&] { return active.ready && !active.busy() && active.haveState && active.stateGeneration>generation &&
                          active.stateValues.value("model_present").toBool(); });
    check(authored && opened,"the measurement model opens in the Author document and loads in the active engine"+
          (why.isEmpty()?QString():" ("+why+")"));
    shell.setAuthorMode(true);
    auto *panel=shell.programPanel;
    panel->refresh();
    auto &editor=panel->editor;
    {
        const auto diagnostics=imported.program.validate(editor.modelParameters,editor.engineSymbols);
        QStringList problems;
        for(const auto &d: diagnostics) problems<<d.code+": "+d.message;
        check(!ProgramDocument::hasErrors(diagnostics) && problems.isEmpty(),
              "with the model's symbols the handwritten fixture validates with no diagnostic"+
              (problems.isEmpty()?QString():" ("+problems.join("; ")+")"));
    }
    // Edit one value: only that block's bytes change.
    {
        auto after=imported.program;
        Statement *edited=nullptr;
        for(auto &s: after.statements) if(s.attributeTarget() && s.callee=="ELEN") edited=&s;
        QString patchWhy;
        std::optional<ProgramPatch> patch;
        if(edited) { edited->expression="5"; patch=patchProgramText(handwritten,imported.program,after,&patchWhy); }
        auto expected=handwritten;
        expected.replace("ELEN.modulus  :=  4","ELEN.modulus  :=  5");
        log<<"patched: "<<(patch?QString::fromUtf8(patch->text).split('\n').value(6):patchWhy)<<'\n';
        check(patch && patch->text==expected && patch->changed.size()==1,
              "editing one value rewrites only that block's bytes; the other spellings and spacing stay");
    }

    struct Target { QString owner,attribute,op,value; };
    const QList<Target> built={
        {"qvol","target",":=","0.75"},{"qarea","modulus",":=","3"},{"qarea","modulus","*=","2"},
        {"qvol","tolerance",":=","0.001"},{"qvol","volconst",":=","0.25"},{"elen","modulus",":=","4"},
        {"opt21","pdelta",":=","0.02"},{"opt21","pscale",":=","5"},{"side21","pdelta",":=","0.3"},
        {"side21","pscale","+=","2"}};
    check(panel->assignTarget && panel->targetOwner && panel->targetAttribute && panel->variableManual,
          "Program dock has target, owner, attribute and Manual controls");
    click(panel->newProgram);
    panel->blockKind->setCurrentIndex(panel->blockKind->findData("assignment"));
    panel->assignTarget->setCurrentIndex(panel->assignTarget->findData("attribute"));
    QStringList owners;
    for(int i=0;i<panel->targetOwner->count();++i) owners<<panel->targetOwner->itemText(i);
    log<<"owner picker: "<<owners.join(" | ")<<'\n';
    auto pickOwner=[&](const QString &name) {
        for(int i=0;i<panel->targetOwner->count();++i)
            if(panel->targetOwner->itemData(i,Qt::UserRole+1).toString()==name) {
                panel->targetOwner->setCurrentIndex(i); return true;
            }
        return false;
    };
    auto manualReachesAnchor=[&] {
        const QUrl url(panel->variableManualUrl());
        QFile file(url.toLocalFile());
        return !url.fragment().isEmpty() && file.open(QIODevice::ReadOnly) &&
               file.readAll().contains(("name=\""+url.fragment()+"\"").toUtf8());
    };
    int made=0,manuals=0;
    QStringList manualLog;
    QVector<AuthorId> ids;
    for(const auto &t: built) {
        panel->blockKind->setCurrentIndex(panel->blockKind->findData("assignment"));
        panel->assignTarget->setCurrentIndex(panel->assignTarget->findData("attribute"));
        const bool owner=pickOwner(t.owner);
        panel->targetAttribute->setCurrentIndex(panel->targetAttribute->findText(t.attribute));
        panel->assignOperator->setCurrentText(t.op);
        panel->expression->setText(t.value);
        QString formWhy;
        const auto form=panel->formStatement(&formWhy);
        const bool manual=manualReachesAnchor();
        manuals+=manual;
        manualLog<<t.owner+"."+t.attribute+" -> "+panel->variableManualUrl().section('/',-1);
        if(owner && form && form->attributeTarget()) {
            click(panel->addBlock);
            const auto id=panel->selectedBlock();
            const auto *s=editor.program().find(id);
            if(s && s->attributeTarget() && s->callee==t.owner && s->attribute==t.attribute) { ++made; ids<<id; }
        } else log<<"not built "<<t.owner<<"."<<t.attribute<<": "<<formWhy<<'\n';
    }
    log<<"manual links: "<<manualLog.join(" | ")<<'\n';
    check(made==10,"10 attribute assignments built with the target picker (owner and attribute from lists, "
                   "operator and value fields), no raw Evolver syntax");
    check(manuals==10,"each built target's Manual link reaches its local doc anchor: 10/10");
    panel->blockKind->setCurrentIndex(panel->blockKind->findData("printf"));
    panel->format->setText("21x-targets %g %g %g %g %g %g %g %g %g\\n");
    panel->values->setPlainText("qvol.target\nqarea.modulus\nqvol.tolerance\nqvol.volconst\nelen.modulus\n"
                                "opt21.pdelta\nopt21.pscale\nside21.pdelta\nside21.pscale");
    click(panel->addBlock);
    const auto printId=panel->selectedBlock();
    const auto diagnostics=editor.program().validate(editor.modelParameters,editor.engineSymbols);
    QStringList problems;
    for(const auto &d: diagnostics) problems<<d.code+": "+d.message;
    check(editor.program().statements.size()==11 && !printId.isEmpty() && !ProgramDocument::hasErrors(diagnostics) &&
          panel->run->isEnabled(),
          "the dock program (10 assignments and a printf) validates"+
          (problems.isEmpty()?QString():" ("+problems.join("; ")+")"));
    if(!ids.isEmpty()) {
        const auto id=ids[5];
        click(panel->undo); click(panel->redo);
        const auto *s=editor.program().find(id);
        check(s && s->attributeTarget() && s->callee=="elen" && s->attribute=="modulus",
              "Undo and Redo keep a target block's AuthorId, owner and attribute");
        panel->selectBlock(id);
        panel->loadForm(*s);
        check(panel->assignTarget->currentData().toString()=="attribute" &&
              panel->targetOwner->currentData(Qt::UserRole+1).toString()=="elen" &&
              panel->targetAttribute->currentText()=="modulus",
              "selecting a target block loads its owner and attribute into the pickers");
    }
    const auto generated=editor.program().emitCommandFile().source;
    writePath(evidence("generated.cmd"),generated);
    const auto reread=importProgramText(generated);
    int rereadTargets=0;
    walkAll(reread.program.statements,[&](const Statement &s) { rereadTargets+=s.attributeTarget(); });
    check(reread.valid && reread.opaque.isEmpty() && rereadTargets==10,
          "the generated source imports back as 10 typed attribute assignments");

    // ---- 3. real engines --------------------------------------------------------------------------
    const auto runStart=active.stdoutBytes.size();
    const auto before=active.stateGeneration;
    click(panel->run);
    const bool ran=wait([&] { return active.busy() || (active.stdoutBytes.size()>runStart && active.ready); },10000) &&
                   wait([&] { return active.ready && !active.busy(); },180000);
    wait([&] { return active.stateGeneration>before; },10000);
    QTest::qWait(300);
    const auto guiLines=targetLines(active.stdoutBytes.mid(runStart));
    writePath(evidence("gui-run-stdout.txt"),active.stdoutBytes.mid(runStart));
    const auto cliGenerated=targetLines(cliOn("generated",model,{"read \""+evidence("generated.cmd")+"\""}));
    const auto cliHand=targetLines(cliOn("handwritten",model,{"read \""+evidence("handwritten.cmd")+"\""}));
    log<<"gui run:  "<<guiLines.join(" | ")<<"\ncli (gen):  "<<cliGenerated.join(" | ")
       <<"\ncli (hand): "<<cliHand.join(" | ")<<'\n';
    const QStringList expected={"21x-targets 0.75 6 0.001 0.25 4 0.02 5 0.3 3"};
    check(ran && guiLines==expected && cliGenerated==expected && cliHand==expected,
          "Run in the active engine and the generated and handwritten files in the CLI print the same attribute "
          "values: "+expected.first());
    QMap<QString,QJsonObject> state;
    for(const auto &q: active.stateValues.value("quantities").toArray())
        state.insert(q.toObject().value("name").toString(),q.toObject());
    const auto qvol=state.value("qvol"),qarea=state.value("qarea");
    auto real=[](const QJsonObject &o,const char *key) { return o.value(key).toString().toDouble(); };
    log<<"state: qvol target "<<real(qvol,"target")<<" tolerance "<<real(qvol,"tolerance")
       <<" volconst "<<real(qvol,"volconst")<<" | qarea modulus "<<real(qarea,"modulus")<<'\n';
    check(qFuzzyCompare(real(qvol,"target"),0.75) && qFuzzyCompare(real(qvol,"tolerance"),0.001) &&
          qFuzzyCompare(real(qvol,"volconst"),0.25) && qFuzzyCompare(real(qarea,"modulus"),6.0),
          "the active engine's published quantity state holds the assigned target, tolerance, volconst and modulus");

    // ---- 4. refusals ------------------------------------------------------------------------------
    struct Refusal { QString text,code; };
    const QList<Refusal> refusals={
        {"qarea.value := 1","3372"},{"qarea.pressure := 1","3372"},{"qarea.fixed := 1","3372"},
        {"qarea.modulus ::= 1","3372"},{"elen.target := 1","3379"},{"elen.volconst := 1","3379"},
        {"elen.modulus ::= 1","3379"},{"side21.modulus := 1","3380"},{"opt21.delta := 1","3380"},
        {"side21.pdelta ::= 1","3988"},{"nosuch.modulus := 1","2380"}};
    QStringList commands;
    for(int i=0;i<refusals.size();++i) commands<<QString("print \"@@%1\"").arg(i)<<refusals[i].text;
    commands<<"print \"@@end\"";
    const auto refusalOut=QString::fromUtf8(cliOn("refusals",model,commands)).replace("\r\n","\n");
    int agreed=0;
    for(int i=0;i<refusals.size();++i) {
        const auto &r=refusals[i];
        const int from=refusalOut.indexOf(QString("@@%1\n").arg(i));
        const int to=refusalOut.indexOf(i+1<refusals.size()?QString("@@%1\n").arg(i+1):QString("@@end"),from+1);
        const auto reply=from<0?QString():refusalOut.mid(from,(to<0?refusalOut.size():to)-from);
        const auto m=QRegularExpression("ERROR (\\d+)").match(reply);
        const auto engineCode=m.hasMatch()?m.captured(1):QString("ok");
        const auto one=importProgramText(r.text.toUtf8());
        QString author;
        if(one.valid && one.opaque.isEmpty() && !one.program.statements.isEmpty())
            for(const auto &d: one.program.validate(editor.modelParameters,editor.engineSymbols))
                if(d.message.contains("engine error "+r.code)) author=d.message;
        const bool ok=engineCode==r.code && !author.isEmpty();
        agreed+=ok;
        log<<"  "<<r.text<<": author \""<<author<<"\", engine "<<engineCode<<'\n';
    }
    check(agreed==refusals.size(),QString("the author refuses each wrong owner/attribute pair or operator with the "
          "engine's error and the CLI gives the same code: %1/%2").arg(agreed).arg(refusals.size()));
    {
        click(panel->newProgram);
        panel->blockKind->setCurrentIndex(panel->blockKind->findData("assignment"));
        panel->assignTarget->setCurrentIndex(panel->assignTarget->findData("attribute"));
        QStringList lists;
        bool listsOk=true;
        for(const auto &owner: {QStringLiteral("qarea"),QStringLiteral("elen"),QStringLiteral("side21")}) {
            pickOwner(owner);
            QStringList items;
            for(int i=0;i<panel->targetAttribute->count();++i) items<<panel->targetAttribute->itemText(i);
            lists<<owner+": "+items.join(",");
            listsOk&=items==ProgramDocument::attributeTargets(panel->targetOwnerKind()) && !items.isEmpty();
        }
        pickOwner("qarea");
        panel->targetAttribute->setCurrentIndex(panel->targetAttribute->findText("modulus"));
        panel->assignOperator->setCurrentText("::=");
        panel->expression->setText("1");
        QString formWhy;
        const bool refused=!panel->formStatement(&formWhy) && formWhy.contains("3372");
        log<<"attribute lists: "<<lists.join(" | ")<<"; ::= refusal: "<<formWhy<<'\n';
        check(listsOk && refused,"the attribute picker lists only what the owner's kind accepts, and the dock "
                                 "refuses ::= with the engine's error 3372");
    }

    // ---- 5. corpus and knotty -----------------------------------------------------------------------
    int files=0,typed=0,sourceOnly=0,knottyTyped=0,mylarTyped=0;
    QStringList remaining;
    QDirIterator it(root.filePath("fe"),{"*.fe","*.cmd"},QDir::Files);
    while(it.hasNext()) {
        const auto path=it.next();
        auto bytes=readPath(path);
        ProgramImportOptions options;
        if(path.endsWith(".fe")) {
            int line=1;
            const auto start=readSectionStart(bytes,&line);
            if(start<0) continue;
            bytes=bytes.mid(start); options.firstLine=line;
        }
        if(!targetForm.match(QString::fromUtf8(bytes)).hasMatch()) continue;
        ++files;
        const auto section=importProgramText(bytes,options);
        if(!section.valid) { ++sourceOnly; remaining<<QFileInfo(path).fileName()+": the import is not valid"; }
        int here=0;
        walkAll(section.program.statements,[&](const Statement &s) {
            here+=s.attributeTarget();
            if(s.kind==Statement::Kind::Opaque && targetForm.match(s.text).hasMatch()) {
                ++sourceOnly; remaining<<QFileInfo(path).fileName()+": "+s.text.simplified().left(160);
            }
        });
        typed+=here;
        if(path.endsWith("knotty.fe")) knottyTyped=here;
        if(path.endsWith("mylarcube.fe")) mylarTyped=here;
    }
    log<<"corpus: "<<files<<" files with the forms; typed "<<typed<<"; source-only "<<sourceOnly<<'\n';
    for(const auto &r: remaining) log<<"  source-only "<<r<<'\n';
    check(files>=2 && sourceOnly==0 && knottyTyped==18 && mylarTyped==3,
          QString("sample corpus: no source-only block holds a named attribute assignment; knotty.fe %1 and "
                  "mylarcube.fe %2 typed (%3 in %4 files)").arg(knottyTyped).arg(mylarTyped).arg(typed).arg(files));
    {
        const auto knotty=readPath("fe/knotty.fe");
        int line=1;
        const auto start=readSectionStart(knotty,&line);
        ProgramImportOptions options; options.firstLine=line;
        const auto section=importProgramText(knotty.mid(start),options);
        const auto canonical=knotty.left(start)+section.program.emitReadSection(line).source;
        writePath(evidence("knotty-canonical.fe"),canonical);
        const QStringList probe={
            "set_hooke",
            "printf \"21x-targets knot %g %g %g\\n\", hooke.modulus, hooke2.modulus, bending_energy.modulus",
            "set_bending",
            "printf \"21x-targets knot %g %g %g %g\\n\", bending_energy.modulus, conduct_energy.modulus, "
            "circle_energy.modulus, hooke.modulus",
            "set_hooke2",
            "printf \"21x-targets knot %g %g\\n\", hooke.modulus, hooke2.modulus",
            "set_circle",
            "printf \"21x-targets knot %g %g\\n\", bending_energy.modulus, circle_energy.modulus"};
        const auto original=targetLines(cliOn("knotty-original",root.filePath("fe/knotty.fe"),probe));
        const auto emitted=targetLines(cliOn("knotty-canonical",evidence("knotty-canonical.fe"),probe));
        log<<"knotty original:  "<<original.join(" | ")<<"\nknotty canonical: "<<emitted.join(" | ")<<'\n';
        check(section.valid && original.size()==4 && original==emitted &&
              original.first()=="21x-targets knot 1000 0 0" && original.last()=="21x-targets knot 0 1",
              "the canonical knotty read section (typed modulus assignments) sets the same moduli in the CLI as "
              "the original: "+original.join(" | "));
    }
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n'; log.flush();
    return passed?0:1;
}
