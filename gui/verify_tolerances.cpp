// 21n gate: parameters, tolerances and warning controls.
//
// Through the real Declarations, Model settings and Quantities docks, the
// active engine and the plain CLI (bin/evolver.exe -p1):
//   1. what `optimizing_parameter` / `parameter` with pdelta and pscale,
//      `constraint_tolerance`, `scale_limit` and `suppress_warning` /
//      `unsuppress_warning` do is measured live on the CLI (values printed
//      back, warnings printed or silenced, the list `dump` writes), and the
//      author document accepts exactly what the reader takes and holds the
//      same values; each accepted probe's canonical emission prints the same;
//   2. on a fixture whose top face lies on `z = hh`, hh is made optimizing
//      with pdelta and pscale in the Declarations dock, the tolerances are set
//      and a warning is suppressed in the Model settings dock; the kept text,
//      its canonical emission and the handwritten file print the same values
//      and evolve identically (hh and the energy after r, g 10), the warning
//      stays silent, kept text takes each change as a byte patch, and Apply
//      loads it into the active engine;
//   3. a fixed quantity's target tolerance set with the Quantities dock reads
//      back from the CLI;
//   4. the manual links, the author JSON and the sample corpus.
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "shell.h"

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

int verifyTolerances(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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

    // ---- 2. the optimizing fixture authored with the widgets -----------------------------------
    shell.setAuthorMode(true);
    auto &document=*shell.authorDocument;
    auto *declStatus=shell.findChild<QLabel *>("declStatus");
    auto *settingsStatus=shell.findChild<QLabel *>("settingsStatus");
    auto *parameterTable=shell.findChild<QTableWidget *>("declParameterTable");
    auto *optimizing=shell.findChild<QCheckBox *>("declParameterOptimizing");
    auto *delta=shell.findChild<QLineEdit *>("declParameterDelta");
    auto *scale=shell.findChild<QLineEdit *>("declParameterScale");
    auto *setOptimization=shell.findChild<QPushButton *>("declSetOptimization");
    auto *optimizationManual=shell.findChild<QPushButton *>("declOptimizationManual");
    auto *tolerance=shell.findChild<QLineEdit *>("settingsConstraintTolerance");
    auto *limit=shell.findChild<QLineEdit *>("settingsScaleLimit");
    auto *applyTolerances=shell.findChild<QPushButton *>("settingsApplyTolerances");
    auto *toleranceManual=shell.findChild<QPushButton *>("settingsConstraintToleranceManual");
    auto *limitManual=shell.findChild<QPushButton *>("settingsScaleLimitManual");
    auto *warningTable=shell.findChild<QTableWidget *>("settingsWarningTable");
    auto *warningNumber=shell.findChild<QSpinBox *>("settingsWarningNumber");
    auto *suppress=shell.findChild<QPushButton *>("settingsSuppressWarning");
    auto *unsuppress=shell.findChild<QPushButton *>("settingsUnsuppressWarning");
    auto *changeWarning=shell.findChild<QPushButton *>("settingsUpdateWarning");
    auto *removeWarning=shell.findChild<QPushButton *>("settingsRemoveWarning");
    auto *warningManual=shell.findChild<QPushButton *>("settingsWarningManual");
    auto *suppressed=shell.findChild<QLabel *>("settingsSuppressedWarnings");
    check(declStatus && settingsStatus && parameterTable && optimizing && delta && scale && setOptimization &&
          optimizationManual && tolerance && limit && applyTolerances && toleranceManual && limitManual &&
          warningTable && warningNumber && suppress && unsuppress && changeWarning && removeWarning && warningManual &&
          suppressed && parameterTable->columnCount()==4 && delta->accessibleName()=="Parameter pdelta" &&
          tolerance->accessibleName()=="Constraint tolerance" && warningNumber->accessibleName()=="Warning number",
          "the Declarations dock has the optimization row (Optimizing, pdelta, pscale, Set optimization, Manual; an "
          "Optimization column) and the Model settings dock the Tolerances and warnings group (constraint tolerance, "
          "scale limit, Apply tolerances, the warning line table, number, Suppress, Unsuppress, Change, Remove, "
          "manuals; accessible names)");
    int entries=0;
    auto entry=[&](auto gesture) {
        const int size=document.historySize(),cursor=document.historyCursor();
        gesture();
        const bool added=document.historyCursor()!=cursor || document.historySize()!=size;
        entries+=added;
        return added;
    };
    auto selectParameter=[&](const QString &name) {
        shell.declarationDock->raise();
        parameterTable->clearSelection();
        for(int row=0;row<parameterTable->rowCount();++row)
            if(parameterTable->item(row,0) && parameterTable->item(row,0)->text()==name) parameterTable->selectRow(row);
        QTest::qWait(10);
    };
    auto optimize=[&](const QString &name,bool on,const QString &d,const QString &s) {
        selectParameter(name);
        optimizing->setChecked(on); delta->setText(d); scale->setText(s);
        return entry([&] { click(setOptimization); });
    };
    auto tolerances=[&](const QString &t,const QString &l) {
        shell.settingsDock->raise();
        tolerance->setText(t); limit->setText(l);
        return entry([&] { click(applyTolerances); });
    };
    auto warningLine=[&](QPushButton *button,int number) {
        shell.settingsDock->raise();
        warningNumber->setValue(number);
        return entry([&] { click(button); });
    };
    auto selectWarning=[&](int row) {
        warningTable->clearSelection();
        warningTable->selectRow(row);
        QTest::qWait(10);
    };
    const auto plain=("parameter hh = 1.2\n"+QString::fromLatin1(liftBody)).toUtf8();
    const auto plainPath=evidence("lift-plain.fe");
    writePath(plainPath,plain);
    QString why;
    const bool opened=document.openSource(plain,plainPath,&why);
    shell.renderAuthor();
    bool gestures=opened;
    gestures&=optimize("hh",true,"0.001","0.5");
    gestures&=tolerances("1e-10","0.2");
    gestures&=warningLine(suppress,1639);
    // What the author refuses: a tolerance the engine replaces (2102) and an
    // expression that does not parse; no Author entry.
    const bool negative=!tolerances("-1","0.2");
    const auto negativeText=settingsStatus->text();
    const bool badDelta=!optimize("hh",true,"0.001*","0.5");
    const auto badDeltaText=declStatus->text();
    // Unsuppress and suppress again in the table, then remove both lines.
    shell.settingsDock->raise();
    tolerance->setText("1e-10");
    const bool effects=warningLine(unsuppress,1639) && warningLine(suppress,2021);
    const auto effectText=QStringList{warningTable->item(1,2)?warningTable->item(1,2)->text():QString(),
                                      suppressed->text()};
    selectWarning(2);
    const bool removedOne=entry([&] { click(removeWarning); });
    selectWarning(1);
    const bool removedTwo=entry([&] { click(removeWarning); });
    const auto &model=document.model();
    const bool typed=model.parameters.size()==1 && model.parameters[0].optimizing &&
                     model.parameters[0].delta=="0.001" && model.parameters[0].scale=="0.5" &&
                     model.settings.constraintTolerance=="1e-10" && model.settings.scaleLimit=="0.2" &&
                     model.warningControls.size()==1 && model.warningControls[0].suppress &&
                     model.warningControls[0].number==1639 && model.suppressedWarnings()==QVector<int>({1639});
    const auto built=document.source();
    const auto builtPath=evidence("lift-widgets.fe");
    writePath(builtPath,built);
    const auto builtText=QString::fromUtf8(built);
    const bool spelled=builtText.startsWith("suppress_warning 1639\n") &&
                       builtText.contains("optimizing_parameter hh = 1.2 pdelta = 0.001 pscale = 0.5\n") &&
                       builtText.contains("constraint_tolerance 1e-10\n") && builtText.contains("scale_limit 0.2\n");
    log<<"refusals: tolerance -1: "<<negativeText<<"; pdelta 0.001*: "<<badDeltaText<<'\n';
    log<<"warning table: "<<effectText.join(" | ")<<'\n';
    log<<"widgets: opened "<<opened<<" ("<<why<<"), gestures "<<gestures<<", typed "<<typed<<", entries "<<entries
       <<"; text:\n"<<builtText<<'\n';
    check(gestures && typed && spelled && entries==7 && effects && removedOne && removedTwo,
          QString("on lift-plain.fe hh is made optimizing with pdelta 0.001 and pscale 0.5 (Declarations), "
                  "constraint_tolerance 1e-10 and scale_limit 0.2 applied and warning 1639 suppressed (Model settings); "
                  "an unsuppress and a second suppress are added and removed again: %1 Author entries, typed in the "
                  "model and written as datafile lines, the warning line above every other (lift-widgets.fe)")
              .arg(entries));
    check(negative && negativeText.contains("2102") && badDelta && !badDeltaText.isEmpty() &&
          effectText.value(0).contains("printed again") && effectText.value(1).contains("2021"),
          "a constraint tolerance the engine replaces (-1, warning 2102) and a pdelta that does not parse are refused "
          "with no Author entry; the warning table states each line's effect and the list the engine holds");
    // The widget-built text, its canonical emission and the handwritten file.
    const QStringList liftReads={"hh","hh.pdelta","hh.pscale","hh.fixed","constraint_tolerance","scale_limit"};
    auto liftScript=readScript(liftReads);
    liftScript<<"r"<<"g 10"<<"printf \"21n g10hh %.17g\\n\", hh"<<"printf \"21n g10energy %.17g\\n\", total_energy"
              <<"g 5"<<"printf \"21n g15hh %.17g\\n\", hh"<<"printf \"21n g15energy %.17g\\n\", total_energy"<<warn;
    const auto hand=("suppress_warning 1639\n\noptimizing_parameter hh = 1.2 pdelta = 0.001 pscale = 0.5\n"
                     "constraint_tolerance 1e-10\nscale_limit 0.2\n"+QString::fromLatin1(liftBody)).toUtf8();
    const auto handPath=evidence("lift-handwritten.fe");
    writePath(handPath,hand);
    const auto canonicalPath=evidence("lift-widgets-canonical.fe");
    writePath(canonicalPath,model.emitCanonical().source);
    const auto handOut=cliOn("lift-handwritten",handPath,liftScript);
    const auto widgetOut=cliOn("lift-widgets",builtPath,liftScript);
    const auto canonicalOut=cliOn("lift-widgets-canonical",canonicalPath,liftScript);
    const auto plainOut=cliOn("lift-plain",plainPath,liftScript);
    const auto handValues=marked(handOut),widgetValues=marked(widgetOut),canonicalValues=marked(canonicalOut),
               plainValues=marked(plainOut);
    QStringList table{"value\twidgets\tcanonical\thandwritten\tplain (hh fixed, defaults)"};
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
          QString("the widget-built fixture, its canonical emission and the handwritten file print the same hh, pdelta, "
                  "pscale, fixed flag, constraint_tolerance, scale_limit and energy, and evolve identically (hh and "
                  "energy after r, g 10 and g 5 more: hh moves from 1.2 to %1, while the plain file's fixed hh stays); "
                  "WARNING 1639 is silent in all three and printed for the plain file: %2/%3 identical "
                  "(lift-values.txt)").arg(handValues.value("g15hh")).arg(identical).arg(handValues.size()));
    // Kept text: pdelta, tolerance and warning number edits are byte patches.
    {
        const auto before=document.source();
        const bool changedDelta=optimize("hh",true,"0.002","0.5");
        auto expected=before; expected.replace("pdelta = 0.001","pdelta = 0.002");
        const bool exactDelta=changedDelta && document.source()==expected;
        const bool changedTolerance=tolerances("1e-11","0.2");
        expected.replace("constraint_tolerance 1e-10","constraint_tolerance 1e-11");
        const bool exactTolerance=changedTolerance && document.source()==expected;
        selectWarning(0);
        warningNumber->setValue(1640);
        const bool changedNumber=entry([&] { click(changeWarning); });
        expected.replace("suppress_warning 1639","suppress_warning 1640");
        const bool exactNumber=changedNumber && document.source()==expected;
        const bool cleared=tolerances("","0.2");
        expected.replace("constraint_tolerance 1e-11\n","");
        const bool exactCleared=cleared && document.source()==expected;
        selectWarning(0);
        const bool removed=entry([&] { click(removeWarning); });
        const auto afterRemove=QString::fromUtf8(document.source());
        const bool exactRemove=removed && !afterRemove.contains("suppress_warning") &&
                               afterRemove.contains("optimizing_parameter hh = 1.2 pdelta = 0.002 pscale = 0.5");
        const bool fixedAgain=optimize("hh",false,"0.002","0.5");
        const bool exactFixed=fixedAgain && document.source().contains("\nparameter hh = 1.2 pdelta = 0.002 pscale = 0.5");
        auto *undo=shell.findChild<QPushButton *>("authorUndo");
        shell.authorDock->raise();
        for(int k=0;k<6;++k) click(undo);
        log<<"kept text: delta "<<exactDelta<<" tolerance "<<exactTolerance<<" number "<<exactNumber<<" cleared "
           <<exactCleared<<" remove "<<exactRemove<<" fixed "<<exactFixed<<'\n';
        if(!exactFixed) log<<"after fixed:\n"<<document.source()<<'\n';
        check(exactDelta && exactTolerance && exactNumber && exactCleared && exactRemove && exactFixed &&
              document.source()==before,
              "kept text: a pdelta, a constraint tolerance and a warning number change only their bytes, an emptied "
              "tolerance takes its line, Remove takes the warning line, Optimizing off changes only the keyword "
              "(optimizing_parameter -> parameter), and six Undos restore the text byte for byte");
    }

    // Apply: the active engine prints the handwritten file's values.
    const auto generation=active.stateGeneration;
    shell.authorDock->raise();
    click(shell.findChild<QPushButton *>("authorApply"));
    const bool applied=wait([&] { return shell.authorValidation==nullptr && active.stateGeneration>generation &&
                                         active.ready && active.haveState; },120000) && document.appliedMatchesDocument();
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
          QString("Apply loads the widget-built fixture into the active simulation, and the active engine prints the "
                  "handwritten file's hh, pdelta, pscale, fixed flag, tolerances and energy: %1/%2 identical")
              .arg(activeSame).arg(readCommands.size()));

    // ---- 3. a fixed quantity's target tolerance, set with the Quantities dock ------------------
    {
        const auto plainQuantity=QString::fromLatin1(quantityCube).arg("").toUtf8();
        const auto handQuantity=QString::fromLatin1(quantityCube).arg(" tolerance 1e-6").toUtf8();
        const auto plainQuantityPath=evidence("quantity-plain.fe"),handQuantityPath=evidence("quantity-handwritten.fe");
        writePath(plainQuantityPath,plainQuantity);
        writePath(handQuantityPath,handQuantity);
        const bool openedQuantity=document.openSource(plainQuantity,plainQuantityPath,&why);
        shell.renderAuthor();
        shell.quantityDock->raise();
        auto *quantityTable=shell.findChild<QTableWidget *>("quantityTable");
        auto *quantityTolerance=shell.findChild<QLineEdit *>("quantityTolerance");
        auto *quantityUpdate=shell.findChild<QPushButton *>("quantityUpdate");
        bool set=openedQuantity && quantityTable && quantityTolerance && quantityUpdate && quantityTable->rowCount()==1;
        if(set) {
            quantityTable->clearSelection();
            quantityTable->selectRow(0);
            QTest::qWait(10);
            quantityTolerance->setText("-1");
            const bool refused=!entry([&] { click(quantityUpdate); });
            quantityTolerance->setText("1e-6");
            set&=refused && entry([&] { click(quantityUpdate); });
        }
        const auto builtQuantity=document.source();
        const auto builtQuantityPath=evidence("quantity-widgets.fe");
        writePath(builtQuantityPath,builtQuantity);
        const QStringList script={"printf \"21n tolerance %.17g\\n\", cvol.tolerance",
                                  "printf \"21n target %.17g\\n\", cvol.target","g 5",
                                  "printf \"21n value %.17g\\n\", cvol.value",
                                  "printf \"21n energy %.17g\\n\", total_energy"};
        const auto handQ=marked(cliOn("quantity-handwritten",handQuantityPath,script));
        const auto widgetQ=marked(cliOn("quantity-widgets",builtQuantityPath,script));
        const auto plainQ=marked(cliOn("quantity-plain",plainQuantityPath,script));
        log<<"quantity: widgets "<<QStringList(widgetQ.values()).join(" ")<<"; handwritten "
           <<QStringList(handQ.values()).join(" ")<<"; plain "<<QStringList(plainQ.values()).join(" ")<<'\n';
        check(set && builtQuantity==handQuantity && handQ.size()==4 && widgetQ==handQ &&
              handQ.value("tolerance").toDouble()==1e-6 && plainQ.value("tolerance").toDouble()<0,
              "a fixed quantity's target tolerance: the Quantities dock refuses -1 and sets 1e-6 on cvol as one Author "
              "entry, the kept text becomes the handwritten file byte for byte, and the CLI prints the same "
              "tolerance (1e-06; unset it reads "+plainQ.value("tolerance")+", the target_tolerance default applies), "
              "target, value and energy after g 5 (quantity-*.fe)");
    }

    // ---- 4. the manual, JSON and the corpus ----------------------------------------------------
    {
        const auto datafile=QString::fromLatin1(readPath("doc/datafile.htm"));
        auto reaches=[&](QPushButton *button,const QString &anchor) {
            const QUrl url(button->property("manualUrl").toString());
            return url.isLocalFile() && QFileInfo(url.toLocalFile()).fileName()=="datafile.htm" &&
                   url.fragment()==anchor && datafile.contains("<a name=\""+anchor+"\">");
        };
        check(reaches(optimizationManual,"optimizing_parameter") && reaches(toleranceManual,"constraint_tolerance decl") &&
              reaches(limitManual,"scale_limit") && reaches(warningManual,"suppress_warning"),
              "the manual buttons reach doc/datafile.htm#optimizing_parameter, #constraint_tolerance decl, "
              "#scale_limit and #suppress_warning");
    }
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

    shell.declarationDock->raise();
    QTest::qWait(100);
    check(shell.declarationDock->grab().save(evidence("21n-declarations.png")),"Declarations dock screenshot saved");
    shell.settingsDock->raise();
    if(auto *scroll=qobject_cast<QScrollArea *>(shell.settingsDock->widget())) scroll->ensureWidgetVisible(warningTable);
    QTest::qWait(100);
    check(shell.settingsDock->grab().save(evidence("21n-settings.png")),"Model settings dock screenshot saved");
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
