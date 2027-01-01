// 21p gate: named quantity and method closure.
//
// Through the Editor (D-238 Task 34, ide-port-quantity-methods; the Quantities,
// Model settings and Expression docks are removed), the active engine and
// the plain CLI (engine-adjacent evolver.exe -p1):
//   1. the method catalog is reconciled row by row with src/quantity.c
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
//      modulus, and the default method names and special normal, typed back
//      in the Editor, report the handwritten fixtures' values and evolve
//      identically; each kept-text change is one Editor edit; Apply loads the
//      compound model into the active engine;
//   5. manual topics, the author JSON and the sample corpus.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "authoring/methodcatalog.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/manualindex.h"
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
// The same loop in the plane, for the methods that need two dimensions.
const char *planeHead="string\nspace_dimension 2\n";
const char *planeBody=
    "vertices\n1  1 0\n2  0 1\n3  -1 0\n4  0 -1\n5  0.7 0.7\n"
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

int verifyIdePortQuantityMethods(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
{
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
        process.setProgram(QFileInfo(engineExecutable).dir().filePath("evolver.exe"));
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
    shell.autosaveEnabled=false;
    shell.confirmDiscard=[](const QString &) { return true; };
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
        // D-238 Task 34: the browser's detail line is gone with the Quantities
        // dock; the family notes it stated come from the same catalog.
        const auto *twist=findMethod("twist");
        const auto twistNotes=methodNotes("twist"),elasticNotes=methodNotes("linear_elastic");
        QStringList elasticAttributes;
        for(const auto &a: elasticNotes.attributes)
            elasticAttributes<<a.name+(a.sizes.isEmpty()?QString():"["+QString::number(a.sizes.value(0))+"]");
        log<<"notes twist: family "<<twistNotes.family<<" gradient "<<(twist && twist->gradient)
           <<"\nnotes linear_elastic: family "<<elasticNotes.family<<" attributes "<<elasticAttributes.join(", ")
           <<" linear "<<elasticNotes.linearError<<'\n';
        check(twist && twistNotes.family=="knot" && !twist->gradient && elasticNotes.family=="elastic" &&
              elasticAttributes.contains("poisson_ratio") && elasticAttributes.contains("form_factors[3]") &&
              !elasticNotes.linearError.isEmpty() && familyMethods().size()==74,
              "the catalog states each family method's needs: twist (knot family) has no gradient, info_only only "
              "(error 1578); linear_elastic (elastic family) needs the facet attributes poisson_ratio and "
              "form_factors real[3] and the linear model; 74 methods have family notes");
    }

    // ---- 2. the knot, curvature and elastic families on the CLI --------------------------
    {
        const auto high=evidence("family/ackerman-4d.fe");
        writePath(high,"space_dimension 4\nquantity qq energy method ackerman global\nvertices\n1 0 0 0 0\nedges\nfaces\n");
        check(cliOn("ackerman-4d",high,{"print qq.value"}).contains("ERROR 1580") &&
              methodNotes("ackerman").maxSpaceDimension==3,"ackerman needs 2N <= MAXCOORD 6, R4 gives 1580");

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
            if(methodNotes(method).maxSpaceDimension==2) models<<"string-plane";
            for(const auto &model: models) {
                const bool plane=model=="string-plane";
                const bool string=model=="string" || plane;
                const bool quadratic=model=="quadratic";
                Job job;
                job.method=method; job.model=model; job.name=method+"-"+model;
                job.text=QString(plane?planeHead:string?loopHead:"")+(model=="film-bare"?QString():QString::fromLatin1(familyAttributes))+
                         "quantity qq "+(quadratic?"info_only":"energy")+" method "+method+" global\n"+
                         (string?QString::fromLatin1(plane?planeBody:loopBody):cube());
                job.path=evidence("family/"+job.name+".fe");
                writePath(job.path,job.text.toUtf8());
                job.script=quadratic?QStringList{"M 2","printf \"21p converted 1\\n\"","printf \"21p v0 %.17g\\n\", qq.value"}:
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
                    process->start(QFileInfo(engineExecutable).dir().filePath("evolver.exe"),{"-p1",jobs[next].path});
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
        // The Windows CLI prints (NaN) on these degenerate fixtures. It reached
        // the command prompt, but no finite numerical comparison has passed.
        auto loaded=[](const QByteArray &out) {
            return marked(out).contains("v0") || out.contains("21p v0 (NaN)");
        };
        const QMap<QString,QString> expectedDiagnostics={
            {"sq_mean_curv_cyl-film","ERROR 3005"},{"sq_mean_curv_cyl-string","WARNING 1863"},
            {"sq_mean_curv_cyl-quadratic","ERROR 2486"},
            {"mean_curvature_integral_A-film","ERROR 3005"},{"mean_curvature_integral_A-string","ERROR 4594"},
            {"mean_curvature_integral_A-quadratic","ERROR 4595"},
            {"levine_energy-film","WARNING 2586 ERROR 3005"},{"levine_energy-string","ERROR 1573"},
            {"levine_energy-quadratic","WARNING 2586"},{"dihedral_hooke-string","WARNING 1863"},
            {"dihedral_hooke-film",""},{"dihedral_hooke-quadratic","ERROR 1575"},
            {"ackerman-film",""},{"ackerman-string",""},{"ackerman-quadratic",""}
        };
        QHash<QString,bool> filmLoads;
        for(const auto &job: jobs) if(job.model=="film") filmLoads.insert(job.method,loaded(job.out));
        for(const auto &job: jobs) {
            const auto notes=methodNotes(job.method);
            const bool quadratic=job.model=="quadratic";
            // A conversion probe counts only the conversion's own errors, so a
            // method the film probe cannot load is counted there only.
            if(quadratic && !filmLoads.value(job.method)) continue;
            const bool engineRefuses=quadratic?QString::fromUtf8(job.out).contains(QRegularExpression("ERROR [0-9]+")):
                                               !loaded(job.out) || job.out.contains("ERROR 1578");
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
            const auto diagnostics=engineErrors(job.out);
            const bool nan=job.out.contains("21p v0 (NaN)");
            const bool expectNan=diagnostics.contains("ERROR 3005") || diagnostics.contains("WARNING 1863") ||
                                 (quadratic && job.method=="levine_energy");
            // In these linear-only cases M 2 returns to the prompt. It is
            // evaluating qq.value in the new model that triggers the error.
            const auto marker=job.out.indexOf("21p converted 1");
            const bool phaseOk=quadratic ? marker>=0 && job.out.indexOf(engineRefuses?"ERROR ":"21p v0 ")>marker :
                !expectNan || job.out.indexOf(job.model=="film"?"ERROR 3005":"WARNING 1863")>
                              job.out.indexOf("21p v0 (NaN)");
            const bool measured=!expectedDiagnostics.contains(job.name) ||
                (phaseOk && diagnostics==expectedDiagnostics.value(job.name) && nan==expectNan &&
                 (job.method!="ackerman" || marked(job.out).value("v0")=="0"));
            // Three expensive normalizers can time out on qq.value after M 2.
            // Require proof of conversion independently of the value request.
            const bool converted=marked(job.out).contains("converted") && job.out.contains("Changing to QUADRATIC");
            const bool ok=authorRefuses==engineRefuses && measured &&
                          (!quadratic || engineRefuses || converted) &&
                          (!job.out.contains("[killed") || (converted && job.method.startsWith("uniform_knot") &&
                                                           job.method.contains("normalizer")));
            agree+=ok; ++total;
            if(!ok) differ<<job.name;
            if(!ok || engineRefuses || expectedDiagnostics.contains(job.name) || job.out.contains("[killed"))
                writePath(evidence("cli/family-"+job.name+".txt"),job.out);
            table<<job.method+"\t"+notes.family+"\t"+job.model+"\t"+(engineRefuses?"refuses":"takes")+"\t"+
                   (authorRefuses?"refuses":"takes")+"\t"+(ok?"yes":"NO")+"\t"+diagnostics+(nan?" (NaN)":"")+
                   (job.out.contains("[killed")?" (killed after 20 s)":"")+"\t"+authorErrors.value(0).left(200);
        }
        writePath(evidence("family-probes.txt"),(table.join('\n')+"\n").toUtf8());
        check(agree==total && total>=234,
              QString("every knot, curvature and elastic method in a soap-film cube, a string loop, the cube without "
                      "the extra attributes it needs and after M 2: the author document refuses exactly what the "
                      "engine refuses (a load refusal, error 1578 at the first iteration, or an error during conversion or evaluation): "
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
    // D-238 Task 34: the Quantities, Model settings and Expression docks are
    // removed. Their declarations are typed back in the Editor; each kept-text
    // change is one Editor edit; Apply is the Editor's F5.
    auto *ws=IdePort::enter(shell);
    auto typeVariant=[&](const QByteArray &bytes,const QString &from,const QString &to) {
        auto text=QString::fromUtf8(bytes).replace("\r\n","\n");
        return text.count(from)==1?text.replace(from,to):QString();
    };
    {
        const auto compoundText=QString::fromUtf8(compoundBytes).replace("\r\n","\n");
        const auto keptPath=evidence("compound-editor.fe");
        QString why;
        const QString typed=IdePort::typeBack(shell,compoundText,"(?ms)^method_instance .*?(?=^vertices)",keptPath,&why);
        const int doc=ws?ws->indexOfPath(keptPath):-1;
        Ide::FeEditor *ed=doc>=0?ws->editorAt(doc):nullptr;
        const auto imported=SourceDocument::importRoot(typed.toUtf8(),keptPath);
        const auto &m=imported.document();
        const bool declared=m.methodInstances.size()==2 && m.quantities.size()==3 &&
                            m.quantities[0].function=="qa.value*pp + qb.value" && m.quantities[0].methods.isEmpty() &&
                            m.quantities[1].lagrangeMultiplier=="2.5" &&
                            m.quantities[2].methods.value(0).instance.elementModulus=="mymod";
        // A method added to the compound quantity, and a function reading x, are refused as the engine refuses them.
        const auto withMethod=typeVariant(compoundBytes,"function qa.value*pp + qb.value\n",
                                          "function qa.value*pp + qb.value method facet_area\n");
        const auto withCoordinate=typeVariant(compoundBytes,"function qa.value*pp + qb.value\n","function qa.value + x\n");
        const auto methodText=refusals(SourceDocument::importRoot(withMethod.toUtf8(),keptPath)).join(" | ");
        const auto coordinateText=refusals(SourceDocument::importRoot(withCoordinate.toUtf8(),keptPath)).join(" | ");
        log<<"compound Editor: typed "<<!typed.isEmpty()<<" ("<<why<<"), declared "<<declared<<'\n'
           <<"refusals: "<<methodText<<" | "<<coordinateText<<'\n';
        check(!typed.isEmpty() && typed==compoundText && imported.currentTextValid() && declared &&
              methodText.contains("1737") && coordinateText.contains("1447"),
              "on the fixture without its quantities (typed back in compound-editor.fe), the Editor's one edit "
              "declares qa and qb, the compound quantity foo = qa.value*pp + qb.value, the fixed quantity mom with "
              "lagrange_multiplier 2.5 and the energy wmod with element_modulus mymod, and the text equals the "
              "handwritten fixture; a method added to foo (1737) and a function reading x (1447) are refused");
        const auto canonicalPath=evidence("compound-editor-canonical.fe");
        writePath(canonicalPath,m.emitCanonical().source);
        const auto kept=fullReport("compound-editor",keptPath);
        const auto canonical=fullReport("compound-editor-canonical",canonicalPath);
        check(kept.values==compoundOriginal.values && canonical.values==compoundOriginal.values,
              QString("the Editor's text and its canonical emission print the handwritten fixture's values "
                      "and evolve identically (g 10: energy %1): %2 and %3 of %4 identical")
                  .arg(compoundOriginal.values.value("g10v3"))
                  .arg(kept.values.size())
                  .arg(canonical.values.size()).arg(compoundOriginal.values.size()));
        // Kept text: one Editor edit each, and Undo.
        const auto before=IdePort::bytes(shell,doc);
        const QByteArray eol=before.contains("\r\n")?"\r\n":"\n";
        auto expected=before;
        expected.replace("qa.value*pp + qb.value"+eol,"qa.value*pp + 2*qb.value"+eol);
        const bool exactFunction=IdePort::patch(shell,doc,"qa.value*pp + qb.value\n","qa.value*pp + 2*qb.value\n") &&
                                 IdePort::bytes(shell,doc)==expected;
        expected.replace("lagrange_multiplier 2.5","lagrange_multiplier 3");
        const bool exactLagrange=IdePort::patch(shell,doc,"lagrange_multiplier 2.5","lagrange_multiplier 3") &&
                                 IdePort::bytes(shell,doc)==expected;
        if(ed) { ed->undo(); ed->undo(); }
        log<<"kept text: function "<<exactFunction<<" lagrange "<<exactLagrange<<'\n';
        check(exactFunction && exactLagrange && IdePort::bytes(shell,doc)==before,
              "kept text: foo's function and mom's lagrange_multiplier change only their bytes, and two Undos restore "
              "the text byte for byte");
        // Apply: the active engine reads the compound model.
        const auto generation=active.stateGeneration;
        const bool applied=ws && ws->save(doc,&why) && IdePort::apply(shell,keptPath,180000,&why) &&
                           active.stateGeneration>generation;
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
              QString("Apply loads the Editor's compound model into the active simulation, which prints the "
                      "handwritten fixture's foo, wmod, mom, mom.pressure and energy: %1/%2 identical %3")
                  .arg(same).arg(script.size()).arg(why));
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
        const auto defaultsText=QString::fromUtf8(defaultsBytes).replace("\r\n","\n");
        const auto keptPath=evidence("defaults-editor.fe");
        QString why;
        const QString typed=IdePort::typeBack(shell,defaultsText,
            "(?m)^(method_instance|area_method_name|volume_method_name|length_method_name)[^\\n]*\\n|"
            "(?m)^hessian_special_normal_vector\\n(c[0-9]:[^\\n]*\\n)*",keptPath,&why);
        const int doc=ws?ws->indexOfPath(keptPath):-1;
        Ide::FeEditor *ed=doc>=0?ws->editorAt(doc):nullptr;
        const auto s=SourceDocument::importRoot(typed.toUtf8(),keptPath).document().settings;
        const bool set=s.areaMethodName=="myarea" && s.volumeMethodName=="facet_volume" &&
                       s.lengthMethodName=="edge_length" && s.hessianNormal==QVector<QString>({"x","y","z+1"});
        // An empty special normal component is refused, as the engine refuses it (2095).
        const auto empty=typeVariant(defaultsBytes,"c3: z+1\n","c3:\n");
        const auto emptyText=refusals(SourceDocument::importRoot(empty.toUtf8(),keptPath)).join(" | ");
        log<<"defaults Editor: typed "<<!typed.isEmpty()<<" ("<<why<<"), set "<<set<<"; empty: "<<emptyText<<'\n';
        check(!typed.isEmpty() && typed==defaultsText && set && emptyText.contains("2095"),
              "on the fixture without them (typed back in defaults-editor.fe), the Editor's one edit declares the "
              "instance myarea, chooses it as the area method with facet_volume and edge_length, and sets the special "
              "normal x, y, z+1; the text equals the handwritten fixture; an empty component is refused (2095)");
        const auto canonicalPath=evidence("defaults-editor-canonical.fe");
        writePath(canonicalPath,SourceDocument::importRoot(typed.toUtf8(),keptPath).document().emitCanonical().source);
        const auto kept=defaultsReport("defaults-editor",keptPath);
        const auto canonical=defaultsReport("defaults-editor-canonical",canonicalPath);
        check(kept.values==defaultsOriginal.values && canonical.values==defaultsOriginal.values &&
              kept.dumped==defaultsOriginal.dumped && canonical.dumped==defaultsOriginal.dumped,
              QString("the Editor's text and its canonical emission print the handwritten fixture's energy, "
                      "area, volume, default length, special normal and hessian energy and dump the same default and "
                      "normal lines: %1 and %2 of %3 values identical")
                  .arg(kept.values.size()).arg(canonical.values.size()).arg(defaultsOriginal.values.size()));
        // Kept text: one Editor edit each, and Undo.
        const auto before=IdePort::bytes(shell,doc);
        const QByteArray eol=before.contains("\r\n")?"\r\n":"\n";
        auto expected=before;
        expected.replace("area_method_name \"myarea\"","area_method_name \"facet_area\"");
        const bool exactName=IdePort::patch(shell,doc,"area_method_name \"myarea\"","area_method_name \"facet_area\"") &&
                             IdePort::bytes(shell,doc)==expected;
        expected.replace("c1: x"+eol,"c1: 2*x"+eol);
        const bool exactComponent=IdePort::patch(shell,doc,"c1: x\n","c1: 2*x\n") && IdePort::bytes(shell,doc)==expected;
        if(ed) { ed->undo(); ed->undo(); }
        log<<"kept text: area name "<<exactName<<" component "<<exactComponent<<'\n';
        check(exactName && exactComponent && IdePort::bytes(shell,doc)==before,
              "kept text: the area method name and a special normal component change only their bytes, and two "
              "Undos restore the text byte for byte");
        if(ed) ed->setModified(false);
    }

    // ---- 5. manual links, the author JSON and the sample corpus -------------------------------
    {
        QStringList reached,missing;
        for(const auto &word: {"function","lagrange_multiplier","element_modulus","area_method_name","volume_method_name",
                               "length_method_name","hessian_special_normal_vector","method_instance","quantity"}) {
            const auto *topic=ws?ws->manualIndex().find(word):nullptr;
            if(topic) reached<<topic->file+"#"+topic->anchor; else missing<<word;
        }
        check(missing.isEmpty() && reached.size()==9,
              "each new field has a topic in the Editor's manual index: "+reached.join(", ")+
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

    check(ws && ws->grab().save(evidence("21p-quantities.png")),"Editor screenshot saved");
    IdePort::leave(shell);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
