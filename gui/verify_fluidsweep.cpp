#include "verify_workspacecommon.h"
#include "commandhistory.h"
#include "shell.h"
#include "engine.h"
#include "fluid/sweepplot.h"
#include "authoring/validation.h"
#include "verify_sync.h"
#include "verifycapture.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QLabel>
#include <QListWidget>
#include <QProcess>
#include <QRegularExpression>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextStream>
#include <QtTest/QTest>

int verifyFluidSweep(Shell &shell,Engine &engine,const QString &directory)
{
    using namespace Fluid;
    QDir().mkpath(directory);QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));if(!checks.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&checks);bool passed=true;
    auto check=[&](bool ok,const QString &name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';log.flush();passed&=ok;};
    auto wait=[&](auto pred,int limit=60000){QElapsedTimer t;t.start();while(!pred()&&t.elapsed()<limit)QTest::qWait(10);return pred();};
    auto settle=[&]{return wait([&]{return engine.failed||engine.finished||(engine.ready&&!engine.busy());})&&!engine.failed&&!engine.finished;};
    auto click=[&](QString name){auto b=shell.findChild<QPushButton *>(name);check(b&&b->isEnabled(),name+" enabled");if(b&&b->isEnabled())b->click();};
    auto save=[&](QString name,QByteArray bytes){QFile f(out.filePath(name));return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();};
    check(settle(),"real engine ready");
    auto d=FluidDesign::empty();d.units.system="dimensionless";d.gravity.enabled=false;d.mesh.targetLength="0.2";d.study.refinements=0;d.study.iterations=1;
    d.fluids[0].density="1";d.fluids[1].density="0";d.fluids[1].tension="1";
    Feature tank;tank.id=Authoring::newAuthorId();tank.name="Tank";tank.kind=FeatureKind::DomedTank;tank.role=Role::Wall;
    tank.dims={{"radius","1"},{"length","1.2"},{"low_aspect","0.5"},{"high_aspect","0.5"},{"wall","0.05"}};
    Feature bubble;bubble.id=Authoring::newAuthorId();bubble.name="Bubble";bubble.kind=FeatureKind::Box;bubble.role=Role::Gas;bubble.fluid=d.fluids[1].id;
    bubble.dims={{"width","0.2"},{"depth","0.2"},{"height","0.2"}};
    d.features={tank,bubble};d.angles={{bubble.fluid,tank.id,"0"}};
    d.parameters.append({Authoring::newAuthorId(),"probe","0",true});
    WorkspaceEvidence::selector(shell)->setCurrentIndex(2);shell.design=d;shell.designUndo.clear();shell.renderDesign();shell.showDesignPanel("Study");
    const auto energy=engine.stateValues["total_energy"];
    const auto revision=engine.stateRevision;
    click("designStudySweep");auto dialog=shell.findChild<QDialog *>("designSweepDialog");
    check(dialog&&dialog->windowTitle()=="Sweep","production Sweep dialog");if(!dialog)return 1;
    check(dialog->findChild<QLineEdit *>("designSweepFrom")->text()=="0.8"&&dialog->findChild<QLineEdit *>("designSweepTo")->text()=="0.2"&&dialog->findChild<QLineEdit *>("designSweepStep")->text()=="0.05","default range");
    auto variable=dialog->findChild<QComboBox *>("designSweepVariable");check(variable->findData("probe")>=0,"runtime variable listed");
    dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Cancel)->click();QTest::qWait(20);
    check(shell.design.sameDocument(d)&&shell.designUndo.count()==0,"Cancel leaves document and Undo unchanged");
    click("designStudySweep");dialog=shell.findChild<QDialog *>("designSweepDialog");
    auto set=[&](QString name,QString value){dialog->findChild<QLineEdit *>(name)->setText(value);};
    set("designSweepFrom","0.998");set("designSweepTo","0.9978");set("designSweepStep","0");
    auto buttons=dialog->findChild<QDialogButtonBox *>();buttons->button(QDialogButtonBox::Ok)->click();
    check(dialog->isVisible()&&!dialog->findChild<QLabel *>("designSweepError")->text().isEmpty()&&shell.designUndo.count()==0,"invalid step refused before commit");
    set("designSweepStep","0.0001");set("designSweepPushBond","0.001");
    dialog->findChild<QSpinBox *>("designSweepIterations")->setValue(1);
    dialog->findChild<QListWidget *>("designSweepPushes")->item(3)->setCheckState(Qt::Checked);
    dialog->grab().save(out.filePath("sweep-dialog.png"));
    buttons->button(QDialogButtonBox::Ok)->click();QTest::qWait(30);
    const auto configured=shell.design;
    check(shell.designUndo.count()==1&&configured.sweep.body==bubble.id&&configured.sweep.pushes.size()==1,"OK stores one document edit");
    shell.designUndo.undo();check(shell.design.sameDocument(d),"Sweep Undo");shell.designUndo.redo();check(shell.design.sameDocument(configured),"Sweep Redo");
    check(engine.stateRevision==revision&&engine.stateValues["total_energy"]==energy,"configuration leaves live engine unchanged");
    check(!shell.runFluidSweep(),"unapplied sweep refused");
    click("designStudy_generate");check(shell.generatedStudy&&shell.generatedStudy->errors.isEmpty(),"configured sweep generates typed Program");
    if(!shell.generatedStudy||!shell.generatedStudy->errors.isEmpty())return 1;
    QString why;check(shell.saveDesign(out.filePath("sweep.evfd"),&why),"save design for Apply: "+why);
    const auto source=shell.designFileBytes(nullptr);check(save("sweep.fe",source),"save generated fixture");
    click("designStudy_apply");check(wait([&]{return !shell.studyValidation;})&&settle(),"Apply finishes");
    check(shell.loadedDesignHash==configured.sha256Hex()&&shell.canRunSweep(),"applied provenance enables Run sweep");
    shell.showDesignPanel("Results");shell.showDesignPanel("Study");click("designStudyRunSweep");
    check(wait([&]{return !shell.fluidSweepActive;},120000)&&settle(),"streamed sweep completes");
    const auto rows=shell.fluidSweepRows;
    check(rows.size()==6,"three values and two starts arrive exactly once");
    bool recorded=false;for(const auto &r:shell.historyRecords)recorded|=r.origin=="Fluid Sweep"&&r.command.contains("fluid_sweep()");
    check(recorded,"visible sweep command retained in History");
    for(const auto &row:shell.historyRecords)
        if(row.origin=="Fluid Sweep" && row.command.contains("fluid_sweep()"))
            check(row.attached() && row.replay==CommandHistory::Replay::Command &&
                  row.dependency==CommandHistory::Dependency::None,
                  "attached sweep remains executable without a temporary dependency");
    shell.showDesignPanel("Results");QTest::qWait(100);
    auto table=shell.findChild<QTableWidget *>("fluidSweepTable");check(table&&table->rowCount()==rows.size(),"Results table reflects streamed rows");
    auto column=shell.findChild<QComboBox *>("fluidSweepColumn");check(column!=nullptr,"plot column control");
    if(column)column->setCurrentIndex(6);
    auto plot=dynamic_cast<SweepPlot *>(shell.findChild<QWidget *>("fluidSweepPlot"));if(plot){plot->repaint();QTest::qWait(100);}
    check(plot&&plot->drawnSeries().series.size()==2&&plot->drawnSeries().bands.size()==3,"plot draws two starts and three bands");
    check(shell.exportFluidSweep(out.filePath("sweep.csv")),"CSV export succeeds");
    QFile csv(out.filePath("sweep.csv"));check(csv.open(QIODevice::ReadOnly)&&csv.readAll()==sweepCsv(rows),"CSV exact published values and units");
    shell.viewport->fit();QTest::qWait(100);
    check(Verify::captureWindow(&shell,out,"sweep-results"),"full window Results capture");
    const double finalEnergy=engine.stateValues["total_energy"].toString().toDouble();
    Engine independent(nullptr);independent.options=engine.options;independent.launch(engine.executablePath(),out.filePath("sweep.fe"),engine.workingDirectory());
    check(wait([&]{return independent.failed||independent.ready;})&&!independent.failed,"independent engine loads");
    check(independent.submit("fluid_sweep()")&&wait([&]{return independent.ready&&!independent.busy();},120000)&&verifyOutputBarrier(independent),"independent typed sweep completes");
    const auto independentRows=parseSweep(QString::fromUtf8(independent.stdoutBytes));
    check(!rows.isEmpty()&&sweepCsv(independentRows)==sweepCsv(rows),"every typed-engine sweep field agrees exactly");
    const double typedEnergy=independent.stateValues["total_energy"].toString().toDouble();
    check(std::fabs(typedEnergy-finalEnergy)<=1e-12*std::fabs(finalEnergy),"independent final energy agrees at 1e-12 relative");
    save("typed-stdout.txt",independent.stdoutBytes);independent.stop();check(wait([&]{return independent.finished;}),"independent engine closes");
    QProcess cli;cli.setWorkingDirectory(engine.workingDirectory());auto arguments=engine.options;arguments.append(out.filePath("sweep.fe"));cli.start(QFileInfo(engine.executablePath()).dir().filePath("evolver.exe"),arguments);
    check(cli.waitForStarted(),"fresh CLI starts");cli.write("fluid_sweep()\nprintf \"SWEEP_FINAL_ENERGY %.17g\\n\",total_energy\nq\nq\n");cli.closeWriteChannel();
    check(wait([&]{return cli.state()==QProcess::NotRunning;},120000)&&cli.exitCode()==0,"fresh CLI completes");
    const auto cliBytes=cli.readAllStandardOutput();save("cli-stdout.txt",cliBytes);
    check(!rows.isEmpty()&&sweepCsv(parseSweep(QString::fromUtf8(cliBytes)))==sweepCsv(rows),"every fresh CLI sweep field agrees exactly");
    const auto match=QRegularExpression("SWEEP_FINAL_ENERGY ([-+0-9.eE]+)").match(QString::fromUtf8(cliBytes));
    const double cliEnergy=match.captured(1).toDouble();
    check(match.hasMatch()&&std::fabs(cliEnergy-finalEnergy)<=1e-12*std::fabs(finalEnergy),"fresh CLI final energy agrees at 1e-12 relative");
    log<<"Final energy GUI "<<QString::number(finalEnergy,'g',17)<<" typed "<<QString::number(typedEnergy,'g',17)<<" CLI "<<QString::number(cliEnergy,'g',17)<<'\n';
    // Exercise presentation of a crossing using a labelled synthetic row only;
    // this is not physics evidence and never changes the engine.
    if(!rows.isEmpty()){shell.fluidSweepRows[0].crossings=1;shell.renderDesignPanels();
        auto warning=shell.findChild<QLabel *>("fluidSweepWarning");auto red=shell.findChild<QTableWidget *>("fluidSweepTable");
        check(warning&&warning->text()=="obstacle crossings: refine or reduce step"&&red&&red->item(0,0)->foreground().color()==QColor(180,0,0),"crossing row red with actionable banner (synthetic display fixture)");shell.fluidSweepRows=rows;}
    check(shell.runFluidSweep(),"second sweep starts");shell.requestStop();
    check(wait([&]{return !shell.fluidSweepActive;},60000)&&settle(),"Stop retires sweep and engine remains usable");
    // Split pipe chunks and trailing output after completion, without asking
    // the engine to fabricate a diagnostic. This is a transport/view fixture.
    shell.fluidSweepRows.clear();shell.fluidSweepBuffer.clear();shell.fluidSweepStarted=false;shell.fluidSweepActive=true;shell.fluidSweepToken="split_fixture";
    shell.receiveSweepOutput("FLUID_SWEEP,1,0,none,1,0,0,0,0,0,0,1,0,1\nSWEEP_BEGIN_split_fixture\nFLUID_SW");
    check(shell.fluidSweepRows.isEmpty(),"ignore output before begin marker and buffer incomplete line (synthetic)");
    shell.receiveSweepOutput("EEP,0.8,0,none,1,0,0,0,0,0,0,1,0,1\r\nSWEEP_END_split_fixture\n");
    shell.receiveSweepOutput("FLUID_SWEEP,0.7,0,none,1,0,0,0,0,0,0,1,0,1\n");
    check(shell.fluidSweepRows.size()==1&&!shell.fluidSweepActive,"split line parsed once; ignore output after end marker (synthetic)");
    shell.fluidSweepRows=rows;
    auto changed=shell.design;changed.sweep.step="0.0002";shell.applyDesignEdit(changed,"Verifier sweep edit");
    check(!shell.canRunSweep()&&!shell.runFluidSweep(),"changed provenance refuses Run sweep");
    save("engine-stdout.txt",engine.stdoutBytes);
    shell.designUndo.undo();check(shell.canRunSweep(),"Undo restores matched applied design");
    const auto executable=engine.executablePath(),working=engine.workingDirectory();
    engine.stop();check(wait([&]{return engine.finished;}),"old engine closes before replacement");
    auto replacement=new Engine(&shell);replacement->options=engine.options;shell.attachEngine(replacement);
    check(shell.loadedDesignHash.isEmpty()&&shell.loadedDesignGeneration==0&&!shell.canRunSweep()&&!engine.printed,"replacement session cannot inherit applied sweep provenance or old output callback");
    replacement->launch(executable,QDir(working).filePath("fe/cube.fe"),working);
    check(wait([&]{return replacement->failed||replacement->ready;})&&!replacement->failed&&!shell.canRunSweep(),"fresh real engine remains unapplied for Sweep");
    // FIX-503: a configured sweep, then Apply without Generate.
    shell.generatedStudy.reset();shell.generatedDesignHash.clear();shell.showDesignPanel("Study");QTest::qWait(50);
    auto runButton=[&]{return shell.findChild<QPushButton *>("designStudyRunSweep");};
    check(!shell.designFacts().engineReady||(shell.designFacts().sweepConfigured&&!Fluid::sweepPrerequisite(shell.designFacts()).startsWith("Configure")),"a configured sweep is not asked for again before Apply");
    check(runButton()&&!runButton()->isEnabled(),"Run sweep is off before Apply");
    click("designStudy_apply");check(wait([&]{return !shell.studyValidation;}),"Apply without Generate finishes");
    check(wait([&]{return shell.canRunSweep()&&runButton()&&runButton()->isEnabled();},30000),"Apply alone enables Run sweep: "+Fluid::sweepPrerequisite(shell.designFacts()));
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}
