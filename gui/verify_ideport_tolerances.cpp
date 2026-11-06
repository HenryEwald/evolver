// 21n gate: parameters, tolerances and warning controls.
//
// Through the Editor (D-238 Task 34, ide-port-tolerances; the Declarations,
// Model settings and Quantities docks are removed), the active engine and the
// plain CLI (bin/evolver.exe -p1):
//   1. what `optimizing_parameter` / `parameter` with pdelta and pscale,
//      `constraint_tolerance`, `scale_limit` and `suppress_warning` /
//      `unsuppress_warning` do is measured live on the CLI (values printed
//      back, warnings printed or silenced, the list `dump` writes), and the
//      author document accepts exactly what the reader takes and holds the
//      same values; each accepted probe's canonical emission prints the same;
//   2. on a fixture whose top face lies on `z = hh`, hh is made optimizing
//      with pdelta and pscale, the tolerances are set and a warning is
//      suppressed, typed in the Editor; the text, its canonical emission and
//      the handwritten file print the same values and evolve identically (hh
//      and the energy after r, g 10), the warning stays silent, each kept-text
//      change is one Editor edit, and Apply loads it into the active engine;
//   3. a fixed quantity's target tolerance typed in the Editor reads back
//      from the CLI;
//   4. the manual topics, the author JSON and the sample corpus.
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "shell.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/manualindex.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

using namespace Authoring;

namespace {

// A unit cube of area 6.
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

// The same cube with its bottom fixed and its top face on constraint 1,
// `z = hh`, so the height hh is what an optimizing parameter moves.
const char *liftBody=
    "constraint 1\nformula: z = hh\n\n"
    "vertices\n"
    "1  0.0 0.0 0.0 fixed\n2  1.0 0.0 0.0 fixed\n3  1.0 1.0 0.0 fixed\n4  0.0 1.0 0.0 fixed\n"
    "5  0.0 0.0 1.2 constraint 1\n6  1.0 0.0 1.2 constraint 1\n7  1.0 1.0 1.2 constraint 1\n"
    "8  0.0 1.0 1.2 constraint 1\n"
    "edges\n"
    "1   1 2 fixed\n2   2 3 fixed\n3   3 4 fixed\n4   4 1 fixed\n"
    "5   5 6 constraint 1\n6   6 7 constraint 1\n7   7 8 constraint 1\n8   8 5 constraint 1\n"
    "9   1 5\n10  2 6\n11  3 7\n12  4 8\n"
    "faces\n"
    "1   1 10 -5  -9\n2   2 11 -6 -10\n3   3 12 -7 -11\n4   4  9 -8 -12\n5   5  6  7   8 constraint 1\n"
    "6  -4 -3 -2  -1 fixed\n"
    "bodies\n"
    "1   1 2 3 4 5 6 volume 1\n";

// A cube whose facets carry a fixed quantity (its z volume) instead of a
// body volume.
const char *quantityCube=
    "quantity cvol fixed = 1%1 method facet_vector_integral\n"
    "vector_integrand:\nq1: 0\nq2: 0\nq3: z\n\n"
    "vertices\n"
    "1  0.0 0.0 0.0\n2  1.0 0.0 0.0\n3  1.0 1.0 0.0\n4  0.0 1.0 0.0\n"
    "5  0.0 0.0 1.0\n6  1.0 0.0 1.0\n7  1.0 1.0 1.0\n8  0.0 1.0 1.0\n"
    "edges\n"
    "1   1 2\n2   2 3\n3   3 4\n4   4 1\n5   5 6\n6   6 7\n7   7 8\n8   8 5\n"
    "9   1 5\n10  2 6\n11  3 7\n12  4 8\n"
    "faces\n"
    "1   1 10 -5  -9 cvol\n2   2 11 -6 -10 cvol\n3   3 12 -7 -11 cvol\n4   4  9 -8 -12 cvol\n"
    "5   5  6  7   8 cvol\n6  -4 -3 -2  -1 cvol\n"
    "bodies\n"
    "1   1 2 3 4 5 6\n";

struct Probe {
    QString name;
    QString header;                    // header lines after `parameter pp = 2`
    bool accept=false;                 // the author document takes it
    bool loads=false;                  // the engine loads it
    QStringList reads;                 // expressions printed after the load
    QVector<double> values;            // their values
    QStringList commands;              // commands run after the reads
    QStringList output;                // substrings of the CLI output
    QStringList absent;                // substrings the output must not hold
    QString refusal;                   // substring of the author's first refusal ("" = a source-only region)
    QString note;
};

// Lines `21n <label> <value>`, prompts removed.
QMap<QString,QString> marked(const QByteArray &bytes)
{
    QMap<QString,QString> values;
    static const QRegularExpression mark(
        "21n (\\w+) ([-+]?(?:[0-9]+\\.?[0-9]*|\\.[0-9]+)(?:[eE][-+]?[0-9]+)?|-?nan|-?inf)");
    for(auto it=mark.globalMatch(QString::fromUtf8(bytes));it.hasNext();) {
        const auto m=it.next();
        values.insert(m.captured(1),m.captured(2));
    }
    return values;
}

QStringList readScript(const QStringList &reads)
{
    QStringList script;
    for(int i=0;i<reads.size();++i)
        script<<QString("printf \"21n r%1 %.17g\\n\", %2").arg(i+1).arg(reads[i]);
    script<<"printf \"21n energy %.17g\\n\", total_energy";
    return script;
}

// The warning numbers a dump's `suppress_warning N` lines list, sorted.
QVector<int> dumpedWarnings(const QByteArray &dump)
{
    QVector<int> numbers;
    static const QRegularExpression line("(?m)^suppress_warning (-?[0-9]+)\\s*$");
    for(auto it=line.globalMatch(QString::fromUtf8(dump));it.hasNext();) numbers<<it.next().captured(1).toInt();
    std::sort(numbers.begin(),numbers.end());
    return numbers;
}

}

int verifyIdePortTolerances(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    for(const auto &sub: {"cli","probes"}) {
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
    static const QStringList rows={"data.parameters","data.tolerances","data.warning_control"};
    auto rowRegions=[&](const SourceDocument &imported,const QByteArray &bytes) {
        QStringList found;
        for(const auto &r: imported.opaqueRegions()) if(rows.contains(r.coverageId))
            found<<r.coverageId+": "+QString::fromUtf8(bytes.mid(r.source.byteBegin,r.source.byteEnd-r.source.byteBegin)).simplified();
        return found;
    };
    // A forward-slash path the engine's dump command takes.
    auto enginePath=[](const QString &path) { return QDir::fromNativeSeparators(path); };

    // ---- 0. prerequisite and the active simulation ------------------------------------------
    check(readPath("planning/gui/validation/21m-attributes/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21m gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    // ---- 1. the reader's rules, measured live, against the author document --------------------
    const QStringList opt={"hh.pdelta","hh.pscale","hh.fixed"};
    const QStringList warn={"m 0.1","U"};   // conjugate gradient with a fixed scale: WARNING 1639
    const QVector<Probe> probes={
        {"base","",true,true,{"constraint_tolerance","scale_limit"},{1e-12,1},{},{},{},{},"the engine defaults"},
        {"ct_plain","constraint_tolerance 1e-9\n",true,true,{"constraint_tolerance"},{1e-9},{},{},{},{},""},
        {"ct_expression","constraint_tolerance pp*1e-9\n",true,true,{"constraint_tolerance"},{2e-9},{},{},{},{},
         "a constant expression over the parameters"},
        {"ct_colon","CONSTRAINT_TOLERANCE: 1e-9\n",true,true,{"constraint_tolerance"},{1e-9},{},{},{},{},
         "the spelling dump writes"},
        {"ct_negative","constraint_tolerance -1\n",false,true,{"constraint_tolerance"},{1e-12},{},{"2102"},{},"2102",
         "replaced by the default with warning 2102"},
        {"ct_missing","constraint_tolerance\n",false,true,{"constraint_tolerance"},{1e-12},{},{"1099"},{},"1099",""},
        {"sl_plain","scale_limit 0.25\n",true,true,{"scale_limit"},{0.25},{},{},{},{},""},
        {"sl_expression","scale_limit 1/pp\n",true,true,{"scale_limit"},{0.5},{},{},{},{},""},
        {"sl_colon","SCALE_LIMIT: 0.25\n",true,true,{"scale_limit"},{0.25},{},{},{},{},"the spelling dump writes"},
        {"sl_negative","scale_limit -0.5\n",true,true,{"scale_limit"},{-0.5},{},{},{},{},
         "taken as written (a warning in the author)"},
        {"sl_missing","scale_limit\n",false,true,{"scale_limit"},{1},{},{"1089"},{},"1089",""},
        {"op_default","optimizing_parameter hh = 2\n",true,true,opt,{0.0001,1,0},{},{},{},{},
         "no pdelta: the engine's 0.0001 (21d refused this as missing_delta)"},
        {"op_both","optimizing_parameter hh = 2 pdelta = 0.01 pscale = 3\n",true,true,opt,{0.01,3,0},{},{},{},{},""},
        {"op_order","optimizing_parameter hh = 2 pscale = 3 pdelta = 0.02\n",true,true,opt,{0.02,3,0},{},{},{},{},
         "either order"},
        {"op_expression","optimizing_parameter hh = 2 pdelta = hh/10 pscale = 1/pp\n",true,true,opt,{0.2,0.5,0},
         {},{},{},{},"constant expressions, the parameter itself included"},
        {"op_alias","optimising_parameter hh = 2 PDELTA = 0.02 PSCALE = 4\n",true,true,opt,{0.02,4,0},{},{},{},{},
         "the alias and any case"},
        {"op_words","optimizing_parameter hh = 2 delta = 0.5 scale = 0.25\n",true,true,opt,{0.5,0.25,0},{},{},{},{},
         "delta and scale are read too"},
        {"op_joined","optimizing_parameter hh = 2 pdelta=0.02 pscale=4\n",true,true,opt,{0.02,4,0},{},{},{},{},
         "no spaces around ="},
        {"op_twice","optimizing_parameter hh = 2 pdelta = 0.02 pdelta = 0.03\n",true,true,opt,{0.03,1,0},{},{},{},{},
         "the last is kept"},
        {"op_zero_delta","optimizing_parameter hh = 2 pdelta = 0\n",true,true,opt,{0,1,0},{},{},{},{},
         "taken (a warning in the author)"},
        {"op_zero_scale","optimizing_parameter hh = 2 pscale = 0\n",true,true,opt,{0.0001,0,0},{},{},{},{},
         "taken: the parameter never moves (a warning in the author)"},
        {"p_fixed","parameter gg = 1 pdelta = 0.5 pscale = 2\n",true,true,{"gg.pdelta","gg.pscale","gg.fixed"},
         {0.5,2,1},{},{},{},{},"any parameter may carry them"},
        {"sw_none","",true,true,{},{},warn,{"WARNING 1639"},{},{},"the control: the warning is printed"},
        {"sw_one","suppress_warning 1639\n",true,true,{},{},warn,{},{"WARNING 1639"},{},""},
        {"sw_colon","suppress_warning: 1639\n",true,true,{},{},warn,{},{"WARNING 1639"},{},""},
        {"sw_unsuppress","suppress_warning 1639\nunsuppress_warning 1639\n",true,true,{},{},warn,{"WARNING 1639"},{},{},
         "printed again"},
        {"sw_twice","suppress_warning 1639\nsuppress_warning 1639\nunsuppress_warning 1639\n",true,true,{},{},warn,{},
         {"WARNING 1639"},{},"listed twice, one removed"},
        {"sw_order","unsuppress_warning 1639\nsuppress_warning 1639\n",true,true,{},{},warn,{},{"WARNING 1639"},{},
         "an unsuppress before the suppress does nothing (a warning in the author)"},
        {"sw_negative","suppress_warning -3\n",true,true,{},{},{},{},{},{},"taken as written (a warning in the author)"},
        {"sw_missing","suppress_warning\n",false,true,{},{},{},{"4531"},{},"4531",""},
        {"sw_fraction","suppress_warning 1.5\n",false,false,{},{},{},{"1106"},{},"4531",""},
        {"sw_two","suppress_warning 1089 1099\n",false,false,{},{},{},{"1106"},{},"4531","one number per line"},
        {"tt_header","target_tolerance 0.001\n",false,false,{},{},{},{"1106"},{},"",
         "no header keyword: a source-only region in the author"},
    };
    int probeAgree=0,emitted=0,emittedSame=0,dumps=0,dumpsSame=0;
    QStringList probeTable,probeDiffer,emitDiffer,dumpDiffer;
    for(const auto &p: probes) {
        const auto text="parameter pp = 2\n"+p.header+QString::fromLatin1(cubeBody);
        const auto path=evidence("probes/"+p.name+".fe");
        writePath(path,text.toUtf8());
        const auto dumpPath=evidence("probes/"+p.name+"-dump.fe");
        QFile::remove(dumpPath);
        auto script=readScript(p.reads)+p.commands;
        script<<"dump \""+enginePath(dumpPath)+"\"";
        const auto out=cliOn("probe-"+p.name,path,script);
        const auto values=marked(out);
        const auto outText=QString::fromUtf8(out);
        bool engineOk=p.loads?values.value("energy")=="6":values.value("energy").isEmpty();
        if(p.loads) for(int i=0;i<p.reads.size();++i) {
            bool number=false;
            const double read=values.value("r"+QString::number(i+1)).toDouble(&number);
            engineOk&=number && read==p.values.value(i);
        }
        for(const auto &s: p.output) engineOk&=outText.contains(s);
        for(const auto &s: p.absent) engineOk&=!outText.contains(s);
        const auto imported=SourceDocument::importRoot(text.toUtf8(),path);
        QStringList errors;
        for(const auto &x: imported.diagnostics()) errors<<x.message;
        for(const auto &x: imported.document().validate()) if(x.severity==Diagnostic::Error) errors<<x.message;
        const bool opaque=!imported.opaqueRegions().isEmpty();
        const bool accepted=imported.currentTextValid() && errors.isEmpty() && !opaque;
        const bool refusalOk=p.accept || (p.refusal.isEmpty()?opaque:errors.join(" | ").contains(p.refusal));
        // The list the engine holds after loading, as dump writes it, is the
        // author's replay of the warning lines.
        QString dumpNote;
        if(accepted && p.loads) {
            const auto engineList=dumpedWarnings(readPath(dumpPath));
            auto authorList=imported.document().suppressedWarnings();
            std::sort(authorList.begin(),authorList.end());
            const bool same=engineList==authorList && QFile::exists(dumpPath);
            ++dumps; dumpsSame+=same;
            if(!same) dumpDiffer<<p.name;
            QStringList numbers;
            for(const int n: engineList) numbers<<QString::number(n);
            dumpNote="dump lists {"+numbers.join(",")+"}"+(same?"":" DIFFERS from the author");
        }
        const bool ok=engineOk && accepted==p.accept && refusalOk;
        QString emitNote;
        if(accepted) {
            ++emitted;
            const auto canonical=imported.document().emitCanonical().source;
            const auto emittedPath=evidence("probes/"+p.name+"-canonical.fe");
            writePath(emittedPath,canonical);
            const auto againOut=cliOn("probe-"+p.name+"-canonical",emittedPath,readScript(p.reads)+p.commands);
            const auto again=marked(againOut);
            bool same=again==values && !values.isEmpty();
            same&=QString::fromUtf8(againOut).contains("WARNING 1639")==outText.contains("WARNING 1639");
            emittedSame+=same;
            if(!same) emitDiffer<<p.name;
            emitNote=same?"canonical emission prints the same":"canonical emission DIFFERS";
        }
        probeAgree+=ok;
        QStringList read;
        for(int i=0;i<p.reads.size();++i) read<<p.reads[i]+"="+values.value("r"+QString::number(i+1));
        QStringList warnings;
        for(const auto &x: imported.document().validate()) if(x.severity==Diagnostic::Warning) warnings<<x.message;
        probeTable<<p.name+"\tauthor "+(accepted?"accepts":"refuses")+"\tengine "+(engineOk?"as measured":"DIFFERENT")+
                    "\t"+(values.value("energy").isEmpty()?QString("not loaded"):"energy "+values.value("energy"))+
                    "\t"+read.join(" ")+(outText.contains("WARNING 1639")?" [WARNING 1639 printed]":"")+
                    "\t"+dumpNote+"\t"+p.note+"\t"+emitNote+"\t"+
                    (errors.isEmpty()?(opaque?QString("source-only region"):warnings.join(" | ").left(200))
                                     :errors.first().left(200));
        if(!ok) probeDiffer<<p.name;
    }
    writePath(evidence("probes.txt"),("probe\tauthor\tengine\tload\tvalues read\twarning list\tnote\temission\t"
                                      "refusal or author warning\n"+probeTable.join('\n')+"\n").toUtf8());
    check(probeAgree==probes.size(),
          QString("the author document accepts exactly the optimizing parameters, pdelta/pscale, tolerances and "
                  "warning lines the datafile reader takes and holds the values it reads: %1/%2 probes, measured "
                  "live on the CLI (probes.txt, cli/probe-*.txt)%3")
              .arg(probeAgree).arg(probes.size()).arg(probeDiffer.isEmpty()?QString():"; differ: "+probeDiffer.join(" ")));
    check(dumps>0 && dumpsSame==dumps,
          QString("the suppressed-warning list the engine holds after each accepted probe (its dump's suppress_warning "
                  "lines) is the author's replay of the warning lines: %1/%2%3")
              .arg(dumpsSame).arg(dumps).arg(dumpDiffer.isEmpty()?QString():"; differ: "+dumpDiffer.join(" ")));
    check(emitted>0 && emittedSame==emitted,
          QString("every accepted probe's canonical emission prints the same values and warnings in the CLI: %1/%2%3")
              .arg(emittedSame).arg(emitted).arg(emitDiffer.isEmpty()?QString():"; differ: "+emitDiffer.join(" ")));

    // ---- 2. the optimizing fixture typed in the Editor ------------------------------------------
    // D-238 Task 34: the Declarations, Model settings and Quantities docks are
    // removed. Their gestures are the same lines typed in the Editor; their
    // refusals are the authoring validator's, on a document of the same text.
    shell.autosaveEnabled=false;
    shell.confirmDiscard=[](const QString &) { return true; };
    auto *ws=IdePort::enter(shell);
    const auto plain=("parameter hh = 1.2\n"+QString::fromLatin1(liftBody)).toUtf8();
    const auto plainPath=evidence("lift-plain.fe");
    writePath(plainPath,plain);
    const auto hand=("suppress_warning 1639\n\noptimizing_parameter hh = 1.2 pdelta = 0.001 pscale = 0.5\n"
                     "constraint_tolerance 1e-10\nscale_limit 0.2\n"+QString::fromLatin1(liftBody)).toUtf8();
    const auto handPath=evidence("lift-handwritten.fe");
    writePath(handPath,hand);
    const auto builtPath=evidence("lift-editor.fe");
    writePath(builtPath,plain);
    QString why;
    const int doc=ws?IdePort::open(shell,builtPath,&why):-1;
    Ide::FeEditor *ed=doc>=0?ws->editorAt(doc):nullptr;
    const bool typed=ed && IdePort::patch(shell,doc,"parameter hh = 1.2\n",
        "suppress_warning 1639\n\noptimizing_parameter hh = 1.2 pdelta = 0.001 pscale = 0.5\n"
        "constraint_tolerance 1e-10\nscale_limit 0.2\n") && ws->save(doc,&why);
    const auto built=IdePort::bytes(shell,doc);
    const auto builtImport=SourceDocument::importRoot(built,builtPath);
    const auto &model=builtImport.document();
    const bool modelTyped=model.parameters.size()==1 && model.parameters[0].optimizing &&
                          model.parameters[0].delta=="0.001" && model.parameters[0].scale=="0.5" &&
                          model.settings.constraintTolerance=="1e-10" && model.settings.scaleLimit=="0.2" &&
                          model.warningControls.size()==1 && model.warningControls[0].suppress &&
                          model.warningControls[0].number==1639 && model.suppressedWarnings()==QVector<int>({1639});
    check(typed && built==hand && builtImport.currentTextValid() && modelTyped,
          "on a copy of lift-plain.fe, hh made optimizing with pdelta 0.001 and pscale 0.5, constraint_tolerance "
          "1e-10, scale_limit 0.2 and suppress_warning 1639 typed in the Editor as one edit give the handwritten "
          "file byte for byte, typed in the model (lift-editor.fe) "+why);
    {
        // The validator's refusals: a tolerance the engine replaces (2102), a
        // pdelta that does not parse; the warning effects it states.
        EditorDocument document;
        document.openSource(plain,plainPath,&why);
        auto s=document.model().settings; s.constraintTolerance="-1";
        QString negativeText;
        const bool negative=!document.setModelSettings(s,&negativeText);
        QString badDeltaText;
        const bool badDelta=!document.setParameterOptimization(document.model().parameters.value(0).authorId,true,
                                                              "0.001*","0.5",&badDeltaText);
        const auto unsuppress=document.addWarningControl(false,1639,&why);
        const auto second=document.addWarningControl(true,2021,&why);
        const auto suppressedList=document.model().suppressedWarnings();
        log<<"refusals: tolerance -1: "<<negativeText<<"; pdelta 0.001*: "<<badDeltaText<<'\n';
        check(negative && negativeText.contains("2102") && badDelta && !badDeltaText.isEmpty() &&
              !unsuppress.isEmpty() && !second.isEmpty() && suppressedList==QVector<int>({2021}),
              "a constraint tolerance the engine replaces (-1, warning 2102) and a pdelta that does not parse are "
              "refused by the validator; an unsuppress and a second suppress leave the engine holding 2021 only");
    }
    // The Editor's text, its canonical emission and the handwritten file.
    const QStringList liftReads={"hh","hh.pdelta","hh.pscale","hh.fixed","constraint_tolerance","scale_limit"};
    auto liftScript=readScript(liftReads);
    liftScript<<"r"<<"g 10"<<"printf \"21n g10hh %.17g\\n\", hh"<<"printf \"21n g10energy %.17g\\n\", total_energy"
              <<"g 5"<<"printf \"21n g15hh %.17g\\n\", hh"<<"printf \"21n g15energy %.17g\\n\", total_energy"<<warn;
    const auto canonicalPath=evidence("lift-editor-canonical.fe");
    writePath(canonicalPath,model.emitCanonical().source);
    const auto handOut=cliOn("lift-handwritten",handPath,liftScript);
    const auto widgetOut=cliOn("lift-editor",builtPath,liftScript);
    const auto canonicalOut=cliOn("lift-editor-canonical",canonicalPath,liftScript);
    const auto plainOut=cliOn("lift-plain",plainPath,liftScript);
    const auto handValues=marked(handOut),widgetValues=marked(widgetOut),canonicalValues=marked(canonicalOut),
               plainValues=marked(plainOut);
    QStringList table{"value\teditor\tcanonical\thandwritten\tplain (hh fixed, defaults)"};
    int identical=0;
    for(auto it=handValues.cbegin();it!=handValues.cend();++it) {
        const auto key=it.key();
        const int index=key.startsWith('r') && key.mid(1).toInt()>0?key.mid(1).toInt()-1:-1;
        table<<(index>=0?liftReads.value(index):key)+"\t"+widgetValues.value(key)+"\t"+canonicalValues.value(key)+"\t"+
               it.value()+"\t"+plainValues.value(key);
        identical+=widgetValues.value(key)==it.value() && canonicalValues.value(key)==it.value();
    }
    const bool silent=!handOut.contains("WARNING 1639") && !widgetOut.contains("WARNING 1639") &&
                      !canonicalOut.contains("WARNING 1639") && plainOut.contains("WARNING 1639");
    table<<QString("WARNING 1639\t%1\t%2\t%3\t%4").arg(widgetOut.contains("WARNING 1639")?"printed":"silent",
        canonicalOut.contains("WARNING 1639")?"printed":"silent",handOut.contains("WARNING 1639")?"printed":"silent",
        plainOut.contains("WARNING 1639")?"printed":"silent");
    writePath(evidence("lift-values.txt"),(table.join('\n')+"\n").toUtf8());
    const bool moved=handValues.value("g10hh").toDouble()<1.19 && plainValues.value("g10hh").toDouble()==1.2;
    check(handValues.size()==liftReads.size()+5 && identical==handValues.size() && silent && moved &&
          handValues.value("r2").toDouble()==0.001 && handValues.value("r5").toDouble()==1e-10,
          QString("the Editor's fixture, its canonical emission and the handwritten file print the same hh, pdelta, "
                  "pscale, fixed flag, constraint_tolerance, scale_limit and energy, and evolve identically (hh and "
                  "energy after r, g 10 and g 5 more: hh moves from 1.2 to %1, while the plain file's fixed hh stays); "
                  "WARNING 1639 is silent in all three and printed for the plain file: %2/%3 identical "
                  "(lift-values.txt)").arg(handValues.value("g15hh")).arg(identical).arg(handValues.size()));
    // Kept text: pdelta, tolerance and warning number edits are Editor edits.
    {
        const auto before=IdePort::bytes(shell,doc);
        auto expected=before;
        const bool exactDelta=IdePort::patch(shell,doc,"pdelta = 0.001","pdelta = 0.002") &&
                              IdePort::bytes(shell,doc)==expected.replace("pdelta = 0.001","pdelta = 0.002");
        const bool exactTolerance=IdePort::patch(shell,doc,"constraint_tolerance 1e-10","constraint_tolerance 1e-11") &&
            IdePort::bytes(shell,doc)==expected.replace("constraint_tolerance 1e-10","constraint_tolerance 1e-11");
        const bool exactNumber=IdePort::patch(shell,doc,"suppress_warning 1639","suppress_warning 1640") &&
            IdePort::bytes(shell,doc)==expected.replace("suppress_warning 1639","suppress_warning 1640");
        const bool exactCleared=IdePort::patch(shell,doc,"constraint_tolerance 1e-11\n","") &&
            IdePort::bytes(shell,doc)==expected.replace("constraint_tolerance 1e-11\n","");
        const bool exactRemove=IdePort::patch(shell,doc,"suppress_warning 1640\n","") &&
            !IdePort::bytes(shell,doc).contains("suppress_warning");
        const bool exactFixed=IdePort::patch(shell,doc,"optimizing_parameter hh","parameter hh") &&
            IdePort::bytes(shell,doc).contains("\nparameter hh = 1.2 pdelta = 0.002 pscale = 0.5") &&
            !SourceDocument::importRoot(IdePort::bytes(shell,doc),builtPath).document().parameters.value(0).optimizing;
        if(ed) for(int k=0;k<6;++k) ed->undo();
        log<<"kept text: delta "<<exactDelta<<" tolerance "<<exactTolerance<<" number "<<exactNumber<<" cleared "
           <<exactCleared<<" remove "<<exactRemove<<" fixed "<<exactFixed<<'\n';
        check(exactDelta && exactTolerance && exactNumber && exactCleared && exactRemove && exactFixed &&
              IdePort::bytes(shell,doc)==before,
              "kept text: a pdelta, a constraint tolerance and a warning number change only their bytes, the emptied "
              "tolerance and the warning line are deleted, optimizing_parameter -> parameter makes hh fixed, and six "
              "Undos restore the text byte for byte");
    }

    // Apply: the active engine prints the handwritten file's values.
    const auto generation=active.stateGeneration;
    const bool applied=IdePort::apply(shell,builtPath,120000,&why) && active.stateGeneration>generation;
    const auto start=active.stdoutBytes.size();
    const auto readCommands=readScript(liftReads);
    int sent=0;
    for(const auto &command: readCommands) {
        if(!shell.dispatch(command,"21n tolerances")) break;
        ++sent;
        QTest::qWait(1);
        if(!wait([&] { return (active.ready && !active.busy()) || active.failed || active.finished; })) break;
    }
    wait([&] { return marked(active.stdoutBytes.mid(start)).size()>=readCommands.size(); },20000);
    const auto activeValues=marked(active.stdoutBytes.mid(start));
    int activeSame=0;
    for(auto it=activeValues.cbegin();it!=activeValues.cend();++it) activeSame+=handValues.value(it.key())==it.value();
    check(applied && sent==readCommands.size() && activeValues.size()==readCommands.size() &&
          activeSame==activeValues.size(),
          QString("Apply loads the Editor's fixture into the active simulation, and the active engine prints the "
                  "handwritten file's hh, pdelta, pscale, fixed flag, tolerances and energy: %1/%2 identical %3")
              .arg(activeSame).arg(readCommands.size()).arg(why));

    // ---- 3. a fixed quantity's target tolerance, typed in the Editor ------------------------
    {
        const auto plainQuantity=QString::fromLatin1(quantityCube).arg("").toUtf8();
        const auto handQuantity=QString::fromLatin1(quantityCube).arg(" tolerance 1e-6").toUtf8();
        const auto plainQuantityPath=evidence("quantity-plain.fe"),handQuantityPath=evidence("quantity-handwritten.fe");
        writePath(plainQuantityPath,plainQuantity);
        writePath(handQuantityPath,handQuantity);
        const auto builtQuantityPath=evidence("quantity-editor.fe");
        writePath(builtQuantityPath,plainQuantity);
        // The validator refuses -1 as the engine does.
        EditorDocument document;
        document.openSource(plainQuantity,plainQuantityPath,&why);
        auto q=document.model().quantities.value(0); q.tolerance="-1";
        const bool refused=!document.model().quantities.isEmpty() &&
                           !document.updateQuantity(document.model().quantities[0].authorId,q,&why);
        log<<"quantity tolerance -1: "<<why<<'\n';
        // The line typed in the Editor.
        const int qdoc=IdePort::open(shell,builtQuantityPath,&why);
        const bool set=qdoc>=0 && IdePort::patch(shell,qdoc,"quantity cvol fixed = 1 method",
                                                 "quantity cvol fixed = 1 tolerance 1e-6 method") && ws->save(qdoc,&why);
        const auto builtQuantity=IdePort::bytes(shell,qdoc);
        const QStringList script={"printf \"21n tolerance %.17g\\n\", cvol.tolerance",
                                  "printf \"21n target %.17g\\n\", cvol.target","g 5",
                                  "printf \"21n value %.17g\\n\", cvol.value",
                                  "printf \"21n energy %.17g\\n\", total_energy"};
        const auto handQ=marked(cliOn("quantity-handwritten",handQuantityPath,script));
        const auto widgetQ=marked(cliOn("quantity-editor",builtQuantityPath,script));
        const auto plainQ=marked(cliOn("quantity-plain",plainQuantityPath,script));
        log<<"quantity: editor "<<QStringList(widgetQ.values()).join(" ")<<"; handwritten "
           <<QStringList(handQ.values()).join(" ")<<"; plain "<<QStringList(plainQ.values()).join(" ")<<'\n';
        check(refused && set && builtQuantity==handQuantity && handQ.size()==4 && widgetQ==handQ &&
              handQ.value("tolerance").toDouble()==1e-6 && plainQ.value("tolerance").toDouble()<0,
              "a fixed quantity's target tolerance: the validator refuses -1; `tolerance 1e-6` typed on cvol's line "
              "in the Editor gives the handwritten file byte for byte, and the CLI prints the same tolerance (1e-06; "
              "unset it reads "+plainQ.value("tolerance")+", the target_tolerance default applies), target, value "
              "and energy after g 5 (quantity-*.fe)");
    }

    // ---- 4. the manual, JSON and the corpus ----------------------------------------------------
    check(ws && ws->manualIndex().topic("datafile.htm","optimizing_parameter") &&
          ws->manualIndex().topic("datafile.htm","constraint_tolerance decl") &&
          ws->manualIndex().topic("datafile.htm","scale_limit") &&
          ws->manualIndex().topic("datafile.htm","suppress_warning"),
          "the Editor's manual index has doc/datafile.htm#optimizing_parameter, #constraint_tolerance decl, "
          "#scale_limit and #suppress_warning");
    {
        const auto json=SourceDocument::importRoot(hand,handPath).document();
        QList<Diagnostic> ignored;
        const auto back=ModelDocument::deserialize(json.serialize(),&ignored);
        check(back && back->toJson()==json.toJson() && back->emitCanonical().source==json.emitCanonical().source &&
              back->warningControls.size()==1 && back->warningControls[0].number==1639 &&
              back->settings.constraintTolerance=="1e-10" && back->settings.scaleLimit=="0.2" &&
              back->parameters.value(0).optimizing && back->parameters.value(0).scale=="0.5",
              "the author JSON keeps the warning lines, the tolerances and a parameter's optimization (additive "
              "fields)");
    }
    {
        QStringList table{"file,valid,optimizing,with_pdelta_or_pscale,constraint_tolerance,scale_limit,warning_lines,row_regions"};
        int files=0,regions=0;
        QStringList remainder;
        for(const auto &file: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) {
            const auto bytes=readPath("fe/"+file);
            const auto imported=SourceDocument::importRoot(bytes,root.filePath("fe/"+file));
            const auto &m=imported.document();
            int optimizingCount=0,tuned=0;
            for(const auto &p: m.parameters) { optimizingCount+=p.optimizing; tuned+=!p.delta.isEmpty() || !p.scale.isEmpty(); }
            const auto found=rowRegions(imported,bytes);
            for(const auto &r: found) remainder<<file+": "+r;
            regions+=found.size(); ++files;
            table<<QString("%1,%2,%3,%4,%5,%6,%7,%8").arg(file).arg(imported.currentTextValid()).arg(optimizingCount)
                       .arg(tuned).arg(!m.settings.constraintTolerance.isEmpty()).arg(!m.settings.scaleLimit.isEmpty())
                       .arg(m.warningControls.size()).arg(found.size());
        }
        writePath(evidence("corpus-tolerances.csv"),(table.join('\n')+"\n").toUtf8());
        check(regions==0 && files>=25,
              QString("the %1 sample datafiles hold no data.parameters, data.tolerances or data.warning_control "
                      "source-only region (corpus-tolerances.csv)%2").arg(files)
                  .arg(remainder.isEmpty()?QString():": "+remainder.join(" | ")));
    }

    check(ws && ws->grab().save(evidence("21n-editor.png")),"Editor screenshot saved");
    IdePort::leave(shell);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
