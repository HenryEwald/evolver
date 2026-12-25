#include "shell.h"
#include "engine.h"
#include "researchpanel.h"
#include "ribbon.h"
#include "mcp/version.h"
#include "verifyclipboard.h"
#include <QMessageBox>
#include <QTimer>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#include <QCryptographicHash>
#include <QDialog>
#include <QImage>
#include <QPainter>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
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
    project=Research::loadProject(root,&why);project->targets[0].gate.kind="review";bool prepared=Research::saveProject(*project,&why);for(int attempt=0;!prepared&&attempt<20;++attempt){QTest::qWait(100);prepared=Research::saveProject(*project,&why);}check(prepared,"prepare explicit human review fixture: "+why);timer.restart();while(timer.elapsed()<2000&&panel->project&&panel->project->targets[0].gate.kind!="review")QTest::qWait(20);table->selectRow(0);
    if(auto approve=panel->findChild<QPushButton *>("researchApprove"))approve->click();project=Research::loadProject(root,&why);
    check(project&&!project->targets[0].review.isEmpty()&&project->targets[0].status=="discrepancy","review approval writes identity and time without fabricating numerical status: "+panel->findChild<QLabel *>("researchMessage")->text());
    QString copied;if(auto run=panel->findChild<QPushButton *>("researchRun"))copied=Verify::copiedText([&]{run->click();});auto prompt=shell.findChild<QLabel *>("agentResearchPrompt");check(prompt&&prompt->text()==copied&&prompt->text().contains(project->targets[0].id)&&prompt->text().contains(root),"selected agent prompt copied and shown with target and project");
    auto discrepancies=panel->findChild<QTableWidget *>("researchDiscrepancies");if(discrepancies&&discrepancies->rowCount()){discrepancies->setCurrentCell(0,2);discrepancies->item(0,2)->setText("under_review");panel->findChild<QPushButton *>("researchSaveDiscrepancy")->click();project=Research::loadProject(root,&why);check(project->discrepancies[0].toObject()["status"]==QJsonValue("under_review"),"discrepancy edit persists through shared serializer: "+panel->findChild<QLabel *>("researchMessage")->text());}
    shell.runRibbonAction("research.report");check(QFile::exists(root+"/reports/replication.md"),"Build report uses registered research tool");
    shell.findChild<QDockWidget *>("agentDock")->hide();shell.runRibbonAction("research.workspace");shell.resize(1400,900);shell.resizeDocks({shell.designResearchDock},{650},Qt::Horizontal);QTest::qWait(200);shell.grab().save(directory+"/window.png");panel->grab().save(directory+"/scoreboard.png");
    // Synthetic review evidence in this disposable copy; no thesis approval.
    const auto target=project->targets[0].id,figures=root+"/figures/"+target;QDir().mkpath(figures);
    auto write=[&](const QString &path,const QByteArray &bytes){QDir().mkpath(QFileInfo(path).absolutePath());QFile f(path);return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();};
    const QByteArray trace="x [1],y [1]\n0,0\n1,1\n";check(write(figures+"/trace.csv",trace),"write disposable synthetic trace");
    const QJsonObject calibration{{"x",QJsonObject{{"values",QJsonArray{0,1}},{"scale","linear"}}},{"y",QJsonObject{{"values",QJsonArray{0,1}},{"scale","linear"}}},{"trace_metadata",QJsonObject{{"text_reference",QJsonObject{{"x",0.5},{"y",0.5}}},{"reference_value",0.5},{"reference_error",0}}}};
    check(write(figures+"/calibration.json",QJsonDocument(calibration).toJson()),"write calibration and check-against-text evidence");
    QImage image(240,180,QImage::Format_RGB32);image.fill(Qt::white);{QPainter painter(&image);painter.setPen(Qt::blue);painter.drawLine(20,160,220,20);}check(image.save(figures+"/published.png")&&image.save(figures+"/overlay.png"),"write synthetic published and overlay images");
    const QJsonObject result{{"target",target},{"metrics",QJsonObject{{"synthetic",QJsonObject{{"value",0.5},{"unit","1"}}}}}};check(write(root+"/"+project->targets[0].result,QJsonDocument(result).toJson()),"write synthetic result metrics");
    shell.viewport->presentation.views.append({"Verification saved view",shell.viewport->camera.dimension,shell.viewport->camera.view});table->selectRow(0);shell.runRibbonAction("research.figures");QTest::qWait(100);auto figureDialog=shell.findChild<QDialog *>("researchFiguresDialog");
    check(figureDialog&&figureDialog->findChild<QLabel *>("figurePublished")&&!figureDialog->findChild<QLabel *>("figurePublished")->pixmap().isNull()&&figureDialog->findChild<QTableWidget *>("figureMetrics")->rowCount()==1,"Figures shows crop, overlay, calibration and result metrics");
    if(!figureDialog)return 1;
    figureDialog->findChild<QPushButton *>("figureApprove")->click();project=Research::loadProject(root,&why);const auto approved=project->targets[0].trace;const auto hash=QString::fromLatin1(QCryptographicHash::hash(trace,QCryptographicHash::Sha256).toHex());
    check(!approved["approved_by"].toString().isEmpty()&&!approved["approved_at"].toString().isEmpty()&&approved["sha256"]==QJsonValue(hash),"Figures approval persists user, UTC time and exact trace SHA256");
    check(write(figures+"/trace.csv",trace+"2,2\n"),"modify displayed trace externally");figureDialog->findChild<QPushButton *>("figureApprove")->click();check(figureDialog->findChild<QLabel *>("figureMessage")->text().contains("changed while displayed"),"approval refuses files changed after display");
    figureDialog->findChild<QPushButton *>("figureReject")->click();project=Research::loadProject(root,&why);check(project&&project->targets[0].trace["approved_by"].toString().isEmpty(),"Reject clears prior human approval: "+figureDialog->findChild<QLabel *>("figureMessage")->text()+(project?QString():" (load: "+why+")"));
    figureDialog->findChild<QPushButton *>("figureCapture")->click();timer.restart();while(timer.elapsed()<6000&&!QFile::exists(figures+"/replication.png.json"))QTest::qWait(20);QFile provenance(figures+"/replication.png.json");QJsonObject record;if(provenance.open(QIODevice::ReadOnly))record=QJsonDocument::fromJson(provenance.readAll()).object();
    check(QFile::exists(figures+"/replication.png")&&record["saved_view"]==QJsonValue("Verification saved view")&&record["display_only"].toBool(),"saved-view capture writes image and explicit display provenance");
#ifdef Q_OS_WIN
    provenance.close();
    {
        // FIX-404: another program holds the record, so neither file may change.
        auto bytes=[](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray(); };
        const auto image=figures+"/replication.png",sidecar=image+".json"; const auto oldRecord=bytes(sidecar);
        const QByteArray oldImage="an earlier image"; check(write(image,oldImage),"put a known earlier image in place");
        const auto listing=QDir(figures).entryList(QDir::Files); auto message=figureDialog->findChild<QLabel *>("figureMessage"); message->clear();
        const auto handle=CreateFileW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(sidecar).utf16()),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        auto replace=[&] {
            QTimer::singleShot(200,&shell,[] { if(auto box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) if(auto yes=box->button(QMessageBox::Yes)) yes->click(); });
            figureDialog->findChild<QPushButton *>("figureCapture")->click();
        };
        replace(); timer.restart(); while(timer.elapsed()<8000&&message->text().isEmpty())QTest::qWait(20);
        check(handle!=INVALID_HANDLE_VALUE&&message->text().contains("unchanged")&&bytes(image)==oldImage&&bytes(sidecar)==oldRecord&&QDir(figures).entryList(QDir::Files)==listing,"a record that cannot be replaced keeps the earlier image and record: "+message->text());
        CloseHandle(handle); replace(); timer.restart(); while(timer.elapsed()<8000&&bytes(sidecar)==oldRecord)QTest::qWait(20);
        check(bytes(image)!=oldImage&&bytes(sidecar)!=oldRecord&&QDir(figures).entryList(QDir::Files)==listing,"the same replacement then writes both files");
    }
#endif
    figureDialog->grab().save(directory+"/figures.png");figureDialog->reject();QTest::qWait(100);
    shell.runRibbonAction("help.connect_agent");QTest::qWait(100);auto connection=shell.findChild<QDialog *>("connectAgentDialog");check(connection!=nullptr,"production Connect dialog opens");if(!connection)return 1;
    const auto configText=Verify::copiedText([&]{connection->findChild<QPushButton *>("connectCopyConfig")->click();});const auto config=QJsonDocument::fromJson(configText.toUtf8()).object()["mcpServers"].toObject()["evolver"].toObject();check(QFileInfo::exists(config["command"].toString())&&config["args"].toArray().contains(root),"Claude config copies actual executable and project paths");
    connection->findChild<QPushButton *>("connectTest")->click();timer.restart();auto status=connection->findChild<QLabel *>("connectStatus");while(timer.elapsed()<6000&&!status->text().contains("catalog"))QTest::qWait(20);check(status->text().startsWith("Connected executable: evolver-mcp")&&status->text().contains("catalog "+Mcp::catalogVersion()),"Test connection runs current evolver-mcp --version asynchronously");connection->grab().save(directory+"/connect.png");connection->reject();
    log<<"RESULT "<<(pass?"PASS":"FAIL")<<'\n';return pass?0:1;
}
