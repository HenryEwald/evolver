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
#include "mcp/tools_catalog.h"
#include "mcp/runstore.h"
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
    option("engines","Maximum engines","count"); option("engine-threads","Worker threads of interactive sessions (1-256, at most the processors)","count"); option("allow-external","Allow external processes in owned engines"); option("log","Append server events to a project log","file");
    option("job-hours","Maximum project job hours","hours"); option("disk-gb","Maximum project disk GB","gb"); option("sweep-points","Maximum sweep points","count");
    option("recover-run","Recover an interrupted run without starting a server","id"); option("reason","Required recovery reason (at most 1000 characters)","text");
    option("ended-before","User-attested upper bound on the end time (ISO UTC)","time");
    option("activity","Additional project activity file (repeatable)","path"); option("evidence","Project evidence file (repeatable)","path");
    option("legacy-owner-exited","Attest that no host owns a run with no recorded owner");
    option("profile","Tool context: full lists every tool, lean lists core and loads others through tool_describe","profile");
    option("load","With --profile lean, toolsets listed from the start (comma-separated)","sets");
    parser.process(app);
    if(parser.isSet("version")) { QTextStream(stdout)<<"evolver-mcp "<<Mcp::serverVersion()<<" catalog "<<Mcp::catalogVersion()<<'\n'; return 0; }
    auto fail=[](const QString &why) { QTextStream(stderr)<<why<<'\n'; return 2; };
    const QString project=QFileInfo(parser.value("project")).absoluteFilePath();
    if(parser.isSet("recover-run")) {
        auto refused=[](const QString &why) { QTextStream(stderr)<<why<<'\n'; return 3; };
        if(!QFileInfo(project).isDir()) return refused("Project must be an existing directory");
        Mcp::RunRecovery request; request.reason=parser.value("reason"); request.now=QDateTime::currentDateTimeUtc(); request.alive=Mcp::processAlive;
        request.activity=parser.values("activity"); request.evidence=parser.values("evidence"); request.legacyOwnerExited=parser.isSet("legacy-owner-exited");
        if(parser.isSet("ended-before")) {
            const auto text=parser.value("ended-before"); request.endedBefore=QDateTime::fromString(text,Qt::ISODateWithMs);
            if(!request.endedBefore.isValid() || !(text.endsWith('Z') || text.endsWith("+00:00"))) return refused("Invalid --ended-before; use ISO UTC");
        }
        Mcp::RunStore runs(project); QString why;
        if(parser.isSet("disk-gb")) {
            // Recovery writes into the project, so it obeys the same disk cap as the server.
            Mcp::Budget budget; if(!Mcp::applyBudgetOption(budget,"disk-gb",parser.value("disk-gb"),&why)) return refused(why);
            runs.diskGb=budget.diskGb;
        }
        const auto status=runs.recoverInterrupted(parser.value("recover-run"),request,&why);
        if(!status) return refused(why);
        QTextStream(stdout)<<QJsonDocument(*status).toJson(QJsonDocument::Compact)<<'\n'; return 0;
    }
    if(!QStringList{"headless","auto","attach"}.contains(parser.value("mode"))) return fail("Invalid --mode");
    if(parser.isSet("profile") && !Mcp::validProfile(parser.value("profile"))) return fail("Invalid --profile; use full or lean");
    const QStringList preload=parser.value("load").split(',',Qt::SkipEmptyParts);
    const auto mode=parser.isSet("attach")?QString("attach"):parser.value("mode");
    if(parser.isSet("attach") && parser.value("mode")=="headless") return fail("--attach conflicts with headless mode");
    if(mode!="headless") {
        qint64 pid=0; if(parser.isSet("attach")) { bool ok=false; pid=parser.value("attach").toLongLong(&ok); if(!ok || pid<=0 || pid>0xffffffffLL) return fail("Invalid --attach PID"); }
        const auto records=Mcp::discoverAgents(); std::optional<Mcp::AgentDiscovery> record;
        for(const auto &r:records) if(!pid || r.pid==pid) { record=r; break; }
        QString why="No live automation window advertised"; Mcp::Relay relay; relay.profile=parser.value("profile"); relay.load=preload;
        if(record && relay.attach(*record,parser.value("client"),&why)) { QTextStream(stderr)<<"MCP mode: attached to window "<<record->pid<<'\n'; return relay.run(); }
        if(mode=="attach") return fail(why);
        QTextStream(stderr)<<"MCP mode: headless (auto fallback: "<<why<<")\n";
    } else QTextStream(stderr)<<"MCP mode: headless\n";
    Mcp::Policy policy; policy.sandbox=!parser.isSet("allow-external");
    for(const auto &name:QStringList{"engines","job-hours","disk-gb","sweep-points"}) if(parser.isSet(name)) {
        QString why; if(!Mcp::applyBudgetOption(policy.budget,name,parser.value(name),&why)) return fail(why);
    }
    if(parser.isSet("engine-threads")) {
        bool ok=false; const int n=parser.value("engine-threads").toInt(&ok);
        if(!ok || n<1 || n>256) return fail("Invalid --engine-threads");
        policy.engineThreads=n;
    }
    if(!QFileInfo(project).isDir()) return fail("Project must be an existing directory");
    policy.addRoot(project,true);
    // The repository is found by its doc/ folder, from bin/ as well as from a build tree.
    const QDir binary(QCoreApplication::applicationDirPath()); const QString sourceDoc=Install::sourceDocumentationDirectory();
    const QDir repo(sourceDoc.isEmpty()?binary.absoluteFilePath("../../.."):QFileInfo(sourceDoc).absolutePath());
    // Without an option, an engine or CLI beside the server comes first, then the current build in bin/.
    auto program=[&](const QString &name) {
        const QString fallback=repo.filePath("build-native/bin/"+name);
        for(const auto &path:{binary.filePath(name),repo.filePath("bin/"+name)}) if(QFileInfo(path).isFile()) return path;
        return fallback;
    };
    const QDir root(Install::root().isEmpty()?repo.path():Install::root());
    for(const auto &path:QStringList{root.filePath("fe"),root.filePath("doc"),root.filePath("gui/fluid/templates")}) if(QFileInfo(path).isDir()) policy.addRoot(path,false);
    for(const auto &root:parser.values("root")) { if(!QFileInfo(root).isDir()) return fail("Read root does not exist"); policy.addRoot(root,false); }
    QString engine=parser.value("engine");
    if(engine.isEmpty()) engine=program("evolver-engine.exe");
    engine=QFileInfo(engine).absoluteFilePath();
    if(!QFileInfo(engine).isFile()) return fail("Engine executable not found; use --engine");
    QString cli=parser.value("cli");
    if(cli.isEmpty()) cli=program("evolver.exe");
    cli=QFileInfo(cli).absoluteFilePath();
    Mcp::ToolRegistry tools; const QString selected=parser.value("toolsets");
    if(!selected.isEmpty()) { const auto sets=selected.split(',',Qt::SkipEmptyParts); tools.setEnabledToolsets(QSet<QString>(sets.begin(),sets.end())); }
    Mcp::ResourceRegistry resources; Mcp::PromptRegistry prompts;
    Mcp::EnginePool pool(engine,project,policy); Mcp::SessionManager sessions(pool,policy,project);
    Mcp::JobManager jobs; jobs.hourBudget=policy.budget.jobHours;
    Mcp::registerHostTools(tools,resources,sessions,pool,jobs,cli,root.filePath("doc"));
    Mcp::registerPrompts(prompts);
    QFile log; if(parser.isSet("log")) { QString why; log.setFileName(policy.resolve(parser.value("log"),project)); if(!policy.canWrite(log.fileName(),&why) || !log.open(QIODevice::WriteOnly|QIODevice::Append)) return fail("Cannot open project log: "+why); }
    Mcp::StdioTransport transport; Mcp::McpServer server(tools,resources,prompts,transport);
    if(parser.isSet("profile")) server.defaultProfile=parser.value("profile");
    server.preloadToolsets=preload;
    QObject::connect(&server,&Mcp::McpServer::initialized,&app,[&](const QString &client,const QString &) { sessions.clientName=client; });
    QObject::connect(&server,&Mcp::McpServer::callFinished,&app,[&](const QString &name,bool error,qint64 ms) { if(log.isOpen()) { log.write((name+" "+(error?"error":"ok")+" "+QString::number(ms)+"ms\n").toUtf8()); log.flush(); } });
    transport.start([&server](const QByteArray &line) { server.receive(line); });
    return app.exec();
}
