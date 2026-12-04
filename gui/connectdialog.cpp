#include "theme.h"
#include "connectdialog.h"
#include "shell.h"
#include "engine.h"
#include "install.h"
#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#ifndef EVOLVER_MCP_BUILD_PATH
#define EVOLVER_MCP_BUILD_PATH ""
#endif
QString evolverMcpExecutable()
{
    auto server=QDir(QCoreApplication::applicationDirPath()).filePath("evolver-mcp.exe");
    if(Install::root().isEmpty()&&QFileInfo::exists(EVOLVER_MCP_BUILD_PATH))server=QString(EVOLVER_MCP_BUILD_PATH);
    return QFileInfo(server).absoluteFilePath();
}
void showConnectDialog(Shell &shell)
{
    auto dialog=new QDialog(&shell);dialog->setObjectName("connectAgentDialog");dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setWindowTitle("Connect an agent");auto layout=new QVBoxLayout(dialog);
    const auto server=evolverMcpExecutable();
    const auto engine=shell.engine?shell.engine->executablePath():QString();auto root=shell.property("researchProject").toString();if(root.isEmpty())root=QDir::currentPath();
    auto label=[&](const QString &text){auto l=new QLabel(text);l->setTextFormat(Qt::PlainText);l->setWordWrap(true);l->setTextInteractionFlags(Qt::TextSelectableByMouse);layout->addWidget(l);return l;};
    label("1. Choose the project and server\nProject: "+root+"\nServer: "+server+"\nEngine: "+engine+"\nAuto mode asks before attaching to an enabled window; otherwise it uses private engines.");
    const QJsonArray args{"--mode","auto","--engine",engine,"--project",root};const QJsonObject configuration{{"mcpServers",QJsonObject{{"evolver",QJsonObject{{"command",server},{"args",args}}}}}};const auto config=QString::fromUtf8(QJsonDocument(configuration).toJson());
    label("2. Add this server in your agent client");auto text=new QPlainTextEdit(config);text->setReadOnly(true);text->setObjectName("connectConfiguration");layout->addWidget(text);
    auto copy=[&](QString title,QString object,QString content){auto button=new QPushButton(title);button->setObjectName(object);layout->addWidget(button,0,Qt::AlignLeft);Theme::setRole(button,"command","copy");QObject::connect(button,&QPushButton::clicked,dialog,[content]{QApplication::clipboard()->setText(content);});};
    copy("Copy server path","connectCopyPath",server);copy("Copy Claude Desktop config","connectCopyConfig",config);
    label("3. Test the installed server, then connect in your client");auto status=label("Test runs evolver-mcp --version.");status->setObjectName("connectStatus");auto test=new QPushButton("Test connection");test->setObjectName("connectTest");Theme::setRole(test,"primary","play");layout->addWidget(test);auto process=new QProcess(dialog);auto deadline=new QTimer(process);deadline->setSingleShot(true);
    QObject::connect(deadline,&QTimer::timeout,process,[process]{if(process->state()!=QProcess::NotRunning)process->kill();});
    QObject::connect(test,&QPushButton::clicked,dialog,[=]{if(!QFileInfo::exists(server)){status->setText("Server executable is missing: "+server);return;}test->setEnabled(false);status->setText("Starting server version check…");process->start(server,{"--version"});deadline->start(5000);});
    QObject::connect(process,&QProcess::errorOccurred,dialog,[=](QProcess::ProcessError){deadline->stop();status->setText(process->errorString());test->setEnabled(true);});
    QObject::connect(process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),dialog,[=](int code,QProcess::ExitStatus exit){deadline->stop();status->setText((code==0&&exit==QProcess::NormalExit?"Connected executable: ":"Version check failed: ")+QString::fromUtf8(process->readAllStandardOutput().left(4096))+QString::fromUtf8(process->readAllStandardError().left(4096)));test->setEnabled(true);});
    auto close=new QDialogButtonBox(QDialogButtonBox::Close);layout->addWidget(close);Theme::styleButtonBox(close);QObject::connect(close,&QDialogButtonBox::rejected,dialog,&QDialog::reject);dialog->resize(680,620);dialog->open();
}
