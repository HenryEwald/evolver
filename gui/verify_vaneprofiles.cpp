// D-225: production Design controls, analytic unilateral contact oracle,
// independent typed engine and fresh CLI. Tolerances fixed before first run.
#include "shell.h"
#include "engine.h"
#include "viewport.h"
#include "verify_sync.h"
#include "authoring/validation.h"
#include "fluid/zerovanegen.h"
#include "fluid/vaneprofiles.h"
#include "tests/vaneprofilefixture.h"
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

int verifyVaneProfiles(Shell &shell,Engine &active,const QString &directory)
{
    using namespace Fluid;
    QDir out(QFileInfo(directory).absoluteFilePath());out.mkpath(".");
    QFile file(out.filePath("checks.txt"));if(!file.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&file);bool passed=true;
    struct Restore {bool &value;bool old;~Restore(){value=old;}} autosave{shell.autosaveEnabled,shell.autosaveEnabled};
    shell.autosaveEnabled=false;
    auto check=[&](bool ok,const QString &what){log<<(ok?"PASS ":"FAIL ")<<what<<'\n';log.flush();passed&=ok;return ok;};
    auto wait=[&](auto predicate,int timeout=90000){QElapsedTimer timer;timer.start();while(!predicate()&&timer.elapsed()<timeout)QTest::qWait(20);return predicate();};
    auto idle=[&](Engine &e){return e.ready&&!e.busy()&&e.inputContext().isEmpty()&&!e.failed&&!e.finished;};
    auto command=[&](Engine &e,const QString &text){
        const auto before=e.diagnostics.size();
        if(!e.submit(text)||!wait([&]{return idle(e)||e.failed||e.finished;})||!idle(e)) {
            log<<"command failed: "<<text<<" ready "<<e.ready<<" busy "<<e.busy()<<" failed "<<e.failed<<" finished "<<e.finished<<" context "<<e.inputContext()<<'\n';
            QFile trace(out.filePath("failed-command-stdout.txt"));if(trace.open(QIODevice::WriteOnly))trace.write(e.stdoutBytes);
            return false;
        }
        for(int i=before;i<e.diagnostics.size();++i)if(e.diagnostics[i].severity=="error"||e.diagnostics[i].severity=="fatal") {
            log<<"command diagnostic: "<<e.diagnostics[i].text<<'\n';return false;
        }
        return verifyOutputBarrier(e);
    };
    auto save=[&](const QString &name,const QByteArray &bytes){QFile f(out.filePath(name));return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();};
    auto energy=[](const Engine &e){bool ok=false;const double v=e.stateValues.value("total_energy").toString().toDouble(&ok);return ok?v:NAN;};
    auto parameter=[](const Engine &e,const QString &name){
        for(const auto &value:e.stateValues["parameters"].toArray()) {
            const auto p=value.toObject();if(p["name"]==name){bool ok=false;const double result=p["value"].toString().toDouble(&ok);return ok?result:NAN;}
        }
        return double(NAN);
    };
    const auto near=[](double a,double b,double tol){return std::isfinite(a)&&std::isfinite(b)&&std::fabs(a-b)<=tol*std::max(1.0,std::fabs(b));};
    const auto relative=[](double a,double b){return std::isfinite(a)&&std::isfinite(b)&&(b==0?a==0:std::fabs(a-b)<=1e-12*std::fabs(b));};
    const QString cli=QDir(QFileInfo(active.executablePath()).absolutePath()).filePath("evolver.exe");
    auto replay=[&](const QString &name,const QString &model,const QString &commands,double expected){
        const QByteArray input=(commands+"\nprintf \"VANE_ENERGY %21.17g\\n\",total_energy\nq\nq\n").toUtf8();
        if(!save(name+".cmd",input))return false;
        QProcess process;process.setProgram(cli);process.setArguments({"-x",model});process.setWorkingDirectory(active.workingDirectory());
        auto env=QProcessEnvironment::systemEnvironment();env.insert("EVOLVERPATH",QDir::current().filePath("fe")+";"+QDir::current().filePath("doc"));process.setProcessEnvironment(env);
        process.start();if(!process.waitForStarted(5000))return false;process.write(input);process.closeWriteChannel();
        if(!wait([&]{return process.state()==QProcess::NotRunning;},120000)){process.kill();process.waitForFinished(5000);return false;}
        const QByteArray bytes=process.readAllStandardOutput(),errors=process.readAllStandardError();
        save(name+"-cli.txt",bytes);save(name+"-cli.stderr.txt",errors);
        const auto match=QRegularExpression("VANE_ENERGY\\s+([-+0-9.eE]+)").match(QString::fromUtf8(bytes));
        bool ok=false;const double result=match.captured(1).toDouble(&ok);
        log<<name<<" CLI energy "<<QString::number(result,'g',17)<<" typed "<<QString::number(expected,'g',17)<<'\n';
        return process.exitStatus()==QProcess::NormalExit&&process.exitCode()==0&&!bytes.contains("ERROR")&&!errors.contains("ERROR")&&ok&&relative(result,expected);
    };
    check(wait([&]{return idle(active);}),"active engine ready");
    check(QGuiApplication::platformName()=="windows"&&shell.windowHandle()&&shell.windowHandle()->isExposed()&&shell.frameGeometry().right()<0,"native real window off desktop");
    const auto renderer=shell.viewport->renderer.toLower();
    check(shell.viewport->isValid()&&!renderer.isEmpty()&&!renderer.contains("software")&&!renderer.contains("llvmpipe")&&!renderer.contains("gdi generic"),"hardware OpenGL");
    log<<"DPR "<<shell.devicePixelRatioF()<<" renderer "<<shell.viewport->renderer<<'\n';
    log<<"Fixed gates: analytic unilateral contact energy1e-10; closed-gas gradient integral absolute1e-10 for both coefficients; closed-model volume relative1e-8; typed/GUI and CLI energy relative1e-12. No convergence claim for g2.\n";
    for(int family=0;family<3;++family) {
        const QString name=QStringList{"bounded","curved","asymmetric"}[family];QString why;
        // Each family owns a fresh transcript budget. Large polygon programs
        // must not exhaust the bounded 2 MB retention used by the output barrier.
        Engine typed(nullptr);typed.options={"-p1","-x"};
        typed.launch(active.executablePath(),QFileInfo("fe/cube.fe").absoluteFilePath(),active.workingDirectory());
        if(!check(wait([&]{return idle(typed)||typed.failed;} )&&idle(typed),name+" independent typed engine ready"))continue;
        const auto design=VaneProfileFixture::design(family,&why);
        if(!check(why.isEmpty(),name+" shared authoring operations"))continue;
        shell.setDesignMode(true);shell.applyDesignEdit(design,"Vane profiles verifier");shell.showDesignPanel("Study");
        shell.resize(1200,720);QTest::qWait(100);shell.grab().save(out.filePath(name+"-preview.png"));
        auto click=[&](const QString &id){auto *button=shell.findChild<QPushButton *>(id);if(!button||!button->isEnabled())return false;button->click();return true;};
        if(!check(click("designStudy_generate")&&shell.generatedStudy&&shell.generatedStudy->errors.isEmpty(),name+" production Generate"))continue;
        const auto layout=zeroVaneLayout(shell.design);
        if(!check(layout.errors.isEmpty()&&!layout.set.profiles.isEmpty(),name+" outward closed general seam"))continue;
        const QString model=out.filePath(name+".fe");
        if(!check(shell.saveDesign(model,&why),name+" save embedded design: "+why))continue;
        const auto before=active.stateGeneration;
        check(click("designStudy_apply")&&wait([&]{return !shell.studyValidation&&idle(active)&&active.stateGeneration>before;},120000),name+" production Apply/disposable validation");
        check(shell.loadedDesignHash==shell.design.sha256Hex(),name+" applied provenance");
        const QString schedule="g 2; fluid_sectorcheck();";
        const bool ran=shell.dispatch(schedule,"Vane profiles verifier")&&wait([&]{return idle(active);})&&verifyOutputBarrier(active);
        if(!check(ran,name+" active engine evolves"))continue;
        check(parameter(active,"fluid_audit_bad")==0,name+" exact seam-edge polygon intersection audit");
        const double actual=energy(active);
        const auto bodies=active.stateValues.value("bodies").toArray();
        bool volumeOk=bodies.size()==1;
        for(const auto &value:bodies) {
            const auto body=value.toObject();bool haveVolume=false,haveTarget=false;
            const double volume=body["volume"].toString().toDouble(&haveVolume),target=body["target_volume"].toString().toDouble(&haveTarget);
            const double residual=haveVolume&&haveTarget&&target>0?std::fabs(volume-target)/target:INFINITY;
            log<<name<<" relative volume residual "<<QString::number(residual,'g',17)<<'\n';
            volumeOk=volumeOk&&residual<=1e-8;
        }
        check(volumeOk,name+" closed-model volume1e-8");
        if(check(command(typed,"load \""+model+"\"")&&command(typed,schedule),name+" independent closed-model evolution"))
            check(relative(actual,energy(typed)),name+" exact typed/GUI energy");
        check(replay(name,model,schedule,actual),name+" fresh CLI energy1e-12");
        check(command(typed,"define vane_cut real; vane_cut := fluid_window_cut_1(0.5,0,1.1,0);")&&parameter(typed,"vane_cut")==1,name+" runtime cut oracle detects an intersecting segment");
        check(command(typed,"vane_cut := fluid_window_cut_1(0.2,0,0.3,0);")&&parameter(typed,"vane_cut")==0,name+" runtime cut oracle accepts a clear segment");
        check(command(typed,"vane_cut := fluid_window_contains_1(0.3,0);")&&parameter(typed,"vane_cut")==1,name+" runtime contour oracle detects enclosed material witnesses");
        check(command(typed,"vane_cut := fluid_window_contains_1(0.95,0);")&&parameter(typed,"vane_cut")==0,name+" runtime contour oracle rejects exterior witnesses");
        save(name+"-state.json",QJsonDocument(active.stateValues).toJson());
        shell.resize(1200,720);QTest::qWait(100);shell.grab().save(out.filePath(name+"-window.png"));
        // Analytic active-boundary problem: minimise (s-1.1)^2, z=0,
        // through the emitted seam field. The independent geometric endpoint
        // is .7, .95 or .65; these values are fixed by the fixture outlines.
        const int copy=family==2?1:0;const QString s=copy?"y":"x";
        const QString expression=vaneOpeningText(layout.set,copy);
        const QString oracle="soapfilm\nconstraint 1 formula: "+QString(copy?"x":"y")+" = 0\nconstraint 2 formula: z = 0\nconstraint 3 nonnegative formula: "+expression+" = 0\nconstraint 4 nonnegative formula: 1-x^2-y^2 = 0\nquantity probe energy method vertex_scalar_integral global\nscalar_integrand: ("+s+"-1.1)^2\nvertices\n1 "+QString(copy?"0 0.5":"0.5 0")+" 0 constraints 1 2 3 4\nedges\nfaces\nbodies\nread\n";
        const QString oracleName=name+"-oracle",oraclePath=out.filePath(oracleName+".fe");
        const QString oracleSchedule="scale_limit := 0.05; g 100";
        if(!check(save(oracleName+".fe",oracle.toUtf8())&&command(typed,"load \""+oraclePath+"\"")&&command(typed,oracleSchedule),name+" analytic unilateral constraint solve"))continue;
        const double endpoint=family==0?0.7:(family==1?0.95:0.65),expected=std::pow(1.1-endpoint,2),observed=energy(typed);
        log<<name<<" oracle energy "<<QString::number(observed,'g',17)<<" expected "<<QString::number(expected,'g',17)<<'\n';
        check(near(observed,expected,1e-10),name+" known-solution contact energy1e-10");
        check(replay(oracleName,oraclePath,oracleSchedule,observed),name+" oracle fresh CLI1e-12");
        save(oracleName+"-state.json",QJsonDocument(typed.stateValues).toJson());
        if(family==0)for(const auto &coefficient:{QString("hydrostatic"),QString("published")}) {
            auto d=design;d.acceleration.model="gradient";d.acceleration.omega="1";d.acceleration.coefficient=coefficient;
            const auto g=generate(d);const auto bytes=emitDatafile(g);const auto label="gradient-"+coefficient;
            const auto path=out.filePath(label+".fe");
            if(!check(g.errors.isEmpty()&&save(label+".fe",bytes)&&command(typed,"load \""+path+"\""),label+" closed-gas model loads"))continue;
            const QString read="define vane_gradient real; vane_gradient := ggrad_gas.value;";
            check(command(typed,read),label+" read authoritative gradient integral");
            double measured=NAN;
            for(const auto &v:typed.stateValues["parameters"].toArray()) {
                const auto p=v.toObject();if(p["name"]=="vane_gradient")measured=p["value"].toString().toDouble();
            }
            // Polygonal diamond annulus, outer .55/inner .15, half-height .1:
            // V=4*(.55^2-.15^2)*.1=.112; int z^2=V*.1^2/3.
            const double exact=(coefficient=="published"?1.0:0.5)*0.112*0.01;
            log<<label<<" integral "<<QString::number(measured,'g',17)<<" exact "<<QString::number(exact,'g',17)<<'\n';
            check(near(measured,exact,1e-10),label+" analytic cubic field integral1e-10");
            check(replay(label,path,read,energy(typed)),label+" fresh CLI1e-12");
        }
        save(name+"-typed-stdout.txt",typed.stdoutBytes);
        save(name+"-typed-stderr.txt",typed.stderrBytes);
        typed.stop();
        check(wait([&]{return typed.finished;},10000),name+" independent engine cleanup");
    }
    return passed?0:2;
}
