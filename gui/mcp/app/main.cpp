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
    Mcp::registerSessionTools(tools,sessions);
    Mcp::registerCoreTools(tools,sessions);
    Mcp::registerActionTools(tools,sessions);
    Mcp::registerDesignTools(tools,sessions);
    Mcp::registerStudyTools(tools,sessions,pool,jobs);
    Mcp::registerJobTools(tools,jobs);
    Mcp::registerSweepTools(tools,sessions,pool,jobs);
    Mcp::registerExportTools(tools,sessions,pool,jobs);
    Mcp::registerReplayTools(tools,sessions,pool,jobs,cli);
    Mcp::registerPhysicsTools(tools);
    Mcp::registerTopologyTools(tools,sessions);
    Mcp::registerCriticalFillTools(tools,sessions,pool,jobs);
    Mcp::registerResearchTools(tools,resources,sessions);
    resources.add({"evolver://catalog","catalog","Tool catalog","Enabled tools and catalog version","application/json",[&tools](const QString &)->std::optional<QByteArray> {
        QJsonArray entries; for(const auto &v:tools.listJson()) { const auto name=v.toObject().value("name").toString(); entries.append(QJsonObject{{"name",name},{"toolset",tools.find(name)->toolset}}); }
        return QJsonDocument(QJsonObject{{"catalog_version",Mcp::catalogVersion()},{"tools",entries}}).toJson(QJsonDocument::Compact);
    },false});
    const QMap<QString,QString> guides{
        {"research","Keep every reported number tied to an engine run with replay/provenance or a MATLAB result file; published targets are references. Research tools name an optional project explicitly, defaulting to the fixed startup --project; project_open never changes hidden selection or allowed roots. Outside roots require host/user authorization; restart with --project when headless. project_create makes a fresh scaffold. target_list/get read references, target_evaluate reads result evidence and records computed status, and assumption/discrepancy tools append records. Existing manifest/report updates require overwrite:true. figure_register records files without trace approval; only the user approves overlays and review gates. Numeric result metrics carry value/reference/unit/reference_unit; every additional gate and required coefficient variant is evaluated. Null tolerances and missing evidence require review. report_build links complete Markdown/HTML reports, result-file values, gates, assumptions, discrepancies and latest 200 run provenance rows plus the full ledger. evolver://project/{path} serves a percent-encoded relative startup-project file read-only within allowed roots. UI location: RESEARCH task tab."},
        {"moments","moments_get explicitly reports each applied body's volume, first volume moments M_x/M_y/M_z and centroid from published engine quantities, using the same dispatcher and report as results_get. SI units are m^3, m^4 and m; dimensionless designs use 1. Missing or stale values are null. precision full returns decimal strings; files always retain full precision. Tables above 200 bodies are linked in the report CSV and JSON sidecar. GUI location: Results, volume moments."},
        {"critical-fill","critical_fill_find takes a full design document, gas ID/name, event, strictly interior fill bracket, tolerance, per_round (default 4), cold/warm start and a generated named schedule. Events use advisory voxel severing, gas-vertex distance to analytic walls or a selected planar obstacle/vane, or the authoritative gas first-moment centroid's distance from the analytic tank centroid. distance uses model units. A single exact generated source first passes disposable-engine validation; parallel probes load those same bytes within the engine budget and set gas target=(1-fill)*tank volume. Cold probes reload; warm lanes retain cumulative replay commands. Each probe explicitly runs fluid_report for current content/moments. Target-volume relative tolerance is fixed at 1e-8. Only a published fluid_relax_converged flag establishes convergence; otherwise it is false/unknown. Brackets are advisory. Endpoints with equal events return not_bracketed, and nonmonotone rounds stop with every dispatched probe retained. Full-precision probes and run evidence live in owned files; lists above 20 probes or 200 regions are linked instead of embedded. Use job_wait, job_cancel and replay_cli. Preparation plus per-probe elapsed time is durable; point, disk, engine and cumulative job-hour budgets stay enforced."},
        {"topology","topology_get reads the selected gas feature's facets and vertices in pages of at most 200, from a matching applied design. Specify gas by ID or unique name when multiple gases exist. voxels defaults to 96 (2..256). It returns advisory:true, voxel size, contact tolerance, ring coverage, liquid regions and drain reachability in engine model units. Analytic containers and zero-thickness vanes come from the exact applied study; unsupported containers, thick obstacles, periodic/nonlinear models and changed runtime geometry parameters are refused. Convergence is not established by this tool. There is no authored drain field: the reported drain assumption uses the tank axis one voxel inside the low end. Region volumes are advisory voxel estimates, never authoritative engine volumes."},
        {"jobs","replay_cli replays a recorded run in a fresh CLI at relative 1e-12 and records the verdict in status and ledger; --cli selects the executable. export_data writes full-precision unit-headed CSV and provenance sidecars under data/tables, from a session or run. where is equality on fields/columns; element pages stop with a warning at 200000 rows. Stored-run geometry is replayed in a budgeted worker with matching build and energy at 1e-12. Long exports return a job after 15 seconds. Existing files require overwrite:true. sweep_run accepts a full design JSON object or session and named document parameters with values, linspace or decimal-exponent logspace. Cold regenerates each point; warm permits runtime parameters only and preserves point order. parallel is a concurrency ceiling (currently actual 1). Per-point run evidence and sweep.csv/sweep.json retain full precision; parameter units are unspecified. Solves use an owned worker from the applied source and published parameters; the parent stays available. Full evidence lives under runs/<id>/. Intact matching successful runs may return cached:true; custom user text disables reuse. Completion does not establish convergence or CLI replay. Apply a matching design, then use design_solve with fluid_solve or a named applied command or zero-argument procedure. The initial wait defaults to 15 seconds and cannot exceed 20; wait_s: 0 returns immediately. Use job_wait with waits of at most 20 seconds instead of polling. job_status shows published engine boundary progress; job_result returns results and full-precision file links. job_cancel requests cleanup. A nonresponsive owned engine is retired after the existing cancellation deadline; open a new session to continue. Exhausting the cumulative project job-hour budget returns needs_confirmation; only the user can authorize an increase."},
        {"design","Use design_new with a template file stem (for example 15-zero-vane-tank), or omit template for an empty document. design_open reads an embedded design from an allowed .fe file. design_get returns an authoring outline and generator diagnostics. design_edit applies an atomic ops list through the workspace. design_save writes the generated .fe and embedded document; replacing a file requires overwrite: true. design_generate writes a generated file and returns input scales and Bond numbers. design_apply first validates in a sandboxed disposable engine within the engine budget, then loads the same bytes into the session. results_get explicitly runs fluid_report(), using the GUI parser and converter; it refuses a changed design or model generation. Results include units and source/build hashes, with full-precision CSV and a state sidecar. Request precision: full for decimal strings."},
        {"physics","acceleration_compute and scales_compute take SI inputs and return analytic references. acceleration_compute defaults to Earth at 320 km with unit density contrast, tension and length; bo_gg=3*rho*omega^2*length^3/(4*sigma), uniform_equivalent_bond=4*bo_gg. oracle_solve provides spherical_cap, tube_meniscus and slot_meniscus references, with assumptions and units; cap/tube use sigma=1 and no gravity. These are reference calculations, not measured simulation results. design_edit set_acceleration accepts all acceleration fields in snake_case, with scalar/vector expression strings."},
        {"fluid-statics","Use published engine state and element pages for numerical results. Fix physics-gate tolerances at first run and replay generated studies in a fresh CLI. Record units, coefficient variants and model assumptions with each result. The optional acceleration block supports gradient and both on free volumetric interfaces and plane or curved walls, hydrostatic or published coefficients, and radial or full tidal fields. Plane pinned closures include fixed energy constants; cylinder, sphere, cone and profile walls include matching gradient fields and require curved contact-line refinement. Results retain design orbit inputs and identify the current coefficient/tidal setting from published parameters; unknown and custom settings stay explicit."},
        {"matlab-contract","MATLAB scripts read data/inputs/<target>.json and write data/results/<target>.result.json with kind evolver-research-result and format_version 1. Include target, producer tool/version/script/hash, variant, metrics with units, curves, figures and notes. MATLAB results remain files in the research project."}};
    for(auto it=guides.begin();it!=guides.end();++it) {
        const QByteArray text=it.value().toUtf8();
        resources.add({"evolver://guide/"+it.key(),it.key(),it.key(),"Research workflow guide","text/plain",[text](const QString &)->std::optional<QByteArray> { return text; },false});
    }
    QFile log; if(parser.isSet("log")) { QString why; log.setFileName(policy.resolve(parser.value("log"),project)); if(!policy.canWrite(log.fileName(),&why) || !log.open(QIODevice::WriteOnly|QIODevice::Append)) return fail("Cannot open project log: "+why); }
    Mcp::StdioTransport transport; Mcp::McpServer server(tools,resources,prompts,transport);
    QObject::connect(&server,&Mcp::McpServer::initialized,&app,[&](const QString &client,const QString &) { sessions.clientName=client; });
    QObject::connect(&server,&Mcp::McpServer::callFinished,&app,[&](const QString &name,bool error,qint64 ms) { if(log.isOpen()) { log.write((name+" "+(error?"error":"ok")+" "+QString::number(ms)+"ms\n").toUtf8()); log.flush(); } });
    transport.start([&server](const QByteArray &line) { server.receive(line); });
    return app.exec();
}
