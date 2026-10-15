// D-196: exercise the crowded reference model through the real GUI bridge.
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QCheckBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QLineEdit>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

int verifyTankReference(Shell &shell,Engine &engine,const QString &directory)
{
    QDir out(directory);out.mkpath(".");
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&checks);bool passed=true;
    auto check=[&](bool ok,const QString &name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';log.flush();passed&=ok;};
    auto save=[&](const QString &name,const QByteArray &bytes){QFile f(out.filePath(name));return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();};
    auto settle=[&]{
        QElapsedTimer timer;timer.start();
        do {
            QTest::qWait(20);
            if(engine.failed||engine.finished)return false;
        }while((!engine.ready||engine.busy()||!shell.elementQueue.isEmpty()||shell.elementQueryInFlight)&&timer.elapsed()<90000);
        return engine.ready&&!engine.busy()&&!shell.elementQueryInFlight;
    };
    check(QGuiApplication::platformName()=="windows"&&shell.windowHandle()&&shell.windowHandle()->isExposed()&&shell.frameGeometry().right()<0,"real native window exposed off desktop");
    check(shell.viewport->isValid()&&!shell.viewport->renderer.toLower().contains("software")&&!shell.viewport->renderer.toLower().contains("llvmpipe"),"real hardware OpenGL viewport");
    log<<"renderer "<<shell.viewport->renderer<<'\n';
    if(auto box=shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))box->setChecked(false);
    check(settle(),"initial engine ready");
    const auto model=QFileInfo("fe/vanetank.fe").absoluteFilePath();
    check(shell.runAction("startup.load",{{"path",model}},"Tank reference gate")&&settle(),"Open model loads unchanged vanetank and automatic inspection completes");
    check(!engine.failed&&shell.browsePage.value("elements").toArray().size()>0,"automatic element page leaves session alive");
    check(engine.stateValues.value("counts").toObject().value("facets").toString()=="12","initial cube has twelve facets");
    check(engine.haveGeometry&&shell.viewport->snapshot().valid,"initial bubble rendered");
    for(int type=ElementKey::Vertex;type<=ElementKey::Facetedge;++type) {
        check(shell.requestElementPage(type,0)&&settle(),QString("inspection page type %1 completes").arg(type));
        check(!shell.browsePage.value("elements").toArray().isEmpty(),QString("inspection page type %1 is nonempty").arg(type));
    }
    auto energy=[&]{return engine.stateValues.value("total_energy").toString().toDouble();};
    const double initial=energy();
    check(shell.runAction("evolve.go",{{"count","10"}},"Tank reference gate")&&settle(),"Run iterations remains usable after import and inspection");
    check(energy()<initial,"evolution lowers initial cube energy");
    check(shell.runAction("mesh.refine",{},"Tank reference gate")&&settle(),"Refine action remains usable");
    check(shell.runAction("evolve.go",{{"count","10"}},"Tank reference gate")&&settle(),"Run iterations works after refinement");
    check(engine.stateValues.value("counts").toObject().value("facets").toString()=="48","refined bubble has forty-eight facets");
    const double stepped=energy();
    // Reload the original model before exercising its documented preparation.
    check(shell.runAction("startup.load",{{"path",model}},"Tank reference gate")&&settle(),"reference reload and automatic inspection remain usable");
    shell.input->setText("gomesh");QTest::keyClick(shell.input,Qt::Key_Return);
    check(settle(),"documented gomesh command completes through console");
    const double meshed=energy();
    check(engine.stateValues.value("counts").toObject().value("facets").toString().toInt()>=3072,"gomesh refines initial bubble");
    check(engine.haveGeometry&&shell.viewport->snapshot().valid&&shell.viewport->snapshot().facets.size()>=3072,"evolved bubble rendered");
    shell.viewport->grabFramebuffer().save(out.filePath("bubble.png"));
    shell.input->setText("vanecheck(); report()");QTest::keyClick(shell.input,Qt::Key_Return);
    check(settle(),"vanecheck and report remain usable after evolution");

    QProcess cli;cli.setWorkingDirectory(QDir::currentPath());
    auto environment=QProcessEnvironment::systemEnvironment();environment.insert("EVOLVERPATH",engine.searchPath());cli.setProcessEnvironment(environment);
    const auto executable=QFileInfo(engine.executablePath()).dir().filePath("evolver.exe");
    cli.start(executable,{"-p1","-x",model});
    const bool started=cli.waitForStarted(5000);
    if(started) {
        cli.write("g 10\nr\ng 10\nprintf \"TANK_STEP %.17g\\n\",total_energy\n");
        cli.write(("load \""+QDir::fromNativeSeparators(model)+"\"\n").toUtf8());
        cli.write("gomesh\nprintf \"TANK_MESH %.17g %d\\n\",total_energy,facet_count\nq\nq\n");
        cli.closeWriteChannel();
    }
    bool done=started&&cli.waitForFinished(90000);
    if(!done){cli.kill();cli.waitForFinished(5000);}
    const auto output=cli.readAllStandardOutput();
    save("cli-stdout.txt",output);save("cli-stderr.txt",cli.readAllStandardError());
    check(done&&cli.exitStatus()==QProcess::NormalExit&&cli.exitCode()==0,"independent plain CLI evolution completes");
    const auto step=QRegularExpression("TANK_STEP ([0-9.eE+-]+)").match(QString::fromUtf8(output));
    const auto mesh=QRegularExpression("TANK_MESH ([0-9.eE+-]+) ([0-9]+)").match(QString::fromUtf8(output));
    check(step.hasMatch()&&std::abs(stepped-step.captured(1).toDouble())<=1e-12*std::abs(stepped),"GUI step/refine energy matches plain CLI at 1e-12");
    check(mesh.hasMatch()&&std::abs(meshed-mesh.captured(1).toDouble())<=1e-12*std::abs(meshed),"GUI gomesh energy matches plain CLI at 1e-12");
    log<<"step energy "<<QString::number(stepped,'g',17)<<" gomesh energy "<<QString::number(meshed,'g',17)<<'\n';
    save("stdout.txt",engine.stdoutBytes);save("stderr.txt",engine.stderrBytes);save("events.jsonl",engine.records.join('\n').toUtf8());
    engine.stop();QElapsedTimer closing;closing.start();while(!engine.finished&&closing.elapsed()<10000)QTest::qWait(20);
    check(engine.finished&&!engine.failed,"clean acknowledged engine shutdown");
    shell.hide();log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}
