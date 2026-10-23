#include "shell.h"
#include "engine.h"
#include "researchpanel.h"
#include "ribbon.h"
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTextStream>
#include <QtTest/QTest>
int verifyResearchUi(Shell &shell,Engine &,const QString &directory)
{
    QDir().mkpath(directory);QFile logFile(directory+"/checks.txt");if(!logFile.open(QIODevice::WriteOnly|QIODevice::Text))return 2;QTextStream log(&logFile);bool pass=true;
    auto check=[&](bool ok,const QString &message){log<<(ok?"PASS ":"FAIL ")<<message<<'\n';log.flush();pass&=ok;};
    check(QGuiApplication::platformName()=="windows"&&shell.viewport->isValid()&&!shell.viewport->renderer.toLower().contains("software"),"native hardware OpenGL");log<<"renderer "<<shell.viewport->renderer<<" DPR "<<shell.devicePixelRatioF()<<'\n';
    const auto root=QDir(directory).absoluteFilePath("project");QDir().mkpath(root+"/runs");
    check(QFile::copy(QString(EVOLVER_SOURCE_ROOT)+"/research/veal-2026/research.json",root+"/research.json"),"copy Veal manifest into isolated project");
    check(QFile::copy(QString(EVOLVER_SOURCE_ROOT)+"/research/veal-2026/runs/ledger.csv",root+"/runs/ledger.csv"),"copy committed ledger");
    shell.startUntitledDesign();shell.runRibbonAction("research.workspace");auto panel=static_cast<ResearchPanel *>(shell.findChild<QWidget *>("researchPanel"));
    check(panel->openProject(root),"production panel opens copied project");QTest::qWait(200);
    auto table=panel->findChild<QTableWidget *>("researchScoreboard");auto filter=panel->findChild<QComboBox *>("researchFilter");QString why;auto project=Research::loadProject(root,&why);
    check(project&&table&&table->rowCount()==project->targets.size(),"scoreboard row count equals Veal targets");check(shell.ribbon->currentTab()=="RESEARCH","Research dock and sixth task tab synchronized");
    if(!project||!table||!filter)return 1;
    int matlab=0;for(const auto &t:project->targets)matlab+=t.tool.compare("matlab",Qt::CaseInsensitive)==0;filter->setCurrentIndex(2);check(table->rowCount()==matlab&&matlab>0,"MATLAB filter uses target producer");filter->setCurrentIndex(0);
    project->targets[0].status="discrepancy";QElapsedTimer timer;timer.start();const bool saved=Research::saveProject(*project,&why);check(saved,"external atomic manifest save: "+why);
    while(timer.elapsed()<2000&&table->item(0,6)->text()!="discrepancy")QTest::qWait(20);
    check(table->item(0,6)->text()=="discrepancy"&&timer.elapsed()<2000,"disk status appears within two seconds");
    project=Research::loadProject(root,&why);project->targets[0].gate.kind="review";const bool prepared=Research::saveProject(*project,&why);check(prepared,"prepare explicit human review fixture: "+why);timer.restart();while(timer.elapsed()<2000&&panel->project&&panel->project->targets[0].gate.kind!="review")QTest::qWait(20);table->selectRow(0);
    if(auto approve=panel->findChild<QPushButton *>("researchApprove"))approve->click();project=Research::loadProject(root,&why);
    check(project&&!project->targets[0].review.isEmpty()&&project->targets[0].status=="discrepancy","review approval writes identity and time without fabricating numerical status: "+panel->findChild<QLabel *>("researchMessage")->text());
    if(auto run=panel->findChild<QPushButton *>("researchRun"))run->click();auto prompt=shell.findChild<QLabel *>("agentResearchPrompt");check(prompt&&prompt->text()==QApplication::clipboard()->text()&&prompt->text().contains(project->targets[0].id)&&prompt->text().contains(root),"selected agent prompt copied and shown with target and project");
    auto discrepancies=panel->findChild<QTableWidget *>("researchDiscrepancies");if(discrepancies&&discrepancies->rowCount()){discrepancies->setCurrentCell(0,2);discrepancies->item(0,2)->setText("under_review");panel->findChild<QPushButton *>("researchSaveDiscrepancy")->click();project=Research::loadProject(root,&why);check(project->discrepancies[0].toObject()["status"]==QJsonValue("under_review"),"discrepancy edit persists through shared serializer");}
    shell.runRibbonAction("research.report");check(QFile::exists(root+"/reports/replication.md"),"Build report uses registered research tool");
    shell.findChild<QDockWidget *>("agentDock")->hide();shell.runRibbonAction("research.workspace");shell.resize(1400,900);shell.resizeDocks({shell.designResearchDock},{650},Qt::Horizontal);QTest::qWait(200);shell.grab().save(directory+"/window.png");panel->grab().save(directory+"/scoreboard.png");
    log<<"RESULT "<<(pass?"PASS":"FAIL")<<'\n';return pass?0:1;
}
