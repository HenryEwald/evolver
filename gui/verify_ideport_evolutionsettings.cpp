// 21o gate: evolution settings in datafiles.
//
// D-238 Task 34 (ide-port-evolution-settings): the Model settings dock became
// the same header lines typed in the Editor. Through the Editor, the active
// engine and the plain CLI (bin/evolver.exe -p1):
//   1. what the header lines autopop, autopop_quartic, autochop,
//      area_normalization, effective_area, jiggle, runge_kutta, diffusion,
//      scale [fixed] (and conj_grad) do is measured live on the CLI (the
//      toggles, lengths, coefficient and scale printed back, the header lines
//      dump writes), and the author document accepts exactly what the reader
//      takes and holds the state it reads; each accepted probe's canonical
//      emission reports the same;
//   2. fe/100grain.fe imports with no source-only region of the row, holds
//      its four settings typed, and its canonical emission reports the same
//      toggle states and scale and evolves identically in the CLI; Apply
//      loads it into the active engine, whose state snapshot reports the same
//      scale mode, scale and area normalization;
//   3. the same four settings typed back in the Editor on the file without
//      them report and evolve the same, text edits are byte patches undone
//      exactly, and every other setting (quartic autopop, effective area,
//      jiggle, Runge-Kutta, diffusion with an expression) typed in the
//      Editor gives its handwritten file, which reports the same;
//   4. the manual links, the author JSON and the sample corpus.
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/manualindex.h"
#include "shell.h"

#include <QCheckBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

#include <cmath>

using namespace Authoring;

namespace {

// A unit cube of area 6 (soapfilm).
const char *cubeBody=
    "vertices\n"
    "1  0.0 0.0 0.0\n2  1.0 0.0 0.0\n3  1.0 1.0 0.0\n4  0.0 1.0 0.0\n"
    "5  0.0 0.0 1.0\n6  1.0 0.0 1.0\n7  1.0 1.0 1.0\n8  0.0 1.0 1.0\n"
    "edges\n"
    "1   1 2\n2   2 3\n3   3 4\n4   4 1\n5   5 6\n6   6 7\n7   7 8\n8   8 5\n"
    "9   1 5\n10  2 6\n11  3 7\n12  4 8\n"
    "faces\n"
    "1   1 10 -5  -9\n2   2 11 -6 -10\n3   3 12 -7 -11\n4   4  9 -8 -12\n5   5  6  7   8\n6  -4 -3 -2  -1\n"
    "bodies\n"
    "1   1 2 3 4 5 6 volume 1\n";

struct Probe {
    QString name;
    QString header;            // header lines before the cube
    bool accept=false;         // the author document takes it
    bool loads=false;          // the engine loads it
    QStringList output;        // substrings of the CLI output
    QString refusal;           // substring of the author's first refusal
    QString note;
};

// The values the engine reports, one printf each.
const QStringList readNames={"scale","autopop","autopop_quartic","autochop","autochop_length","area_normalization",
                             "effective_area","runge_kutta","diffusion","diffusion_coeff"};

QStringList readScript()
{
    QStringList script;
    for(const auto &name: readNames) script<<QString("printf \"21o %1 %.17g\\n\", %1").arg(name);
    script<<"printf \"21o energy %.17g\\n\", total_energy";
    return script;
}

// Lines `21o <label> <value>`, prompts removed.
QMap<QString,QString> marked(const QByteArray &bytes)
{
    QMap<QString,QString> values;
    static const QRegularExpression mark(
        "21o (\\w+) ([-+]?(?:[0-9]+\\.?[0-9]*|\\.[0-9]+)(?:[eE][-+]?[0-9]+)?|-?nan|-?inf)");
    for(auto it=mark.globalMatch(QString::fromUtf8(bytes));it.hasNext();) {
        const auto m=it.next();
        values.insert(m.captured(1),m.captured(2));
    }
    return values;
}

// The evolution lines a dump writes in its header (before `vertices`),
// upper-cased words with the values dump prints.
QStringList dumpedEvolution(const QByteArray &dump)
{
    static const QRegularExpression line("^(AUTOPOP|AUTOPOP_QUARTIC|AUTOCHOP|AREA_NORMALIZATION|EFFECTIVE_AREA|JIGGLE|"
                                         "RUNGE_KUTTA|DIFFUSION|SCALE)\\b.*$");
    QStringList found;
    for(const auto &raw: QString::fromUtf8(dump).split('\n')) {
        const auto text=raw.trimmed();
        if(text.compare("vertices",Qt::CaseInsensitive)==0) break;
        if(line.match(text).hasMatch()) found<<text.simplified();
    }
    return found;
}

}

int verifyIdePortEvolutionSettings(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    auto readPath=[&](const QString &path) {
        QFile file(QDir::isAbsolutePath(path)?path:root.filePath(path));
        return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
    };
    auto writePath=[&](const QString &path,const QByteArray &bytes) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(bytes)==bytes.size();
    };
    auto evidence=[&](const QString &name) { return QDir(directory).absoluteFilePath(name); };
    for(const auto &sub: {"cli","probes","dumps"}) {
        QDir(evidence(sub)).removeRecursively();
        QDir().mkpath(evidence(sub));
    }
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
    auto enginePath=[](const QString &path) { return QDir::fromNativeSeparators(path); };
    // The CLI's report of a file: printed values plus the dumped header lines.
    struct Report { QMap<QString,QString> values; QStringList dumped; QByteArray out; };
    auto reportOf=[&](const QString &name,const QString &path,const QStringList &after={}) {
        Report r;
        const auto dumpPath=evidence("dumps/"+name+".dmp");
        QFile::remove(dumpPath);
        r.out=cliOn(name,path,readScript()+QStringList{"dump \""+enginePath(dumpPath)+"\""}+after);
        r.values=marked(r.out);
        r.dumped=dumpedEvolution(readPath(dumpPath));
        return r;
    };
    static const QString row="data.evolution_settings";
    auto rowRegions=[&](const SourceDocument &imported,const QByteArray &bytes) {
        QStringList found;
        for(const auto &r: imported.opaqueRegions()) if(r.coverageId==row)
            found<<QString::fromUtf8(bytes.mid(r.source.byteBegin,r.source.byteEnd-r.source.byteBegin)).simplified();
        return found;
    };
    // What the author document says the engine will report after loading.
    auto expected=[&](const ModelDocument &m) {
        const auto &e=m.settings.evolution;
        auto number=[&](const QString &text,double fallback) {
            if(text.isEmpty()) return fallback;
            const auto v=m.advisoryValue(text);
            return v?*v:std::nan("");
        };
        QMap<QString,double> v;
        v["scale"]=number(e.scale,0.1);
        v["autopop"]=e.autopop; v["autopop_quartic"]=e.autopopQuartic;
        v["autochop"]=!e.autochop.isEmpty(); v["autochop_length"]=number(e.autochop,0);
        v["area_normalization"]=e.areaNormalization; v["effective_area"]=e.effectiveArea;
        v["runge_kutta"]=e.rungeKutta; v["diffusion"]=!e.diffusion.isEmpty();
        v["diffusion_coeff"]=number(e.diffusion,0);
        return v;
    };
    // The engine's report agrees with the author document: every value, the
    // JIGGLE line and a FIXED scale line in the dump.
    auto agrees=[&](const ModelDocument &m,const Report &r,QString *why) {
        const auto want=expected(m);
        QStringList differ;
        for(auto it=want.cbegin();it!=want.cend();++it) {
            bool ok=false;
            const double got=r.values.value(it.key()).toDouble(&ok);
            if(!ok || got!=it.value()) differ<<it.key()+" "+r.values.value(it.key())+" (author "+
                                               QString::number(it.value(),'g',17)+")";
        }
        const bool jiggle=r.dumped.contains("JIGGLE");
        bool fixed=false;
        for(const auto &line: r.dumped) fixed|=line.startsWith("SCALE") && line.endsWith("FIXED");
        if(jiggle!=m.settings.evolution.jiggle) differ<<"jiggle";
        if(fixed!=m.settings.evolution.scaleFixed) differ<<"fixed";
        if(why) *why=differ.join(", ");
        return differ.isEmpty();
    };

    // ---- 0. prerequisite and the active simulation ------------------------------------------
    check(readPath("planning/gui/validation/21n-tolerances/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21n gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    // ---- 1. the reader's rules, measured live, against the author document --------------------
    const QVector<Probe> probes={
        {"base","",true,true,{},{},"the engine defaults: scale 0.1 optimizing, every toggle off"},
        {"autopop","autopop\n",true,true,{"Number of vertices popped"},{},"pops once while loading"},
        {"autopop_colon","autopop:\n",true,true,{},{},"a colon is read"},
        {"autopop_quartic","autopop_quartic\n",true,true,{},{},""},
        {"autochop","autochop 0.015\n",true,true,{},{},""},
        {"autochop_colon","AUTOCHOP: 0.02\n",true,true,{},{},"any case, the colon"},
        {"autochop_expression","parameter pp = 2\nautochop pp/100\n",true,true,{},{},"a constant expression"},
        {"autochop_zero","autochop 0\n",true,true,{},{},"taken (a warning in the author)"},
        {"autochop_missing","autochop\n",false,true,{"1080"},"1080","the engine uses length 1"},
        {"autochop_equals","autochop = 0.2\n",false,false,{"1080","1106"},"1080",""},
        {"autochop_twice","autochop 0.2\nautochop 0.3\n",false,true,{},"appears twice","the engine keeps 0.3"},
        {"area_normalization","area_normalization\n",true,true,{},{},""},
        {"area_normalization_upper","AREA_NORMALIZATION\n",true,true,{},{},"the spelling dump writes"},
        {"effective_area","effective_area\n",true,true,{},{},""},
        {"jiggle","jiggle\n",true,true,{},{},"read back from the dump's JIGGLE line"},
        {"runge_kutta","runge_kutta\n",true,true,{},{},"taken (a warning in the author: optimizing scale)"},
        {"diffusion","diffusion 0.3\n",true,true,{},{},""},
        {"diffusion_colon","DIFFUSION: 0.3\n",true,true,{},{},"the spelling dump writes"},
        {"diffusion_expression","parameter pp = 2\ndiffusion pp/10\n",true,true,{},{},""},
        {"diffusion_zero","diffusion 0\n",true,true,{},{},"diffusion on with coefficient 0 (a warning in the author)"},
        {"diffusion_negative","diffusion -0.3\n",true,true,{},{},"taken as written"},
        {"diffusion_missing","diffusion\n",false,true,{"1079"},"1079","diffusion on with coefficient 0"},
        {"scale","scale 0.05\n",true,true,{},{},"the starting scale, still optimizing"},
        {"scale_fixed","scale 5e-6 fixed\n",true,true,{},{},""},
        {"scale_colon","SCALE: 5e-06     FIXED\n",true,true,{},{},"the spelling dump writes"},
        {"scale_case","Scale 0.2 Fixed\n",true,true,{},{},"any case"},
        {"scale_expression","parameter pp = 2\nautopop\nscale pp/100 fixed\n",true,true,{},{},
         "an expression, a line between it and the parameter"},
        {"scale_above","scale 0.05\nparameter pp = 2\n",true,true,{},{},"above the parameters"},
        {"scale_negative","scale -0.1\n",true,true,{},{},"taken as the starting value"},
        {"scale_missing","scale\n",false,true,{"1103"},"1103",""},
        {"scale_fixed_only","scale fixed\n",false,false,{"1103","1106"},"1103",""},
        {"scale_twice","scale 0.2 fixed\nscale 0.3\n",false,true,{},"appears twice","0.3, still fixed"},
        {"scale_fixed_line","scale 0.2\nfixed\n",false,true,{},"fixed on the line after scale",
         "the engine reads the next line's fixed"},
        {"scale_after_parameter","parameter pp = 2\nscale 0.05\n",false,false,{"1106"},"pscale",
         "the parameter reads scale as its pscale"},
        {"scale_after_parameter_equals","parameter pp = 2\nscale = 0.05\n",false,true,{},"pscale",
         "loads with pp.pscale 0.05 and the scale 0.1"},
        {"flag_value","autopop on\n",false,false,{"1106"},"takes no value",""},
        {"two_settings","autopop area_normalization\n",false,true,{},"takes no value","the engine reads both"},
        {"conj_grad","conj_grad\n",false,false,{"1106"},"conj_grad is no datafile header keyword",""},
    };
    int agree=0,emitted=0,emittedSame=0;
    QStringList table,differ,emitDiffer;
    for(const auto &p: probes) {
        const auto text=p.header+QString::fromLatin1(cubeBody);
        const auto path=evidence("probes/"+p.name+".fe");
        writePath(path,text.toUtf8());
        const auto engine=reportOf("probe-"+p.name,path);
        const auto outText=QString::fromUtf8(engine.out);
        const bool loaded=engine.values.value("energy")=="6";
        bool engineOk=loaded==p.loads;
        for(const auto &s: p.output) engineOk&=outText.contains(s);
        const auto imported=SourceDocument::importRoot(text.toUtf8(),path);
        QStringList errors;
        for(const auto &x: imported.diagnostics()) errors<<x.message;
        for(const auto &x: imported.document().validate()) if(x.severity==Diagnostic::Error) errors<<x.message;
        const bool opaque=!rowRegions(imported,text.toUtf8()).isEmpty();
        const bool accepted=imported.currentTextValid() && errors.isEmpty() && imported.opaqueRegions().isEmpty();
        const bool refusalOk=p.accept || errors.join(" | ").contains(p.refusal);
        QString why;
        const bool same=!accepted || !loaded || agrees(imported.document(),engine,&why);
        const bool ok=engineOk && accepted==p.accept && refusalOk && same && !opaque;
        QString emitNote;
        if(accepted) {
            ++emitted;
            const auto canonical=imported.document().emitCanonical().source;
            const auto emittedPath=evidence("probes/"+p.name+"-canonical.fe");
            writePath(emittedPath,canonical);
            const auto again=reportOf("probe-"+p.name+"-canonical",emittedPath);
            const bool reported=again.values==engine.values && again.dumped==engine.dumped && !engine.values.isEmpty();
            emittedSame+=reported;
            if(!reported) emitDiffer<<p.name;
            emitNote=reported?"canonical emission reports the same":"canonical emission DIFFERS";
        }
        agree+=ok;
        if(!ok) differ<<p.name+(why.isEmpty()?QString():" ("+why+")");
        QStringList read;
        for(const auto &name: readNames) read<<name+"="+engine.values.value(name);
        QStringList warnings;
        for(const auto &x: imported.document().validate()) if(x.severity==Diagnostic::Warning) warnings<<x.message;
        table<<p.name+"\tauthor "+(accepted?"accepts":"refuses")+"\tengine "+(engineOk?"as measured":"DIFFERENT")+
               "\t"+(loaded?"loads":"not loaded")+"\t"+(loaded?read.join(" "):QString())+"\tdump ["+
               engine.dumped.join("; ")+"]\t"+p.note+"\t"+emitNote+"\t"+
               (errors.isEmpty()?warnings.join(" | ").left(240):errors.first().left(240));
    }
    writePath(evidence("probes.txt"),("probe\tauthor\tengine\tload\tvalues read\tdumped header lines\tnote\temission\t"
                                      "refusal or author warning\n"+table.join('\n')+"\n").toUtf8());
    check(agree==probes.size(),
          QString("the author document accepts exactly the evolution header lines the datafile reader takes, refuses "
                  "the rest with the engine's reason, and holds the toggles, autochop length, diffusion coefficient, "
                  "scale and fixed mode the engine reports: %1/%2 probes, measured live on the CLI (probes.txt, "
                  "cli/probe-*.txt, dumps/)%3").arg(agree).arg(probes.size())
              .arg(differ.isEmpty()?QString():"; differ: "+differ.join(" ")));
    check(emitted>0 && emittedSame==emitted,
          QString("every accepted probe's canonical emission reports the same values and dumped header lines in the "
                  "CLI: %1/%2%3").arg(emittedSame).arg(emitted)
              .arg(emitDiffer.isEmpty()?QString():"; differ: "+emitDiffer.join(" ")));

    // ---- 2. fe/100grain.fe: import, canonical emission, the CLI and Apply ---------------------
    const auto grain=readPath("fe/100grain.fe");
    const auto grainImport=SourceDocument::importRoot(grain,root.filePath("fe/100grain.fe"));
    const auto &grainModel=grainImport.document();
    const auto &ge=grainModel.settings.evolution;
    const auto grainRegions=rowRegions(grainImport,grain);
    const bool grainTyped=grainImport.currentTextValid() && grainRegions.isEmpty() && ge.autopop &&
                          ge.autochop=="0.015000" && ge.areaNormalization && ge.scale=="5e-006" && ge.scaleFixed &&
                          !ge.autopopQuartic && !ge.effectiveArea && !ge.jiggle && !ge.rungeKutta &&
                          ge.diffusion.isEmpty();
    const auto grainCanonical=grainModel.emitCanonical().source;
    const auto grainCanonicalPath=evidence("100grain-canonical.fe");
    writePath(grainCanonicalPath,grainCanonical);
    const auto canonicalText=QString::fromUtf8(grainCanonical);
    const bool reemitted=canonicalText.contains("\nautopop\nautochop 0.015000\narea_normalization\nscale 5e-006 fixed\n");
    log<<"100grain: typed "<<grainTyped<<", source-only regions of the row "<<grainRegions.size()<<", all regions "
       <<grainImport.opaqueRegions().size()<<", re-emitted "<<reemitted<<'\n';
    check(grainTyped && reemitted && grainImport.opaqueRegions().isEmpty(),
          "fe/100grain.fe imports with no source-only region (the row's four lines were its only ones): autopop, "
          "autochop 0.015000, area_normalization and scale 5e-006 fixed are typed settings, and the canonical "
          "emission writes them as header lines (100grain-canonical.fe)");
    const QStringList evolve={"g 50","printf \"21o g50energy %.17g\\n\", total_energy",
                              "printf \"21o g50vertices %.17g\\n\", vertex_count",
                              "printf \"21o g50edges %.17g\\n\", edge_count",
                              "printf \"21o g50scale %.17g\\n\", scale"};
    const auto grainOriginal=reportOf("100grain-original",root.filePath("fe/100grain.fe"),evolve);
    const auto grainGenerated=reportOf("100grain-canonical",grainCanonicalPath,evolve);
    QString grainWhy;
    const bool grainAgrees=agrees(grainModel,grainOriginal,&grainWhy);
    QStringList grainTable{"value\toriginal\tcanonical emission"};
    int grainSame=0;
    for(auto it=grainOriginal.values.cbegin();it!=grainOriginal.values.cend();++it) {
        grainTable<<it.key()+"\t"+it.value()+"\t"+grainGenerated.values.value(it.key());
        grainSame+=grainGenerated.values.value(it.key())==it.value();
    }
    grainTable<<"dumped header lines\t"+grainOriginal.dumped.join("; ")+"\t"+grainGenerated.dumped.join("; ");
    writePath(evidence("100grain-values.txt"),(grainTable.join('\n')+"\n").toUtf8());
    const bool chopped=grainOriginal.out.contains("Autochopped");
    check(grainAgrees && grainOriginal.values.size()==readNames.size()+5 && grainSame==grainOriginal.values.size() &&
          grainGenerated.dumped==grainOriginal.dumped && chopped,
          QString("the engine reports the same toggle states and scale after loading the original fe/100grain.fe and "
                  "its canonical emission (autopop 1, autochop 1 length 0.015, area_normalization 1, scale 5e-06 "
                  "fixed, the rest off, and the same dumped header lines), agreeing with the author document%1, and "
                  "both evolve identically: after g 50 (which autochops) energy %2, %3 vertices, scale %4: %5/%6 "
                  "values identical (100grain-values.txt)")
              .arg(grainWhy.isEmpty()?QString():" (differ: "+grainWhy+")")
              .arg(grainOriginal.values.value("g50energy"),grainOriginal.values.value("g50vertices"),
                   grainOriginal.values.value("g50scale"))
              .arg(grainSame).arg(grainOriginal.values.size()));

    // ---- 3. the settings typed in the Editor -------------------------------------------------
    // D-238 Task 34: the Model settings dock's Evolution group became the
    // same header lines typed in the Editor.
    auto *ws=IdePort::enter(shell);
    check(ws!=nullptr,"the Editor workspace is shown");
    QString why;
    // 100grain without its four settings lines, typed back.
    const QString settingLines="(?m)^(autopop|autochop|area_normalization|scale)\\b[^\\n]*\\n";
    const auto grainText=QString::fromUtf8(grain).replace("\r\n","\n");
    auto plainGrain=QString::fromUtf8(grain).remove(QRegularExpression(settingLines)).toUtf8();
    const auto plainPath=evidence("100grain-plain.fe");
    writePath(plainPath,plainGrain);
    const auto builtPath=evidence("100grain-editor.fe");
    const auto typedBack=IdePort::typeBack(shell,grainText,settingLines,builtPath,&why);
    const auto builtModel=SourceDocument::importRoot(readPath(builtPath),builtPath).document();
    const auto &e=builtModel.settings.evolution;
    check(plainGrain.size()<grain.size()-60 && typedBack==grainText && e.autopop && e.autochop=="0.015000" &&
          e.areaNormalization && e.scale=="5e-006" && e.scaleFixed,
          "on 100grain-plain.fe (fe/100grain.fe without its four setting lines) autopop, autochop 0.015000, "
          "area_normalization and scale 5e-006 fixed typed back in the Editor give fe/100grain.fe again "
          "(100grain-editor.fe) "+why);
    const auto editorReport=reportOf("100grain-editor",builtPath,evolve);
    const auto editorCanonicalPath=evidence("100grain-editor-canonical.fe");
    writePath(editorCanonicalPath,builtModel.emitCanonical().source);
    const auto editorCanonical=reportOf("100grain-editor-canonical",editorCanonicalPath,evolve);
    const auto plainReport=reportOf("100grain-plain",plainPath,evolve);
    check(editorReport.values==grainOriginal.values && editorReport.dumped==grainOriginal.dumped &&
          editorCanonical.values==grainOriginal.values && editorCanonical.dumped==grainOriginal.dumped &&
          plainReport.values.value("g50energy")!=grainOriginal.values.value("g50energy") &&
          plainReport.values.value("autopop")=="0",
          QString("the Editor's text and its canonical emission report the handwritten fe/100grain.fe's toggle "
                  "states, scale and dumped header lines and evolve identically (g 50: energy %1); the plain file, "
                  "with the defaults, ends at %2")
              .arg(editorReport.values.value("g50energy"),plainReport.values.value("g50energy")));
    // Text edits: byte patches, and Undo.
    const int grainDoc=IdePort::open(shell,builtPath,&why);
    {
        Ide::FeEditor *ed=ws->editorAt(grainDoc);
        auto bytes=[&] { return IdePort::bytes(shell,grainDoc); };
        int edits=0;      // undone below; a refused patch adds no undo step
        auto patch=[&](const QString &from,const QString &to) {
            const bool ok=IdePort::patch(shell,grainDoc,from,to); edits+=ok; return ok;
        };
        const QByteArray nl="\n";      // typeBack wrote the Editor copy with LF newlines
        // fe/100grain.fe's autopop line ends with spaces, kept by the edits.
        const QString autopopLine=grainText.section('\n',grainText.left(grainText.indexOf("\nautopop")+1).count('\n'),
                                                    grainText.left(grainText.indexOf("\nautopop")+1).count('\n'));
        const auto before=bytes();
        auto expected=before; expected.replace("autochop 0.015000","autochop 0.02");
        const bool exactLength=patch("autochop 0.015000","autochop 0.02") && bytes()==expected;
        expected.replace("scale 5e-006 fixed","scale 5e-006");
        const bool exactOptimizing=patch("scale 5e-006 fixed\n","scale 5e-006\n") && bytes()==expected;
        expected.replace("scale 5e-006","scale 1e-5 fixed");
        const bool exactScale=patch("scale 5e-006\n","scale 1e-5 fixed\n") && bytes()==expected;
        { QByteArray line=nl; line+=autopopLine.toUtf8(); line+=nl; expected.replace(line,nl); }
        const bool exactRemoved=autopopLine.startsWith("autopop") && patch("\n"+autopopLine+"\n","\n") && bytes()==expected;
        expected.replace("scale 1e-5 fixed"+nl,"jiggle"+nl+"scale 1e-5 fixed"+nl);
        const bool exactAdded=patch("scale 1e-5 fixed\n","jiggle\nscale 1e-5 fixed\n") && bytes()==expected;
        for(int k=0;k<edits && ed;++k) ed->undo();
        log<<"autopop line ["<<autopopLine<<"] edits "<<edits<<'\n';
        log<<"text edits: length "<<exactLength<<" optimizing "<<exactOptimizing<<" scale "<<exactScale<<" removed "
           <<exactRemoved<<" added "<<exactAdded<<'\n';
        check(ed && exactLength && exactOptimizing && exactScale && exactRemoved && exactAdded && bytes()==before,
              "text edits: the autochop length and the scale change only their bytes, removing and adding fixed "
              "changes only that word, deleting the autopop line takes its line, a typed jiggle line goes among "
              "the others, and five Undos restore the text byte for byte");
        if(ed) ed->setModified(false);
    }

    // Apply: the active engine's state snapshot and printed values.
    {
        const auto generation=active.stateGeneration;
        const bool applied=IdePort::apply(shell,builtPath,180000,&why) && active.stateGeneration>generation;
        const auto solver=active.stateValues.value("solver").toObject();
        const bool snapshot=solver.value("scale_mode").toString()=="fixed" &&
                            solver.value("scale").toString().toDouble()==5e-6 &&
                            solver.value("area_normalization").toBool() && !solver.value("jiggle").toBool() &&
                            !solver.value("runge_kutta").toBool() && !solver.value("diffusion").toBool();
        const auto script=readScript();
        QString printed;
        const bool ran=applied && IdePort::runText(shell,script.join('\n')+"\n",180000,&printed,&why);
        const auto activeValues=marked(printed.toUtf8());
        int same=0;
        for(auto it=activeValues.cbegin();it!=activeValues.cend();++it)
            same+=grainOriginal.values.value(it.key())==it.value();
        log<<"active solver snapshot: scale_mode "<<solver.value("scale_mode").toString()<<", scale "
           <<solver.value("scale").toString()<<", area_normalization "<<solver.value("area_normalization").toBool()<<'\n';
        check(ran && snapshot && activeValues.size()==script.size() && same==activeValues.size(),
              QString("Apply loads the Editor's 100grain into the active simulation; its state snapshot reports "
                      "scale_mode fixed, scale 5e-06 and area_normalization on (jiggle, runge_kutta and diffusion "
                      "off), and it prints the original file's toggles, lengths and scale: %1/%2 identical %3")
                  .arg(same).arg(script.size()).arg(why));
    }

    // Every other setting typed in the Editor, on a cube with a parameter.
    {
        const auto cubePlain=("parameter pp = 2\n\n"+QString::fromLatin1(cubeBody)).toUtf8();
        writePath(evidence("cube-plain.fe"),cubePlain);
        const auto cubeBuiltPath=evidence("cube-editor.fe");
        writePath(cubeBuiltPath,cubePlain);
        const int cubeDoc=IdePort::open(shell,cubeBuiltPath,&why);
        const bool typed=cubeDoc>=0 && IdePort::patch(shell,cubeDoc,"parameter pp = 2\n\n",
            "parameter pp = 2\n\nautopop_quartic\neffective_area\njiggle\nrunge_kutta\ndiffusion pp/10\nscale pp/20 fixed\n") &&
            ws->save(cubeDoc,&why);
        const auto cubeHand=("parameter pp = 2\n\nautopop_quartic\neffective_area\njiggle\nrunge_kutta\n"
                             "diffusion pp/10\nscale pp/20 fixed\n"+QString::fromLatin1(cubeBody)).toUtf8();
        const auto cubeHandPath=evidence("cube-handwritten.fe");
        writePath(cubeHandPath,cubeHand);
        const auto cubeModel=SourceDocument::importRoot(readPath(cubeBuiltPath),cubeBuiltPath).document();
        const auto cubeCanonicalPath=evidence("cube-editor-canonical.fe");
        writePath(cubeCanonicalPath,cubeModel.emitCanonical().source);
        const auto hand=reportOf("cube-handwritten",cubeHandPath);
        const auto edited=reportOf("cube-editor",cubeBuiltPath);
        const auto canonical=reportOf("cube-editor-canonical",cubeCanonicalPath);
        QString cubeWhy;
        const bool cubeAgrees=agrees(cubeModel,hand,&cubeWhy);
        check(typed && readPath(cubeBuiltPath)==cubeHand && cubeAgrees && edited.values==hand.values &&
              edited.dumped==hand.dumped && canonical.values==hand.values && canonical.dumped==hand.dumped &&
              hand.values.value("diffusion_coeff")=="0.20000000000000001",
              QString("on a cube with parameter pp: autopop_quartic, effective_area, jiggle, runge_kutta, diffusion "
                      "pp/10 and scale pp/20 fixed typed in the Editor give the handwritten file, which with its "
                      "canonical emission reports the same values and dumped lines%1 (cube-*.fe) %2")
                  .arg(cubeWhy.isEmpty()?QString():": "+cubeWhy,why));
    }

    // ---- 4. the manual, JSON and the corpus ----------------------------------------------------
    {
        // The Editor's hover and F1 read these topics (plan 5.5).
        QStringList reached,missing;
        for(const auto &word: {"autopop","autopop_quartic","autochop","area_normalization","effective_area","jiggle",
                               "runge_kutta","diffusion","scale"}) {
            const auto *topic=ws->manualIndex().find(word);
            (topic?reached:missing)<<QString(word)+(topic?"="+topic->file+"#"+topic->anchor:QString());
        }
        log<<"manual: "<<reached.join(", ")<<'\n';
        check(missing.isEmpty() && reached.size()==9,
              "each evolution setting has a manual topic in the Editor's index: "+reached.join(", ")+
              (missing.isEmpty()?QString():"; missing: "+missing.join(", ")));
    }
    {
        QList<Diagnostic> ignored;
        const auto back=ModelDocument::deserialize(grainModel.serialize(),&ignored);
        check(back && back->toJson()==grainModel.toJson() &&
              back->emitCanonical().source==grainModel.emitCanonical().source &&
              back->settings.evolution==grainModel.settings.evolution,
              "the author JSON keeps the evolution settings (an additive `evolution` object in settings)");
    }
    {
        QStringList corpus{"file,valid,autopop,autopop_quartic,autochop,area_normalization,effective_area,jiggle,"
                           "runge_kutta,diffusion,scale,fixed,row_regions"};
        int files=0,regions=0;
        QStringList remainder;
        for(const auto &file: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) {
            const auto bytes=readPath("fe/"+file);
            const auto imported=SourceDocument::importRoot(bytes,root.filePath("fe/"+file));
            const auto &x=imported.document().settings.evolution;
            const auto found=rowRegions(imported,bytes);
            for(const auto &r: found) remainder<<file+": "+r;
            regions+=found.size(); ++files;
            corpus<<QString("%1,%2,%3,%4,\"%5\",%6,%7,%8,%9,\"%10\",\"%11\",%12,%13").arg(file)
                        .arg(imported.currentTextValid()).arg(x.autopop).arg(x.autopopQuartic).arg(x.autochop)
                        .arg(x.areaNormalization).arg(x.effectiveArea).arg(x.jiggle).arg(x.rungeKutta)
                        .arg(x.diffusion,x.scale).arg(x.scaleFixed).arg(found.size());
        }
        writePath(evidence("corpus-evolution.csv"),(corpus.join('\n')+"\n").toUtf8());
        check(regions==0 && files>=25,
              QString("the %1 sample datafiles hold no data.evolution_settings source-only region "
                      "(corpus-evolution.csv)%2").arg(files)
                  .arg(remainder.isEmpty()?QString():": "+remainder.join(" | ")));
    }

    ws->setCurrent(grainDoc);
    QTest::qWait(100);
    check(shell.grab().save(evidence("21o-settings.png")),"Editor screenshot saved");
    IdePort::leave(shell);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
