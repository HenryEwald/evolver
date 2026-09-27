// 21p gate: named quantity and method closure.
//
// Through the real Quantities and Model settings docks, the active engine and
// the plain CLI (bin/evolver.exe -p1):
//   1. the method browser is reconciled row by row with src/quantity.c
//      basic_gen_methods[], read at run time, now with each row's gradient
//      and Hessian (generate_method_catalog.py --check too);
//   2. every method of the knot, curvature and elastic families is loaded
//      on the CLI in a soap-film cube, a string loop, the cube without the
//      extra attributes the elastic methods need, and after `M 2`; the
//      author document refuses exactly the combinations the engine refuses
//      (a load refusal, or error 1578 at the first iteration);
//   3. the rules of `function`, `lagrange_multiplier`, `element_modulus`,
//      the default method names and hessian_special_normal_vector are
//      measured live, and each accepted probe's canonical emission reports
//      the same values;
//   4. a compound quantity, a starting Lagrange multiplier and an element
//      modulus authored with the widgets (the function from the Expression
//      builder), and the default method names and special normal set with
//      the Model settings dock, report the handwritten fixtures' values and
//      evolve identically; kept text takes each change as a byte patch; Apply
//      loads the compound model into the active engine;
//   5. manual links, the author JSON and the sample corpus.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "authoring/methodcatalog.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "expressions.h"
#include "modelsettings.h"
#include "quantities.h"
#include "shell.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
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
using namespace Authoring::Expressions;

namespace {

// A unit cube of area 6 (soapfilm); FACETVALUE1 and FACETVALUE5 mark where a
// fixture puts facet values.
const char *cubeBody=
    "vertices\n"
    "1  0.0 0.0 0.0\n2  1.0 0.0 0.0\n3  1.0 1.0 0.0\n4  0.0 1.0 0.0\n"
    "5  0.0 0.0 1.0\n6  1.0 0.0 1.0\n7  1.0 1.0 1.0\n8  0.0 1.0 1.0\n"
    "edges\n"
    "1   1 2\n2   2 3\n3   3 4\n4   4 1\n5   5 6\n6   6 7\n7   7 8\n8   8 5\n"
    "9   1 5\n10  2 6\n11  3 7\n12  4 8\n"
    "faces\n"
    "1   1 10 -5  -9 FACETVALUE1\n2   2 11 -6 -10\n3   3 12 -7 -11\n4   4  9 -8 -12\n5   5  6  7   8 FACETVALUE5\n"
    "6  -4 -3 -2  -1\n"
    "bodies\n"
    "1   1 2 3 4 5 6 volume 1\n";

QString cube(const QString &one=QString(),const QString &five=QString())
{
    return QString::fromLatin1(cubeBody).replace(" FACETVALUE1",one.isEmpty()?QString():" "+one)
                                        .replace(" FACETVALUE5",five.isEmpty()?QString():" "+five);
}

// A closed string loop in R^3 (no facets).
const char *loopHead="string\nspace_dimension 3\n";
const char *loopBody=
    "vertices\n1  1 0 0\n2  0 1 0.1\n3  -1 0 0\n4  0 -1 -0.1\n5  0.7 0.7 0.3\n"
    "edges\n1 1 5\n2 5 2\n3 2 3\n4 3 4\n5 4 1\n";

// The extra attributes the elastic and marked-string methods look up.
const char *familyAttributes=
    "define facet attribute poisson_ratio real\ndefine facet attribute form_factors real[3]\n"
    "define facet attribute elastic_coeff real[6]\ndefine facet attribute elastic_basis real[2][2]\n"
    "define facet attribute SVK_lambda real\ndefine facet attribute SVK_mu real\n"
    "define facet attribute SVK_alpha real\ndefine facet attribute SVK_theta real\n"
    "define facet attribute neo_lambda real\ndefine facet attribute neo_mu real\n"
    "define edge attribute sqcurve_string_mark integer\n";

struct Probe {
    QString name;
    QString header;            // lines before the body
    bool accept=false;         // the author document takes it
    bool loads=false;          // the engine loads it
    QStringList values;        // expressions printed after loading
    QString refusal;           // substring of the author's first refusal
    QString note;
    QString one,five;          // facet values of the cube
    QStringList after;         // commands before the values
};

// Lines `21p <label> <value>`.
QMap<QString,QString> marked(const QByteArray &bytes)
{
    QMap<QString,QString> values;
    static const QRegularExpression mark(
        "21p (\\w+) ([-+]?(?:[0-9]+\\.?[0-9]*|\\.[0-9]+)(?:[eE][-+]?[0-9]+)?|-?nan|-?inf)");
    for(auto it=mark.globalMatch(QString::fromUtf8(bytes));it.hasNext();) {
        const auto m=it.next();
        values.insert(m.captured(1),m.captured(2));
    }
    return values;
}

QStringList printScript(const QStringList &expressions,const QString &prefix=QString("v"))
{
    QStringList script;
    for(int i=0;i<expressions.size();++i)
        script<<QString("printf \"21p %1%2 %.17g\\n\", %3").arg(prefix).arg(i).arg(expressions[i]);
    return script;
}

// The lines of a dump's header that name a default method or the normal.
QStringList dumpedDefaults(const QByteArray &dump)
{
    QStringList found;
    bool normal=false;
    for(const auto &raw: QString::fromUtf8(dump).split('\n')) {
        const auto text=raw.trimmed();
        if(text.startsWith("length_method_name") || text.startsWith("area_method_name") ||
           text.startsWith("volume_method_name")) found<<text;
        if(text=="hessian_special_normal_vector") { normal=true; found<<text; continue; }
        if(normal) { if(text.isEmpty()) normal=false; else found<<text; }
    }
    return found;
}

// basic_gen_methods[] as src/quantity.c states it, with gradient and Hessian.
struct SourceRow { QString name,element; QStringList needs,specs; bool gradient=true,hessian=true; };
QVector<SourceRow> sourceRows(QByteArray text)
{
    QString s=QString::fromLatin1(text);
    s.remove(QRegularExpression("/\\*.*?\\*/",QRegularExpression::DotMatchesEverythingOption));
    s.remove(QRegularExpression("//[^\\n]*"));
    const int start=s.indexOf("basic_gen_methods[] =");
    const int open=s.indexOf('{',start),close=s.indexOf("};",start);
    const auto body=s.mid(open+1,close-open-1);
    QVector<SourceRow> rows;
    static const QRegularExpression row("\\{\\s*\"([^\"]+)\"([^{}]*)\\}");
    auto flags=[](const QString &value) {
        QStringList out;
        for(const auto &f: value.split(QRegularExpression("[|\\s]+"),Qt::SkipEmptyParts))
            if(f!="0" && f!="NOSPEC") out<<f;
        return out;
    };
    for(auto it=row.globalMatch(body);it.hasNext();) {
        const auto m=it.next();
        auto fields=m.captured(2).split(',');
        for(auto &f: fields) f=f.trimmed();
        fields.removeFirst();
        SourceRow r;
        r.name=m.captured(1); r.element=fields.value(0).toLower();
        r.needs=flags(fields.value(1)); r.specs=flags(fields.value(2));
        r.gradient=fields.value(5)!="null_q_grad" && fields.value(5)!="NULL";
        r.hessian=fields.value(6)!="null_q_hess" && fields.value(6)!="NULL";
        rows<<r;
    }
    return rows;
}

}

int verifyQuantityMethods(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    for(const auto &sub: {"cli","probes","dumps","family"}) {
        QDir(evidence(sub)).removeRecursively();
        QDir().mkpath(evidence(sub));
    }
    const auto evolverPath=QDir::toNativeSeparators(root.filePath("fe"))+";"+QDir::toNativeSeparators(root.filePath("doc"));
    auto cliOn=[&](const QString &name,const QString &datafile,const QStringList &commands,bool keep=true,
                   int timeout=120000) {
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
        bool finished=process.waitForFinished(timeout);
        if(!finished) { process.kill(); process.waitForFinished(5000); }
        auto out=process.readAll();
        if(!finished) out+="\n[killed after "+QByteArray::number(timeout/1000)+" s]\n";
        if(keep) writePath(evidence("cli/"+name+".txt"),out+"\n[exit code "+QByteArray::number(process.exitCode())+"]\n");
        return out;
    };
    auto enginePath=[](const QString &path) { return QDir::fromNativeSeparators(path); };
    // The CLI's report of a file: printed values and the dumped defaults.
    struct Report { QMap<QString,QString> values; QStringList dumped; QByteArray out; };
    auto reportOf=[&](const QString &name,const QString &path,const QStringList &values,const QStringList &before={},
                      const QStringList &after={}) {
        Report r;
        const auto dumpPath=evidence("dumps/"+name+".dmp");
        QFile::remove(dumpPath);
        r.out=cliOn(name,path,before+printScript(values)+QStringList{"dump \""+enginePath(dumpPath)+"\""}+after);
        r.values=marked(r.out);
        r.dumped=dumpedDefaults(readPath(dumpPath));
        return r;
    };
    static const QStringList rows={"data.quantities","data.methods","data.method_defaults"};
    auto rowRegions=[&](const SourceDocument &imported,const QByteArray &bytes) {
        QStringList found;
        for(const auto &r: imported.opaqueRegions()) if(rows.contains(r.coverageId))
            found<<r.coverageId+": "+QString::fromUtf8(bytes.mid(r.source.byteBegin,r.source.byteEnd-r.source.byteBegin)).simplified();
        return found;
    };
    // Every author refusal of an imported text: import issues and errors.
    auto refusals=[&](const SourceDocument &imported) {
        QStringList errors;
        for(const auto &x: imported.diagnostics()) errors<<x.message;
        for(const auto &x: imported.document().validate()) if(x.severity==Diagnostic::Error) errors<<x.message;
        return errors;
    };

    // ---- 0. prerequisite and the active simulation ----------------------------------------
    check(readPath("planning/gui/validation/21o-evolution-settings/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21o gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    // ---- 1. the method browser against basic_gen_methods[] --------------------------------
    shell.setAuthorMode(true);
    auto &document=*shell.authorDocument;
    auto *panel=shell.quantityPanel;
    auto *settingsPanel=shell.settingsPanel;
    auto *builder=shell.expressionPanel;
    {
        const auto engineRows=sourceRows(readPath("src/quantity.c"));
        const auto &catalog=methodCatalog();
        QStringList differ;
        for(int i=0;i<qMax(engineRows.size(),int(catalog.size()));++i) {
            auto text=[](const QString &name,const QString &element,const QStringList &needs,const QStringList &specs,
                         bool gradient,bool hessian) {
                return name+"/"+element+"/"+needs.join('|')+"/"+specs.join('|')+"/"+(gradient?"grad":"nograd")+"/"+
                       (hessian?"hess":"nohess");
            };
            const auto a=i<engineRows.size()?text(engineRows[i].name,engineRows[i].element,engineRows[i].needs,
                engineRows[i].specs,engineRows[i].gradient,engineRows[i].hessian):QString("<none>");
            const auto b=i<catalog.size()?text(catalog[i].name,catalog[i].element,catalog[i].needs,catalog[i].specs,
                catalog[i].gradient,catalog[i].hessian):QString("<none>");
            if(a!=b) differ<<a+" || "+b;
        }
        QStringList noGradient,noHessian;
        for(const auto &m: catalog) {
            if(m.name.trimmed().isEmpty()) continue;
            if(!m.gradient) noGradient<<m.name;
            if(!m.hessian) noHessian<<m.name;
        }
        log<<"no gradient ("<<noGradient.size()<<"): "<<noGradient.join(", ")<<'\n';
        log<<"no Hessian ("<<noHessian.size()<<"): "<<noHessian.join(", ")<<'\n';
        QProcess generator;
        generator.setWorkingDirectory(root.absolutePath());
        generator.start("py",{"-3","gui/authoring/generate_method_catalog.py","--check"});
        const bool generated=generator.waitForFinished(60000) && generator.exitCode()==0;
        const auto generatorOut=QString::fromUtf8(generator.readAll()).trimmed();
        check(differ.isEmpty() && engineRows.size()==catalog.size() && generated,
              QString("the method browser's %1 rows equal src/quantity.c basic_gen_methods[] read now: name, element, "
                      "NEED_* and SPEC_* flags, and whether the gradient and Hessian are real functions (%2 without a "
                      "gradient, %3 without a Hessian); generate_method_catalog.py --check: %4%5")
                  .arg(catalog.size()).arg(noGradient.size()).arg(noHessian.size()).arg(generatorOut)
                  .arg(differ.isEmpty()?QString():"; differ: "+differ.join(" | ")));
        shell.quantityDock->raise();
        panel->methodFilter->setText("twist"); QTest::qWait(10);
        panel->methodList->setCurrentRow(0); QTest::qWait(10);
        const auto twist=panel->methodDetail->text();
        panel->methodFilter->setText("linear_elastic"); QTest::qWait(10);
        panel->methodList->setCurrentRow(0); QTest::qWait(10);
        const auto elastic=panel->methodDetail->text();
        panel->methodFilter->clear(); QTest::qWait(10);
        log<<"browser detail twist: "<<twist<<"\nbrowser detail linear_elastic: "<<elastic<<'\n';
        check(twist.contains("knot family") && twist.contains("no gradient") && twist.contains("1578") &&
              elastic.contains("elastic family") && elastic.contains("poisson_ratio") &&
              elastic.contains("form_factors real[3]") && elastic.contains("linear model only") &&
              familyMethods().size()==74,
              "the browser states each family method's needs: twist (knot family) has no gradient, info_only only "
              "(error 1578); linear_elastic (elastic family) needs the facet attributes poisson_ratio and "
              "form_factors real[3] and the linear model; 74 methods have family notes");
    }

    // ---- 2. the knot, curvature and elastic families on the CLI --------------------------
    {
        QStringList table{"method\tfamily\tmodel\tengine\tauthor\tagree\tengine errors\tauthor refusal"};
        int agree=0,total=0;
        QStringList differ;
        static const QRegularExpression errorNumber("(?:ERROR|WARNING) ([0-9]+)");
        auto engineErrors=[&](const QByteArray &out) {
            QStringList numbers;
            for(auto it=errorNumber.globalMatch(QString::fromUtf8(out));it.hasNext();) {
                const auto n=it.next().captured(0);
                if(!numbers.contains(n)) numbers<<n;
            }
            return numbers.join(" ");
        };
        // Every probe file first; the CLI runs them eight at a time.
        struct Job { QString method,model,name,path,text; QStringList script; int timeout=120000; QByteArray out; };
        QVector<Job> jobs;
        for(const auto &method: familyMethods()) {
            QStringList models={"film","string","quadratic"};
            if(!methodNotes(method).attributes.isEmpty()) models<<"film-bare";
            for(const auto &model: models) {
                const bool string=model=="string";
                const bool quadratic=model=="quadratic";
                Job job;
                job.method=method; job.model=model; job.name=method+"-"+model;
                job.text=QString(string?loopHead:"")+(model=="film-bare"?QString():QString::fromLatin1(familyAttributes))+
                         "quantity qq "+(quadratic?"info_only":"energy")+" method "+method+" global\n"+
                         (string?QString::fromLatin1(loopBody):cube());
                job.path=evidence("family/"+job.name+".fe");
                writePath(job.path,job.text.toUtf8());
                job.script=quadratic?QStringList{"M 2","printf \"21p v0 %.17g\\n\", qq.value"}:
                                     QStringList{"printf \"21p v0 %.17g\\n\", qq.value","g 1"};
                // Measured: three knot normalizers compute for minutes in the
                // quadratic model, so a conversion probe stops after 20 s.
                if(quadratic) job.timeout=20000;
                jobs<<job;
            }
        }
        {
            auto environment=QProcessEnvironment::systemEnvironment();
            environment.insert("EVOLVERPATH",evolverPath);
            struct Running { int job; QProcess *process; QElapsedTimer clock; };
            QVector<Running> running;
            int next=0;
            while(next<jobs.size() || !running.isEmpty()) {
                while(next<jobs.size() && running.size()<8) {
                    auto *process=new QProcess;
                    process->setProcessEnvironment(environment);
                    process->setProcessChannelMode(QProcess::MergedChannels);
                    process->setWorkingDirectory(root.absolutePath());
                    process->start(root.filePath("bin/evolver.exe"),{"-p1",jobs[next].path});
                    process->write((jobs[next].script.join('\n')+"\nq\nq\n").toUtf8());
                    process->closeWriteChannel();
                    Running r{next++,process,{}};
                    r.clock.start();
                    running<<r;
                }
                QTest::qWait(20);
                for(int k=running.size()-1;k>=0;--k) {
                    auto &r=running[k];
                    const bool done=r.process->state()==QProcess::NotRunning;
                    const bool late=!done && r.clock.elapsed()>jobs[r.job].timeout;
                    if(!done && !late) continue;
                    if(late) { r.process->kill(); r.process->waitForFinished(5000); }
                    jobs[r.job].out=r.process->readAll();
                    if(late) jobs[r.job].out+="\n[killed after "+QByteArray::number(jobs[r.job].timeout/1000)+" s]\n";
                    delete r.process;
                    running.removeAt(k);
                }
            }
        }
        QHash<QString,bool> filmLoads;
        for(const auto &job: jobs) if(job.model=="film") filmLoads.insert(job.method,marked(job.out).contains("v0"));
        for(const auto &job: jobs) {
            const auto notes=methodNotes(job.method);
            const bool quadratic=job.model=="quadratic";
            // A conversion probe counts only the conversion's own errors, so a
            // method the film probe cannot load is counted there only.
            if(quadratic && !filmLoads.value(job.method)) continue;
            const bool engineRefuses=quadratic?QString::fromUtf8(job.out).contains(QRegularExpression("ERROR [0-9]+")):
                                               !marked(job.out).contains("v0") || job.out.contains("ERROR 1578");
            auto imported=SourceDocument::importRoot(job.text.toUtf8(),job.path);
            QStringList authorErrors;
            ModelDocument model=imported.document();
            if(quadratic) model.settings.order="quadratic";
            const auto quantityId=model.quantities.isEmpty()?AuthorId():model.quantities[0].authorId;
            for(const auto &x: imported.diagnostics()) authorErrors<<x.message;
            for(const auto &x: model.validate())
                if(x.severity==Diagnostic::Error && x.authorId==quantityId &&
                   (!quadratic || x.message.contains("linear model"))) authorErrors<<x.message;
            const bool authorRefuses=!authorErrors.isEmpty();
            const bool ok=authorRefuses==engineRefuses;
            agree+=ok; ++total;
            if(!ok) differ<<job.name;
            if(!ok || engineRefuses || job.out.contains("[killed"))
                writePath(evidence("cli/family-"+job.name+".txt"),job.out);
            table<<job.method+"\t"+notes.family+"\t"+job.model+"\t"+(engineRefuses?"refuses":"takes")+"\t"+
                   (authorRefuses?"refuses":"takes")+"\t"+(ok?"yes":"NO")+"\t"+engineErrors(job.out)+
                   (job.out.contains("[killed")?" (killed after 20 s)":"")+"\t"+authorErrors.value(0).left(200);
        }
        writePath(evidence("family-probes.txt"),(table.join('\n')+"\n").toUtf8());
        check(agree==total && total>=200,
              QString("every knot, curvature and elastic method in a soap-film cube, a string loop, the cube without "
                      "the extra attributes it needs and after M 2: the author document refuses exactly what the "
                      "engine refuses (a load refusal, error 1578 at the first iteration, or the conversion's error): "
                      "%1/%2 agree, measured live on the CLI (family-probes.txt)%3").arg(agree).arg(total)
                  .arg(differ.isEmpty()?QString():"; differ: "+differ.join(" ")));
    }

    // ---- 3. the reader's rules, measured live, against the author document ----------------
    const QString mi="method_instance qa method facet_scalar_integral global\nscalar_integrand: x^2\n"
                     "method_instance qb method facet_scalar_integral global\nscalar_integrand: y\n";
    const QStringList fv={"foo.value","total_energy"};
    const QStringList lv={"foo.value","foo.pressure","total_energy"};
    const QStringList dv={"total_energy","total_area","body[1].volume"};
    const QStringList nv={"vertex[7].vertexnormal[1]","vertex[7].vertexnormal[2]","vertex[7].vertexnormal[3]"};
    const QStringList normalOn={"hessian_special_normal on"};
    QVector<Probe> probes={
        {"function",mi+"quantity foo energy function qa.value^3\n",true,true,fv,{},"a compound quantity"},
        {"function_modulus",mi+"quantity foo energy function qa.value^3 modulus 2\n",true,true,fv,{},""},
        {"function_parameter","parameter pp = 3\n"+mi+"quantity foo energy function qa.value*pp + qb.value\n",true,true,
         fv,{},"parameters are read"},
        {"function_continued",mi+"quantity foo energy function qa.value +\n  qb.value\n",true,true,fv,{},
         "an incomplete line continues"},
        {"function_quantity",mi+"quantity bar info_only method facet_area global\nquantity foo energy function "
         "qa.value + bar.value\n",true,true,fv,{},"a quantity above it"},
        {"function_math",mi+"quantity foo energy function sin(qa.value)\n",true,true,fv,{},""},
        {"function_fixed",mi+"quantity foo fixed = 1 function qa.value\n",true,true,fv,{},""},
        {"function_formula",mi+"quantity foo energy formula qa.value^3\n",true,true,fv,{},"the formula spelling"},
        {"function_settings",mi+"quantity foo energy function qa.value tolerance 0.1 volconst 2 "
         "lagrange_multiplier 3\n",true,true,lv,{},"the function ends at the next keyword"},
        {"function_and_method",mi+"quantity foo energy method facet_area function qa.value^3\n",false,false,fv,
         "1737",""},
        {"method_after_function",mi+"quantity foo energy function qa.value^3 method facet_area\n",false,false,fv,
         "1737",""},
        {"function_forward","quantity foo energy function qa.value^3\n"+mi,false,false,fv,"2381",
         "a forward reference"},
        {"function_coordinate",mi+"quantity foo energy function qa.value^3 + 2*x\n",false,false,fv,"1447",""},
        {"function_empty",mi+"quantity foo energy function\n",false,false,fv,"1741",""},
        {"lagrange_fixed","quantity foo fixed = 1 method facet_scalar_integral global scalar_integrand: x^2 "
         "lagrange_multiplier 2.5\n",true,true,lv,{},"the starting multiplier"},
        {"lagrange_expression","parameter pp = 2\nquantity foo fixed = 6 method facet_area global lagrange_multiplier "
         "pp*2\n",true,true,lv,{},""},
        {"lagrange_negative","quantity foo fixed = 6 method facet_area global lagrange_multiplier -1\n",true,true,lv,{},
         ""},
        {"lagrange_energy","quantity foo energy method facet_area global lagrange_multiplier 2.5\n",true,true,lv,{},
         "taken, unused, not dumped: a warning"},
        {"lagrange_conserved","quantity foo conserved method facet_area global lagrange_multiplier 3\n",true,true,lv,{},
         ""},
        {"lagrange_missing","quantity foo fixed = 6 lagrange_multiplier\nmethod facet_area global\n",false,false,lv,
         "2126",""},
        {"element_modulus","define facet attribute mymod real\nquantity foo energy method facet_area global "
         "element_modulus mymod\n",true,true,fv,{},"",{"mymod 2"},{"mymod 0.5"}},
        {"element_modulus_instance","define facet attribute mymod real\nmethod_instance mi method facet_area "
         "element_modulus mymod global\nquantity foo energy method mi\n",true,true,fv,{},"",{"mymod 2"},{"mymod 0.5"}},
        {"element_modulus_modulus","define facet attribute mymod real\nquantity foo energy method facet_area global "
         "element_modulus mymod modulus 3\n",true,true,fv,{},"",{"mymod 2"},{"mymod 0.5"}},
        {"element_modulus_edge","define edge attribute mymod real\nquantity foo energy method facet_area global "
         "element_modulus mymod\n",false,false,fv,"2124",""},
        {"element_modulus_integer","define facet attribute mymod integer\nquantity foo energy method facet_area global "
         "element_modulus mymod\n",false,false,fv,"2125",""},
        {"element_modulus_undeclared","quantity foo energy method facet_area global element_modulus mymod\n",false,
         false,fv,"2123",""},
        {"element_modulus_array","define facet attribute mymod real[2]\nquantity foo energy method facet_area global "
         "element_modulus mymod\n",false,false,fv,"2123",""},
        {"element_modulus_below","quantity foo energy method facet_area global element_modulus mymod\n"
         "define facet attribute mymod real\n",false,false,fv,"2123","declared below"},
        {"area_method","area_method_name \"facet_area\"\n",true,true,dv,{},""},
        {"area_null","area_method_name \"null_area\"\n",true,true,dv,{},""},
        {"area_case","area_method_name \"FACET_AREA\"\n",true,true,dv,{},"stricmp"},
        {"area_instance","method_instance myarea method facet_area modulus 2\narea_method_name \"myarea\"\n",true,true,
         dv,{},"an instance name first"},
        {"volume_length","volume_method_name \"facet_volume\"\nlength_method_name \"edge_length\"\n",true,true,
         dv+QStringList{"default_length.value"},{},"length is info_only in a soap film"},
        {"area_unknown","area_method_name \"no_such\"\n",false,false,dv,"1559",""},
        {"area_unquoted","area_method_name facet_area\n",false,false,dv,"2590",""},
        {"area_edge_method","area_method_name \"edge_area\"\n",false,true,dv,"edge method",
         "loads with area 0: a silent misreading"},
        {"area_twice","area_method_name \"facet_area\"\narea_method_name \"null_area\"\n",false,true,dv,"twice",
         "the last one wins"},
        {"normal","hessian_special_normal_vector\nc1: x\nc2: y\nc3: z+1\n",true,true,nv,{},"",{},{},normalOn},
        {"normal_no_colon","hessian_special_normal_vector\nc1 x\nc2 y\nc3 z\n",true,true,nv,{},"",{},{},normalOn},
        {"normal_case","HESSIAN_SPECIAL_NORMAL_VECTOR\nC1: 1\nC2: 0\nC3: 0\n",true,true,nv,{},"",{},{},normalOn},
        {"normal_one_line","hessian_special_normal_vector c1: 1 c2: 0 c3: 0\n",true,true,nv,{},"",{},{},normalOn},
        {"normal_parameter","parameter pp = 2\nhessian_special_normal_vector\nc1: pp*x\nc2: 0\nc3: 0\n",true,true,nv,{},
         "",{},{},normalOn},
        {"normal_missing","hessian_special_normal_vector\nc1: 1\nc2: 0\n",false,true,nv,"1253","",{},{},normalOn},
        {"normal_order","hessian_special_normal_vector\nc1: 1\nc3: 0\nc2: 0\n",false,false,nv,"1106","",{},{},normalOn},
        {"normal_extra","hessian_special_normal_vector\nc1: 1\nc2: 0\nc3: 0\nc4: 0\n",false,false,nv,"1106","",{},{},
         normalOn},
        {"normal_empty","hessian_special_normal_vector\nc1:\nc2: 0\nc3: 0\n",false,false,nv,"2095","",{},{},normalOn},
        {"normal_twice","hessian_special_normal_vector\nc1: x\nc2: y\nc3: z\nhessian_special_normal_vector\nc1: 1\n"
         "c2: 1\nc3: 1\n",false,true,nv,"twice","the last block wins",{},{},normalOn},
    };
    {
        int agree=0,emitted=0,emittedSame=0;
        QStringList table,differ,emitDiffer;
        for(const auto &p: probes) {
            const auto text=p.header+cube(p.one,p.five);
            const auto path=evidence("probes/"+p.name+".fe");
            writePath(path,text.toUtf8());
            const auto engine=reportOf("probe-"+p.name,path,p.values,{},{});
            const auto engineAfter=p.after.isEmpty()?engine:reportOf("probe-"+p.name+"-after",path,p.values,p.after);
            const bool loaded=engine.values.size()==p.values.size();
            const auto imported=SourceDocument::importRoot(text.toUtf8(),path);
            const auto errors=refusals(imported);
            const bool opaque=!rowRegions(imported,text.toUtf8()).isEmpty();
            const bool accepted=imported.currentTextValid() && errors.isEmpty() && imported.opaqueRegions().isEmpty();
            const bool refusalOk=p.accept || errors.join(" | ").contains(p.refusal);
            // A refused probe may keep its unread lines as source; an accepted one never.
            const bool ok=loaded==p.loads && accepted==p.accept && refusalOk && (!p.accept || !opaque);
            QString emitNote;
            if(accepted) {
                ++emitted;
                const auto canonical=imported.document().emitCanonical().source;
                const auto emittedPath=evidence("probes/"+p.name+"-canonical.fe");
                writePath(emittedPath,canonical);
                const auto again=reportOf("probe-"+p.name+"-canonical",emittedPath,p.values);
                const auto againAfter=p.after.isEmpty()?again:
                    reportOf("probe-"+p.name+"-canonical-after",emittedPath,p.values,p.after);
                const bool reported=again.values==engine.values && again.dumped==engine.dumped &&
                                    againAfter.values==engineAfter.values && !engine.values.isEmpty();
                emittedSame+=reported;
                if(!reported) emitDiffer<<p.name;
                emitNote=reported?"canonical emission reports the same":"canonical emission DIFFERS";
            }
            agree+=ok;
            if(!ok) differ<<p.name;
            QStringList read;
            for(int i=0;i<p.values.size();++i) read<<p.values[i]+"="+engineAfter.values.value("v"+QString::number(i));
            QStringList warnings;
            for(const auto &x: imported.document().validate()) if(x.severity==Diagnostic::Warning) warnings<<x.message;
            table<<p.name+"\tauthor "+(accepted?"accepts":"refuses")+"\t"+(loaded?"loads":"not loaded")+"\t"+
                   (loaded?read.join(" "):QString())+"\tdump ["+engine.dumped.join("; ")+"]\t"+p.note+"\t"+emitNote+"\t"+
                   (errors.isEmpty()?warnings.join(" | ").left(240):errors.first().left(240));
        }
        writePath(evidence("probes.txt"),("probe\tauthor\tload\tvalues read\tdumped defaults\tnote\temission\t"
                                          "refusal or author warning\n"+table.join('\n')+"\n").toUtf8());
        check(agree==probes.size(),
              QString("the author document accepts exactly the function, lagrange_multiplier, element_modulus, default "
                      "method name and special normal lines the datafile reader takes, and refuses the rest with the "
                      "engine's reason (and the measured silent misreadings: an edge method as the area method, a "
                      "repeated name or block, a missing component): %1/%2 probes, measured live on the CLI "
                      "(probes.txt, cli/probe-*.txt, dumps/)%3").arg(agree).arg(probes.size())
                  .arg(differ.isEmpty()?QString():"; differ: "+differ.join(" ")));
        check(emitted>0 && emittedSame==emitted,
              QString("every accepted probe's canonical emission reports the same values (and dumped default and "
                      "normal lines) in the CLI: %1/%2%3").arg(emittedSame).arg(emitted)
                  .arg(emitDiffer.isEmpty()?QString():"; differ: "+emitDiffer.join(" ")));
    }

    // ---- 4a. the compound fixture: handwritten, imported, and with the widgets -------------
    const auto compoundPath=root.filePath("planning/gui/fixtures/authoring/21p-compound-handwritten.fe");
    const auto compoundBytes=readPath(compoundPath);
    const QStringList compoundValues={"foo.value","wmod.value","mom.value","mom.pressure","total_energy"};
    const QStringList evolve={"g 10"};
    const QStringList evolved={"foo.value","wmod.value","mom.value","total_energy","body[1].volume"};
    auto fullReport=[&](const QString &name,const QString &path) {
        auto r=reportOf(name,path,compoundValues);
        const auto g=reportOf(name+"-g10",path,evolved,evolve);
        for(auto it=g.values.cbegin();it!=g.values.cend();++it) r.values.insert("g10"+it.key(),it.value());
        return r;
    };
    const auto compoundOriginal=fullReport("compound-handwritten",compoundPath);
    {
        const auto imported=SourceDocument::importRoot(compoundBytes,compoundPath);
        const auto &m=imported.document();
        const auto *foo=m.quantities.size()>0?&m.quantities[0]:nullptr;
        const auto *mom=m.quantities.size()>1?&m.quantities[1]:nullptr;
        const auto *wmod=m.quantities.size()>2?&m.quantities[2]:nullptr;
        const bool typed=imported.currentTextValid() && imported.opaqueRegions().isEmpty() && refusals(imported).isEmpty() &&
                         foo && foo->function=="qa.value*pp + qb.value" && foo->methods.isEmpty() && mom &&
                         mom->lagrangeMultiplier=="2.5" && mom->role=="fixed" && wmod &&
                         wmod->methods.value(0).instance.elementModulus=="mymod";
        const auto canonicalPath=evidence("compound-canonical.fe");
        writePath(canonicalPath,m.emitCanonical().source);
        const auto canonical=fullReport("compound-canonical",canonicalPath);
        check(typed && compoundOriginal.values.size()==compoundValues.size()+evolved.size() &&
              canonical.values==compoundOriginal.values,
              QString("planning/gui/fixtures/authoring/21p-compound-handwritten.fe imports with no source-only region: "
                      "the compound quantity foo = qa.value*pp + qb.value, the fixed quantity mom with "
                      "lagrange_multiplier 2.5 and the energy wmod with element_modulus mymod are typed; its canonical "
                      "emission prints the same values and evolves identically (foo %1, wmod %2, mom.pressure %3, "
                      "energy %4; after g 10 energy %5): %6/%7 identical")
                  .arg(compoundOriginal.values.value("v0"),compoundOriginal.values.value("v1"),
                       compoundOriginal.values.value("v3"),compoundOriginal.values.value("v4"),
                       compoundOriginal.values.value("g10v3"))
                  .arg(canonical.values.size()).arg(compoundOriginal.values.size()));
    }
    int entries=0;
    auto entry=[&](auto gesture) {
        const int size=document.historySize(),cursor=document.historyCursor();
        gesture();
        const bool added=document.historyCursor()!=cursor || document.historySize()!=size;
        entries+=added;
        return added;
    };
    auto pickKey=[&](const QString &key) {
        builder->filter->setText(key.section(':',1,1));
        for(int i=0;i<builder->picker->count();++i)
            if(builder->picker->item(i)->data(Qt::UserRole+2).toString()==key) {
                builder->picker->setCurrentRow(i); click(builder->insert); return true;
            }
        return false;
    };
    auto combine=[&](const QString &op) {
        builder->operatorChoice->setCurrentIndex(builder->operatorChoice->findData(op)); click(builder->combine);
    };
    auto chooseMethod=[&](const QString &name) {
        panel->methodFilter->setText(name); QTest::qWait(10);
        panel->methodList->setCurrentRow(-1);   // so choosing the current row still takes it
        for(int i=0;i<panel->methodList->count();++i)
            if(panel->methodList->item(i)->data(Qt::UserRole).toString()==name) {
                panel->methodList->setCurrentRow(i); QTest::qWait(10); return panel->methodName->text()==name;
            }
        return false;
    };
    auto clearEditor=[&] {
        panel->quantityTable->clearSelection(); panel->instanceTable->clearSelection();
        panel->instanceName->clear(); panel->instanceModulus->clear(); panel->kVectorOrder->clear();
        panel->scalarIntegrand->clear(); panel->instanceGlobal->setChecked(false);
        for(auto edit: panel->components) edit->clear();
        panel->quantityTarget->clear(); panel->quantityModulus->clear(); panel->quantityTolerance->clear();
        panel->quantityVolconst->clear(); panel->quantityLagrange->clear(); panel->quantityFunction->clear();
        panel->quantityKind->setCurrentIndex(0); panel->globalMethod->setChecked(false);
        panel->methodSource->setCurrentIndex(0); panel->methodIndex->setValue(1);
        panel->elementModulus->setCurrentIndex(0);
    };
    auto *quantityStatus=panel->status;
    {
        // The fixture without its method instances and quantities.
        auto plain=QString::fromUtf8(compoundBytes);
        plain.remove(QRegularExpression("(?ms)^method_instance .*?(?=^vertices)"));
        const auto plainBytes=plain.toUtf8();
        const auto plainPath=evidence("compound-plain.fe");
        writePath(plainPath,plainBytes);
        QString why;
        const bool opened=document.openSource(plainBytes,plainPath,&why) && document.model().quantities.isEmpty() &&
                          document.model().attributes.size()==1;
        shell.renderAuthor();
        shell.quantityDock->raise();
        entries=0;
        // Named instances qa and qb.
        clearEditor();
        chooseMethod("facet_scalar_integral");
        panel->instanceName->setText("qa"); panel->instanceGlobal->setChecked(true); panel->scalarIntegrand->setText("x^2");
        entry([&] { click(panel->declareInstance); });
        clearEditor();
        chooseMethod("facet_scalar_integral");
        panel->instanceName->setText("qb"); panel->instanceGlobal->setChecked(true); panel->scalarIntegrand->setText("y");
        entry([&] { click(panel->declareInstance); });
        // The compound quantity foo, its function built in the Expression builder.
        builder->builder.reset(hole()); builder->contextChoice->setCurrentIndex(5); builder->refresh();
        const bool picked=pickKey("qvalue:qa:value");
        combine("*"); click(builder->nextHole);
        const bool pickedParameter=pickKey("symbol:pp");
        builder->builder.select({}); combine("+"); click(builder->nextHole);
        const bool pickedB=pickKey("qvalue:qb:value");
        const auto built=builder->builder.source();
        const bool clean=builder->diagnostics().isEmpty();
        clearEditor();
        panel->quantityName->setText("foo"); panel->quantityRole->setCurrentText("energy");
        click(panel->functionFromBuilder);
        const bool kindSet=panel->quantityKind->currentData().toString()=="function" &&
                           panel->quantityFunction->text()==built;
        entry([&] { click(panel->declareQuantity); });
        // A function with a method list, and one reading a coordinate, are refused.
        panel->selectDeclaration(document.model().quantities.value(0).authorId); QTest::qWait(20);
        panel->quantityKind->setCurrentIndex(0);
        chooseMethod("facet_area");
        const bool methodRefused=!entry([&] { click(panel->addMethod); }) &&
                                 quantityStatus->text().contains("1737");
        const auto methodText=quantityStatus->text();
        clearEditor();
        panel->quantityName->setText("bad"); panel->quantityKind->setCurrentIndex(1);
        panel->quantityFunction->setText("qa.value + x");
        const bool coordinateRefused=!entry([&] { click(panel->declareQuantity); }) &&
                                     quantityStatus->text().contains("1447");
        const auto coordinateText=quantityStatus->text();
        // The fixed quantity mom with its starting multiplier.
        clearEditor();
        chooseMethod("facet_scalar_integral");
        panel->instanceGlobal->setChecked(true); panel->scalarIntegrand->setText("z");
        panel->quantityName->setText("mom"); panel->quantityRole->setCurrentText("fixed");
        panel->quantityTarget->setText("3"); panel->quantityLagrange->setText("2.5");
        entry([&] { click(panel->declareQuantity); });
        // The energy wmod with element_modulus mymod: only real facet attributes are offered.
        clearEditor();
        chooseMethod("edge_length");
        const bool edgeOffersNone=panel->elementModulus->count()==1;
        chooseMethod("facet_area");
        const int modulusIndex=panel->elementModulus->findData("mymod");
        panel->elementModulus->setCurrentIndex(modulusIndex);
        panel->instanceGlobal->setChecked(true);
        panel->quantityName->setText("wmod"); panel->quantityRole->setCurrentText("energy");
        entry([&] { click(panel->declareQuantity); });
        const auto &m=document.model();
        const bool typed=m.methodInstances.size()==2 && m.quantities.size()==3 &&
                         m.quantities[0].function==built && m.quantities[0].methods.isEmpty() &&
                         m.quantities[1].lagrangeMultiplier=="2.5" &&
                         m.quantities[2].methods.value(0).instance.elementModulus=="mymod";
        const auto keptPath=evidence("compound-widgets.fe");
        writePath(keptPath,document.source());
        const auto canonicalPath=evidence("compound-widgets-canonical.fe");
        writePath(canonicalPath,m.emitCanonical().source);
        log<<"compound widgets: opened "<<opened<<" ("<<why<<"), built '"<<built<<"' clean "<<clean<<", picked "<<picked
           <<pickedParameter<<pickedB<<", kind "<<kindSet<<", typed "<<typed<<", entries "<<entries<<'\n'
           <<"refusals: "<<methodText<<" | "<<coordinateText<<'\n';
        check(opened && picked && pickedParameter && pickedB && clean && kindSet && typed && entries==5 &&
              methodRefused && coordinateRefused && edgeOffersNone && modulusIndex>0,
              "on the fixture without its quantities (compound-plain.fe), the widgets declare qa and qb, the "
              "compound quantity foo whose function "+built+" is built in the Expression builder (Quantity function "
              "check context) and taken with Function from builder, the fixed quantity mom with lagrange_multiplier "
              "2.5 and the energy wmod with element_modulus mymod chosen from the real facet attributes (an edge "
              "method is offered none): five Author entries; a method added to foo (1737) and a function reading x "
              "(1447) are refused with no entry");
        const auto kept=fullReport("compound-widgets",keptPath);
        const auto canonical=fullReport("compound-widgets-canonical",canonicalPath);
        check(kept.values==compoundOriginal.values && canonical.values==compoundOriginal.values,
              QString("the widget-built kept text and its canonical emission print the handwritten fixture's values "
                      "and evolve identically (g 10: energy %1): %2 and %3 of %4 identical")
                  .arg(compoundOriginal.values.value("g10v3"))
                  .arg(kept.values.size())
                  .arg(canonical.values.size()).arg(compoundOriginal.values.size()));
        // Kept text: byte patches, and Undo.
        const auto before=document.source();
        panel->selectDeclaration(m.quantities.value(0).authorId); QTest::qWait(20);
        panel->quantityFunction->setText("qa.value*pp + 2*qb.value");
        const bool functionChanged=entry([&] { click(panel->updateQuantity); });
        auto expected=before;
        expected.replace(built.toUtf8(),"qa.value*pp + 2*qb.value");
        const bool exactFunction=functionChanged && document.source()==expected;
        panel->selectDeclaration(document.model().quantities.value(1).authorId); QTest::qWait(20);
        panel->quantityLagrange->setText("3");
        const bool lagrangeChanged=entry([&] { click(panel->updateQuantity); });
        expected.replace("lagrange_multiplier 2.5","lagrange_multiplier 3");
        const bool exactLagrange=lagrangeChanged && document.source()==expected;
        shell.authorDock->raise();
        auto *undo=shell.findChild<QPushButton *>("authorUndo");
        click(undo); click(undo);
        log<<"kept text: function "<<exactFunction<<" lagrange "<<exactLagrange<<'\n';
        if(!exactFunction || !exactLagrange) log<<QString::fromUtf8(document.source()).left(900)<<'\n';
        check(exactFunction && exactLagrange && document.source()==before,
              "kept text: foo's function and mom's lagrange_multiplier change only their bytes, and two Undos restore "
              "the text byte for byte");
        // Apply: the active engine reads the compound model.
        const auto generation=active.stateGeneration;
        click(shell.findChild<QPushButton *>("authorApply"));
        const bool applied=wait([&] { return shell.authorValidation==nullptr && active.stateGeneration>generation &&
                                             active.ready && active.haveState; },180000) &&
                           document.appliedMatchesDocument();
        const auto start=active.stdoutBytes.size();
        const auto script=printScript(compoundValues);
        int sent=0;
        for(const auto &command: script) {
            if(!shell.dispatch(command,"21p compound quantity")) break;
            ++sent;
            QTest::qWait(1);
            if(!wait([&] { return (active.ready && !active.busy()) || active.failed || active.finished; })) break;
        }
        wait([&] { return marked(active.stdoutBytes.mid(start)).size()>=script.size(); },20000);
        const auto activeValues=marked(active.stdoutBytes.mid(start));
        int same=0;
        for(auto it=activeValues.cbegin();it!=activeValues.cend();++it)
            same+=compoundOriginal.values.value(it.key())==it.value();
        check(applied && sent==script.size() && activeValues.size()==script.size() && same==script.size(),
              QString("Apply loads the widget-built compound model into the active simulation, which prints the "
                      "handwritten fixture's foo, wmod, mom, mom.pressure and energy: %1/%2 identical")
                  .arg(same).arg(script.size()));
    }

    // ---- 4b. default method names and the special normal with the Model settings dock ------
    const auto defaultsPath=root.filePath("planning/gui/fixtures/authoring/21p-defaults-handwritten.fe");
    const auto defaultsBytes=readPath(defaultsPath);
    const QStringList defaultValues=QStringList{"total_energy","total_area","body[1].volume","default_length.value"};
    auto defaultsReport=[&](const QString &name,const QString &path) {
        auto r=reportOf(name,path,defaultValues);
        const auto n=reportOf(name+"-normal",path,nv,normalOn,{"g 5","hessian"});
        for(auto it=n.values.cbegin();it!=n.values.cend();++it) r.values.insert("n"+it.key(),it.value());
        static const QRegularExpression hessianLine("area:\\s+([-0-9.e+]+)\\s+energy:\\s+([-0-9.e+]+)\\s*\\r?\\n(?!.*area:)",
                                                    QRegularExpression::DotMatchesEverythingOption);
        const auto h=hessianLine.match(QString::fromUtf8(n.out));
        r.values.insert("hessian_energy",h.hasMatch()?h.captured(2):QString("none"));
        return r;
    };
    const auto defaultsOriginal=defaultsReport("defaults-handwritten",defaultsPath);
    {
        const auto imported=SourceDocument::importRoot(defaultsBytes,defaultsPath);
        const auto &s=imported.document().settings;
        const bool typed=imported.currentTextValid() && imported.opaqueRegions().isEmpty() && refusals(imported).isEmpty() &&
                         s.areaMethodName=="myarea" && s.volumeMethodName=="facet_volume" &&
                         s.lengthMethodName=="edge_length" &&
                         s.hessianNormal==QVector<QString>({"x","y","z+1"});
        const auto canonicalPath=evidence("defaults-canonical.fe");
        writePath(canonicalPath,imported.document().emitCanonical().source);
        const auto canonical=defaultsReport("defaults-canonical",canonicalPath);
        log<<"defaults handwritten: "<<QStringList(defaultsOriginal.values.keys()).join(",")<<" dumped "
           <<defaultsOriginal.dumped.join("; ")<<'\n';
        check(typed && canonical.values==defaultsOriginal.values && canonical.dumped==defaultsOriginal.dumped &&
              defaultsOriginal.values.value("v0")=="12" && defaultsOriginal.values.value("hessian_energy")!="none",
              QString("planning/gui/fixtures/authoring/21p-defaults-handwritten.fe imports with no source-only region: "
                      "area_method_name \"myarea\" (an instance of facet_area with modulus 2), volume_method_name "
                      "\"facet_volume\", length_method_name \"edge_length\" and hessian_special_normal_vector x, y, "
                      "z+1 are typed settings; its canonical emission prints the same energy %1, area %2, volume %3, "
                      "default length %4, vertex 7's special normal (%5, %6, %7) and hessian energy %8, and dumps the "
                      "same lines")
                  .arg(defaultsOriginal.values.value("v0"),defaultsOriginal.values.value("v1"),
                       defaultsOriginal.values.value("v2"),defaultsOriginal.values.value("v3"),
                       defaultsOriginal.values.value("nv0"),defaultsOriginal.values.value("nv1"),
                       defaultsOriginal.values.value("nv2"),defaultsOriginal.values.value("hessian_energy")));
    }
    {
        auto plain=QString::fromUtf8(defaultsBytes);
        plain.remove(QRegularExpression("(?ms)^(method_instance|area_method_name|volume_method_name|length_method_name)"
                                        "[^\\n]*\\n"));
        plain.remove(QRegularExpression("(?ms)^hessian_special_normal_vector\\r?\\n(c[0-9]:[^\\n]*\\n)*"));
        const auto plainBytes=plain.toUtf8();
        const auto plainPath=evidence("defaults-plain.fe");
        writePath(plainPath,plainBytes);
        QString why;
        const bool opened=document.openSource(plainBytes,plainPath,&why) && document.model().methodInstances.isEmpty();
        shell.renderAuthor();
        entries=0;
        shell.quantityDock->raise();
        clearEditor();
        chooseMethod("facet_area");
        panel->instanceName->setText("myarea"); panel->instanceModulus->setText("2");
        entry([&] { click(panel->declareInstance); });
        const auto declaredText=quantityStatus->text();
        shell.settingsDock->raise();
        settingsPanel->refresh();
        auto *settingsStatus=shell.findChild<QLabel *>("settingsStatus");
        const bool areaOffersInstance=settingsPanel->areaMethod->findData("myarea")>0 &&
                                      settingsPanel->areaMethod->findData("edge_area")<0 &&
                                      settingsPanel->lengthMethod->findData("facet_area")<0;
        settingsPanel->areaMethod->setCurrentIndex(settingsPanel->areaMethod->findData("myarea"));
        settingsPanel->volumeMethod->setCurrentIndex(settingsPanel->volumeMethod->findData("facet_volume"));
        settingsPanel->lengthMethod->setCurrentIndex(settingsPanel->lengthMethod->findData("edge_length"));
        settingsPanel->hessianNormal->setChecked(true);
        settingsPanel->hessianComponents.value(0)->setText("x");
        const bool emptyRefused=!entry([&] { click(settingsPanel->applyMethodDefaults); }) &&
                                settingsStatus->text().contains("2095");
        // c3 from the Expression builder first; then the form, which a refusal
        // (and a builder refresh) reloads from the document.
        builder->builder.reset(hole()); builder->contextChoice->setCurrentIndex(4); builder->refresh();
        pickKey("attribute:z"); combine("+"); click(builder->nextHole);
        builder->literal->setText("1"); click(builder->setLiteral);
        const auto normalBuilt=builder->builder.source();
        settingsPanel->areaMethod->setCurrentIndex(settingsPanel->areaMethod->findData("myarea"));
        settingsPanel->volumeMethod->setCurrentIndex(settingsPanel->volumeMethod->findData("facet_volume"));
        settingsPanel->lengthMethod->setCurrentIndex(settingsPanel->lengthMethod->findData("edge_length"));
        settingsPanel->hessianNormal->setChecked(true);
        settingsPanel->hessianComponents.value(0)->setText("x");
        settingsPanel->hessianComponents.value(1)->setText("y");
        settingsPanel->hessianBuilderTarget->setCurrentIndex(2);
        click(settingsPanel->hessianFromBuilder);
        const bool set=entry([&] { click(settingsPanel->applyMethodDefaults); });
        const auto &s=document.model().settings;
        const bool typed=s.areaMethodName=="myarea" && s.volumeMethodName=="facet_volume" &&
                         s.lengthMethodName=="edge_length" && s.hessianNormal.size()==3 &&
                         s.hessianNormal[2]==normalBuilt;
        const auto keptPath=evidence("defaults-widgets.fe");
        writePath(keptPath,document.source());
        const auto canonicalPath=evidence("defaults-widgets-canonical.fe");
        writePath(canonicalPath,document.model().emitCanonical().source);
        log<<"myarea: "<<declaredText<<"; apply: "<<settingsStatus->text()<<'\n';
        log<<"defaults widgets: opened "<<opened<<" ("<<why<<"), offers "<<areaOffersInstance<<", empty refused "
           <<emptyRefused<<", set "<<set<<", typed "<<typed<<", c3 '"<<normalBuilt<<"', entries "<<entries<<'\n';
        check(opened && areaOffersInstance && emptyRefused && set && typed && entries==2,
              "on the fixture without them (defaults-plain.fe), the instance myarea is declared in the Quantities "
              "dock, and the Model settings dock chooses it as the area method (its list holds the model's facet "
              "instances and compiled facet methods only, no edge_area), facet_volume and edge_length, and the "
              "special normal x, y and c3 = "+normalBuilt+" from the Expression builder: Apply default methods is one "
              "Author entry, refused with no entry while a component is empty (2095)");
        const auto kept=defaultsReport("defaults-widgets",keptPath);
        const auto canonical=defaultsReport("defaults-widgets-canonical",canonicalPath);
        check(kept.values==defaultsOriginal.values && canonical.values==defaultsOriginal.values &&
              kept.dumped==defaultsOriginal.dumped && canonical.dumped==defaultsOriginal.dumped,
              QString("the widget-built kept text and its canonical emission print the handwritten fixture's energy, "
                      "area, volume, default length, special normal and hessian energy and dump the same default and "
                      "normal lines: %1 and %2 of %3 values identical")
                  .arg(kept.values.size()).arg(canonical.values.size()).arg(defaultsOriginal.values.size()));
        // Kept text: byte patches, and Undo.
        const auto before=document.source();
        settingsPanel->areaMethod->setCurrentIndex(settingsPanel->areaMethod->findData("facet_area"));
        const bool nameChanged=entry([&] { click(settingsPanel->applyMethodDefaults); });
        auto expected=before;
        expected.replace("area_method_name \"myarea\"","area_method_name \"facet_area\"");
        const bool exactName=nameChanged && document.source()==expected;
        settingsPanel->hessianComponents.value(0)->setText("2*x");
        const bool componentChanged=entry([&] { click(settingsPanel->applyMethodDefaults); });
        expected.replace("c1: x\n","c1: 2*x\n");
        expected.replace("c1: x\r\n","c1: 2*x\r\n");
        const bool exactComponent=componentChanged && document.source()==expected;
        shell.authorDock->raise();
        auto *undo=shell.findChild<QPushButton *>("authorUndo");
        click(undo); click(undo);
        log<<"kept text: area name "<<exactName<<" component "<<exactComponent<<'\n';
        if(!exactName || !exactComponent) log<<QString::fromUtf8(document.source()).left(900)<<'\n';
        check(exactName && exactComponent && document.source()==before,
              "kept text: the area method name and a special normal component change only their bytes, and two "
              "Undos restore the text byte for byte");
        const auto *statusLabel=settingsStatus;
        Q_UNUSED(statusLabel);
    }

    // ---- 5. manual links, the author JSON and the sample corpus -------------------------------
    {
        QStringList reached,missing;
        QList<QPushButton *> buttons=panel->manuals;
        buttons+=settingsPanel->methodDefaultManuals;
        for(auto *button: buttons) {
            const auto url=QUrl(button->property("manualUrl").toString());
            const auto file=url.toLocalFile();
            const auto anchor=url.fragment(QUrl::FullyDecoded);
            const auto text=QString::fromLatin1(readPath(file));
            const bool ok=button->isEnabled() && QFileInfo::exists(file) &&
                          (text.contains("name=\""+anchor+"\"") || text.contains("NAME=\""+anchor+"\""));
            (ok?reached:missing)<<QFileInfo(file).fileName()+"#"+anchor;
        }
        check(missing.isEmpty() && reached.size()==9,
              "each new field's manual button reaches its doc/*.htm section: "+reached.join(", ")+
              (missing.isEmpty()?QString():"; missing: "+missing.join(", ")));
    }
    {
        QList<Diagnostic> ignored;
        bool kept=true;
        QStringList keys;
        for(const auto &bytes: {compoundBytes,defaultsBytes}) {
            const auto model=SourceDocument::importRoot(bytes,QString()).document();
            const auto back=ModelDocument::deserialize(model.serialize(),&ignored);
            kept&=back && back->toJson()==model.toJson() && back->emitCanonical().source==model.emitCanonical().source;
            const auto json=QString::fromUtf8(model.serialize());
            for(const auto &key: {"\"function\"","\"lagrange_multiplier\"","\"element_modulus\"","\"area_method_name\"",
                                  "\"volume_method_name\"","\"length_method_name\"","\"hessian_special_normal_vector\""})
                if(json.contains(key) && !keys.contains(key)) keys<<key;
        }
        check(kept && keys.size()==7,"the author JSON keeps the function, lagrange_multiplier, element_modulus, the "
              "three default method names and the special normal (additive fields; format_version 1): "+keys.join(" "));
    }
    {
        QStringList corpus{"file,valid,quantities,compound,lagrange_multiplier,element_modulus,method_names,"
                           "special_normal,row_regions"};
        int files=0,regions=0;
        QStringList remainder;
        for(const auto &file: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) {
            const auto bytes=readPath("fe/"+file);
            const auto imported=SourceDocument::importRoot(bytes,root.filePath("fe/"+file));
            const auto &m=imported.document();
            int compound=0,lagrange=0,modulus=0;
            for(const auto &q: m.quantities) {
                compound+=!q.function.isEmpty(); lagrange+=!q.lagrangeMultiplier.isEmpty();
                for(const auto &use: q.methods) modulus+=!use.instance.elementModulus.isEmpty();
            }
            for(const auto &i: m.methodInstances) modulus+=!i.elementModulus.isEmpty();
            const int names=!m.settings.areaMethodName.isEmpty()+!m.settings.lengthMethodName.isEmpty()+
                            !m.settings.volumeMethodName.isEmpty();
            const auto found=rowRegions(imported,bytes);
            for(const auto &r: found) remainder<<file+": "+r;
            regions+=found.size(); ++files;
            corpus<<QString("%1,%2,%3,%4,%5,%6,%7,%8,%9").arg(file).arg(imported.currentTextValid())
                        .arg(m.quantities.size()).arg(compound).arg(lagrange).arg(modulus).arg(names)
                        .arg(!m.settings.hessianNormal.isEmpty()).arg(found.size());
        }
        writePath(evidence("corpus-quantities.csv"),(corpus.join('\n')+"\n").toUtf8());
        check(regions==0 && files>=25,
              QString("the %1 sample datafiles hold no data.quantities, data.methods or data.method_defaults "
                      "source-only region (corpus-quantities.csv)%2").arg(files)
                  .arg(remainder.isEmpty()?QString():": "+remainder.join(" | ")));
    }

    shell.quantityDock->raise();
    if(auto *scroll=qobject_cast<QScrollArea *>(shell.quantityDock->widget()))
        scroll->ensureWidgetVisible(panel->quantityFunction);
    QTest::qWait(100);
    check(shell.quantityDock->grab().save(evidence("21p-quantities.png")),"Quantities dock screenshot saved");
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
