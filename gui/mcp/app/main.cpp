#include "mcp/hosttools.h"
#include "mcp/version.h"
#include "mcp/stdiotransport.h"
#include "mcp/sessions.h"
#include "mcp/tools_core.h"
#include "mcp/tools_actions.h"
#include "mcp/tools_design.h"
#include "mcp/tools_study.h"
#include "mcp/jobs.h"
#include "mcp/sweepplan.h"
#include "mcp/tools_export.h"
#include "mcp/tools_replay.h"
#include "mcp/tools_physics.h"
#include "mcp/tools_topology.h"
#include "mcp/tools_criticalfill.h"
#include "mcp/tools_research.h"
#include "mcp/relay.h"
#include "install.h"
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTextStream>
int main(int argc,char **argv)
{
    QCoreApplication app(argc,argv); QCoreApplication::setApplicationName("evolver-mcp");
    QCommandLineParser parser; parser.addHelpOption();
    auto option=[&](const QString &name,const QString &description,const QString &value=QString(),const QString &initial=QString()) {
        parser.addOption(QCommandLineOption(QStringList{name},description,value,initial));
    };
    option("version","Print server and catalog versions"); option("mode","headless, attach or auto","mode","auto");
    option("attach","Attach to the advertised window PID (requires its consent)","pid");
    option("client","Client label shown by window consent","name","evolver-mcp relay");
    option("engine","Engine executable","path"); option("project","Writable project root","directory",QDir::currentPath());
    option("cli","CLI executable for fresh replay","path");
    option("root","Additional read-only root (repeatable)","directory"); option("toolsets","Enabled comma-separated toolsets","sets");
    option("engines","Maximum engines","count"); option("allow-external","Allow external processes in owned engines"); option("log","Append server events to a project log","file");
    parser.process(app);
    if(parser.isSet("version")) { QTextStream(stdout)<<"evolver-mcp "<<Mcp::serverVersion()<<" catalog "<<Mcp::catalogVersion()<<'\n'; return 0; }
    auto fail=[](const QString &why) { QTextStream(stderr)<<why<<'\n'; return 2; };
    if(!QStringList{"headless","auto","attach"}.contains(parser.value("mode"))) return fail("Invalid --mode");
    const auto mode=parser.isSet("attach")?QString("attach"):parser.value("mode");
    if(parser.isSet("attach") && parser.value("mode")=="headless") return fail("--attach conflicts with headless mode");
    if(mode!="headless") {
        qint64 pid=0; if(parser.isSet("attach")) { bool ok=false; pid=parser.value("attach").toLongLong(&ok); if(!ok || pid<=0 || pid>0xffffffffLL) return fail("Invalid --attach PID"); }
        const auto records=Mcp::discoverAgents(); std::optional<Mcp::AgentDiscovery> record;
        for(const auto &r:records) if(!pid || r.pid==pid) { record=r; break; }
        QString why="No live automation window advertised"; Mcp::Relay relay;
        if(record && relay.attach(*record,parser.value("client"),&why)) { QTextStream(stderr)<<"MCP mode: attached to window "<<record->pid<<'\n'; return relay.run(); }
        if(mode=="attach") return fail(why);
        QTextStream(stderr)<<"MCP mode: headless (auto fallback: "<<why<<")\n";
    } else QTextStream(stderr)<<"MCP mode: headless\n";
    Mcp::Policy policy; policy.sandbox=!parser.isSet("allow-external");
    if(parser.isSet("engines")) { bool ok; const int n=parser.value("engines").toInt(&ok); if(!ok || n<1) return fail("Invalid --engines"); policy.budget.engines=n; }
    const QString project=QFileInfo(parser.value("project")).absoluteFilePath();
    if(!QFileInfo(project).isDir()) return fail("Project must be an existing directory");
    policy.addRoot(project,true);
    const QDir binary(QCoreApplication::applicationDirPath()); const QDir repo(binary.absoluteFilePath("../../.."));
    for(const auto &root:QStringList{repo.filePath("fe"),repo.filePath("doc"),repo.filePath("gui/fluid/templates")}) if(QFileInfo(root).isDir()) policy.addRoot(root,false);
    for(const auto &root:parser.values("root")) { if(!QFileInfo(root).isDir()) return fail("Read root does not exist"); policy.addRoot(root,false); }
    QString engine=parser.value("engine");
    if(engine.isEmpty()) {
        const QString packaged=Install::root();
        engine=packaged.isEmpty()?repo.filePath("build-native/bin/evolver-engine.exe"):QDir(packaged).filePath("evolver-engine.exe");
    }
    engine=QFileInfo(engine).absoluteFilePath();
    if(!QFileInfo(engine).isFile()) return fail("Engine executable not found; use --engine");
    QString cli=parser.value("cli");
    if(cli.isEmpty()) cli=Install::root().isEmpty()?repo.filePath("build-native/bin/evolver.exe"):QDir(Install::root()).filePath("evolver.exe");
    cli=QFileInfo(cli).absoluteFilePath();
    Mcp::ToolRegistry tools; const QString selected=parser.value("toolsets");
    if(!selected.isEmpty()) { const auto sets=selected.split(',',Qt::SkipEmptyParts); tools.setEnabledToolsets(QSet<QString>(sets.begin(),sets.end())); }
    Mcp::ResourceRegistry resources; Mcp::PromptRegistry prompts;
    Mcp::EnginePool pool(engine,project,policy); Mcp::SessionManager sessions(pool,policy,project);
    Mcp::JobManager jobs; jobs.hourBudget=policy.budget.jobHours;
    Mcp::registerHostTools(tools,resources,sessions,pool,jobs,cli);
    QFile log; if(parser.isSet("log")) { QString why; log.setFileName(policy.resolve(parser.value("log"),project)); if(!policy.canWrite(log.fileName(),&why) || !log.open(QIODevice::WriteOnly|QIODevice::Append)) return fail("Cannot open project log: "+why); }
    Mcp::StdioTransport transport; Mcp::McpServer server(tools,resources,prompts,transport);
    QObject::connect(&server,&Mcp::McpServer::initialized,&app,[&](const QString &client,const QString &) { sessions.clientName=client; });
    QObject::connect(&server,&Mcp::McpServer::callFinished,&app,[&](const QString &name,bool error,qint64 ms) { if(log.isOpen()) { log.write((name+" "+(error?"error":"ok")+" "+QString::number(ms)+"ms\n").toUtf8()); log.flush(); } });
    transport.start([&server](const QByteArray &line) { server.receive(line); });
    return app.exec();
}
