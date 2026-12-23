#include "hosttools.h"
#include "toolregistry.h"
#include "sessions.h"
#include "tools_core.h"
#include "tools_catalog.h"
#include "tools_actions.h"
#include "tools_design.h"
#include "tools_cad.h"
#include "tools_issues.h"
#include "tools_assist.h"
#include "tools_study.h"
#include "jobs.h"
#include "sweepplan.h"
#include "tools_export.h"
#include "tools_replay.h"
#include "tools_physics.h"
#include "tools_topology.h"
#include "tools_criticalfill.h"
#include "tools_limitsearch.h"
#include "casequeue.h"
#include "tools_channel.h"
#include "tools_mesh.h"
#include "tools_research.h"
#include "version.h"
#include "runstore.h"
#include <QJsonDocument>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
namespace Mcp {
void registerPrompts(PromptRegistry &prompts)
{
    auto add=[&](const QString &name,const QStringList &required,const QStringList &optional,const QString &text) {
        QJsonArray arguments;
        for(const auto &key:required) arguments.append(QJsonObject{{"name",key},{"required",true}});
        for(const auto &key:optional) arguments.append(QJsonObject{{"name",key},{"required",false}});
        prompts.add({name,name,text,arguments,[text](const QJsonObject &args)->QJsonArray {
            QString message=text;
            for(auto it=args.begin();it!=args.end();++it) message+="\n"+it.key()+": "+it.value().toString();
            return {QJsonObject{{"role","user"},{"content",QJsonObject{{"type","text"},{"text",message}}}}};
        }});
    };
    add("replicate-target",{"target"},{},"Read evolver://guide/research. Use target_get to inspect the target and its fixed gates, record assumptions with assumption_add and discrepancies with discrepancy_add, retain run evidence and replay_cli verdicts, then call target_evaluate. Respect the user's budget and leave human approvals pending.");
    add("critical-fill-study",{},{"design","gas"},"Read evolver://guide/critical-fill and evolver://guide/study. Inspect the design with design_get, then use critical_fill_find, job_wait, moments_get and topology_get. Preserve fixed tolerances, check convergence and replay qualified evidence with replay_cli; stop for budget or user approval gates.");
    add("gg-tank-setup",{},{"radius","body"},"Read evolver://guide/fluid-statics and evolver://guide/physics. Use acceleration_compute and scales_compute for references, design_new and design_edit for the tank, then design_generate and design_apply. Use engine results through results_get; record coefficient assumptions and respect the user's budget.");
    add("matlab-handoff",{},{"target"},"Read evolver://guide/research and evolver://guide/matlab-contract. Use target_get for fixed gates and MATLAB MCP run_matlab_file or run_matlab_test_file for execution. Keep scripts and result files in the research project, use figure_register for evidence and target_evaluate for status; leave overlay and review approvals to the user.");
    add("test-workflow-card",{"card"},{},"Read evolver://guide/testing and run the named card in a desktop test profile. "
        "Use real Qt input and capture each failure. Record findings with reproduction steps and finish with session_summary. Leave fixes for a separate session.");
    add("fix-workflow-findings",{},{"ledger"},"Read evolver://guide/testing. Reproduce findings against the cited card and build, "
        "promote only reproduced entries, then merge the selected ledger and validate the fixes.");
}
void registerHostTools(ToolRegistry &tools,ResourceRegistry &resources,SessionManager &sessions,EnginePool &pool,JobManager &jobs,const QString &cli,const QString &docRoot,AssistHost *assist)
{
    sessions.charge=[&sessions,&jobs](const QString &tool,const QString &id,double seconds) {
        jobs.previousSeconds+=seconds;
        RunStore store(sessions.project); store.diskGb=sessions.policy.budget.diskGb; QString why;
        sessions.usageRecorded=store.appendUsage(tool,id,seconds,&why);
    };
    sessions.remainingSeconds=[&jobs] { return jobs.hourBudget*3600-jobs.runtimeSeconds(); };
    Mcp::registerCatalogTools(tools);   // lean profile: tool_describe, tool_run
    Mcp::registerSessionTools(tools,sessions);
    Mcp::registerCoreTools(tools,sessions);
    Mcp::registerActionTools(tools,sessions);
    Mcp::registerDesignTools(tools,sessions);
    Mcp::registerCadTools(tools,sessions);   // D-259 Task 29
    Mcp::registerIssueTools(tools,sessions,assist);   // D-258 Tasks 10, 16
    Mcp::registerAssistTools(tools,assist);   // D-258 Task 12: errors without a GUI
    Mcp::registerStudyTools(tools,sessions,pool,jobs);
    Mcp::registerJobTools(tools,jobs);
    Mcp::registerSweepTools(tools,sessions,pool,jobs);
    Mcp::registerCaseQueueTools(tools,sessions,pool,jobs);
    Mcp::registerExportTools(tools,sessions,pool,jobs);
    Mcp::registerReplayTools(tools,sessions,pool,jobs,cli);
    Mcp::registerPhysicsTools(tools);
    Mcp::registerTopologyTools(tools,sessions);
    Mcp::registerCriticalFillTools(tools,sessions,pool,jobs);
    Mcp::registerLimitSearchTools(tools,sessions,pool,jobs);
    Mcp::registerChannelTools(tools,sessions);
    Mcp::registerMeshTools(tools,sessions);   // SE-FIT C1
    Mcp::registerChannelJobTools(tools,sessions,pool,jobs);
    Mcp::registerResearchTools(tools,resources,sessions);
    Policy manualPolicy; manualPolicy.addRoot(docRoot,false);
    resources.add({"evolver://manual/{page}","manual","Manual page","Allowed repository manual HTML page","text/html",[&sessions,docRoot,manualPolicy](const QString &uri)->std::optional<QByteArray> {
        const auto page=uri.mid(QString("evolver://manual/").size());
        if(docRoot.isEmpty() || !QRegularExpression("\\A[A-Za-z0-9_-]+\\.htm\\z").match(page).hasMatch()) return {};
        const auto path=QDir(docRoot).filePath(page); QString why;
        if(!manualPolicy.canRead(path,&why) || !sessions.policy.canRead(path,&why)) return {};
        QFile file(path); if(!file.open(QIODevice::ReadOnly)) return {}; return file.readAll();
    },true});
    resources.add({"evolver://run/{id}/{file}","run","Run artifact","Policy-checked run artifact, at most 16 MiB","application/octet-stream",[&sessions](const QString &uri)->std::optional<QByteArray> {
        const auto parts=uri.mid(QString("evolver://run/").size()).split('/'); if(parts.size()!=2) return {};
        const auto path=RunStore(sessions.project).artifactPath(parts[0],parts[1]); QString why;
        if(path.isEmpty() || !sessions.policy.canRead(path,&why)) return {};
        QFile file(path); if(!file.open(QIODevice::ReadOnly) || file.size()>16*1024*1024) return {};
        const auto bytes=file.read(16*1024*1024); if(!file.atEnd() || file.error()!=QFile::NoError) return {}; return bytes;
    },true,[](const QString &uri) {
        const QMap<QString,QString> types{{"json","application/json"},{"txt","text/plain"},{"fe","text/plain"},{"cmd","text/plain"},{"csv","text/csv"}};
        return types.value(QFileInfo(uri).suffix(),"application/octet-stream");
    }});
    resources.add({"evolver://catalog","catalog","Tool catalog","Enabled tools and catalog version","application/json",[&tools](const QString &)->std::optional<QByteArray> {
        QJsonArray entries; for(const auto &v:tools.listJson()) { const auto name=v.toObject().value("name").toString(); entries.append(QJsonObject{{"name",name},{"toolset",tools.find(name)->toolset}}); }
        return QJsonDocument(QJsonObject{{"catalog_version",Mcp::catalogVersion()},{"tools",entries}}).toJson(QJsonDocument::Compact);
    },false});
    const QMap<QString,QString> guides{
        {"study","set_study accepts optional convergence_iterations, an integer from 1 through 1000000 (default 2000). It controls the final standard volume/film energy-change loop separately from pre-refinement iterations, without changing tolerance. The default adds no JSON key. Optional conjugate_gradient is boolean, default off: supported volume schedules approach with conjugate gradients, then certify with plain-gradient final 40 steps and the unchanged convergence loop. Cylinder and box tank contacts, films and specialized Zero (vane) studies refuse this option. It is not proof of equilibrium. "
         "Optional hessian_interleave is a strict boolean, default off and omitted from default JSON. It is experimental and cannot be combined with conjugate_gradient; conflicting edits are refused atomically. Only one fixed-volume spherical gas feature and one spherical zero-length DomedTank wall with both dome aspects 1 are supported, without explicit nonspherical seeds, other active geometry, a variable wall offset or a sweep. After the existing approach it adds exactly ten cycles of four plain-gradient steps and one Hessian seek with maximum scale 1. Final 40 steps and convergence remain plain gradient with unchanged tolerance and limit. H1 has no qualified scientific schedule; it does not establish equilibrium. Geometry refusals come from the shared generator. "
         "Optional fixed_scale_window is a strict boolean, default off and omitted when false. It is experimental F1, not scientifically qualified, with the same exact spherical gas/DomedTank support as H1. It refuses either conjugate_gradient or hessian_interleave atomically. After unchanged approach it fixes scale 0.001 before the final 40 plain-gradient steps, then requires the range of a full rolling 11-energy window to be at or below the existing tolerance, within the existing final step cap. The backend verifies the engine history/count/span/certificate and final fixed scale/plain solver; missing or contradictory evidence never falls back to the single-step test. It is not proof of equilibrium. GUI: Study > Fixed-scale window (experimental), with shared document Undo and conflict refusals. "
         "Reaching the limit does not certify convergence; critical_fill_find with require_convergence checks the recipe's published convergence evidence against the recorded design. Custom relaxation schedules retain their own controls. All project budgets, cancellation and CLI replay requirements remain in force."},
        {"moments","moments_get explicitly reports each applied body's volume, first volume moments M_x/M_y/M_z and centroid from published engine quantities, using the same dispatcher and report as results_get. SI units are m^3, m^4 and m; dimensionless designs use 1. Missing or stale values are null. precision full returns decimal strings; files always retain full precision. Tables above 200 bodies are linked in the report CSV and JSON sidecar. GUI location: Results, volume moments."},
        {"critical-fill","critical_fill_find takes a full design document, gas ID/name, event, strictly interior fill bracket, tolerance, per_round (default 4), cold/warm start and a generated named schedule. Events use advisory voxel severing, gas-vertex distance to analytic walls or a selected planar obstacle/vane, or the authoritative gas first-moment centroid's distance from the analytic tank centroid. distance uses model units. A single exact generated source first passes disposable-engine validation; parallel probes load those same bytes within the engine budget and set gas target=(1-fill)*tank volume. Cold probes reload; warm lanes retain cumulative replay commands. Each probe explicitly runs fluid_report for current content/moments. Target-volume relative tolerance is fixed at 1e-8. Convergence requires a published fluid_relax_converged flag or, for the standard fluid_solve schedule, a final absolute energy change at or below the study tolerance with positive integer steps inside the recorded convergence_iterations limit (default 2000). For fixed_scale_window, a flag alone is insufficient: complete engine history/count/span/steps and the final fixed scale/plain solver must agree; the single-step fallback is disabled. Exhausting the limit does not certify convergence. Brackets are advisory. Endpoints with equal events return not_bracketed, and nonmonotone rounds stop with every dispatched probe retained. Full-precision probes and run evidence live in owned files; lists above 20 probes or 200 regions are linked instead of embedded. Use job_wait, job_cancel and replay_cli. Preparation plus per-probe elapsed time is durable; point, disk, engine and cumulative job-hour budgets stay enforced."},
        {"limit-search","limit_search_find (SE-FIT 1a) brackets a signed dimensionless Bond number Bo where the model-frame max or min of a gas body along x, y or z crosses a plane. The design must be dimensionless with a uniform load (acceleration model unset, uniform or both); Bo may be negative, zero or positive and each probe regenerates a design copy with gravity.bond = Bo, then verifies every engine bond_* parameter equals the generated value. parameter gas_volume (SE-FIT A2; default signed_bond) searches the volume of one fixed-volume Gas sphere instead: bracket and width are positive volumes in L0^3, each probe regenerates the sphere with radius L0*cbrt(3V/(4 pi)), the engine target must equal the generated target and the solved volume must meet it within 1e-8 relative; other shapes, ideal gas, separate seed shapes and a bubble that does not fit at either end are refused before launch, gravity is optional, sense follows increasing volume, and rows carry value (requested) and gas_volume (solved) instead of bond. parameter runtime_parameter searches one design parameter with runtime true: runtime {name, unit, domain [lo,hi]} declares its model unit (1, deg, L0, L0^2, L0^3, sigma0, sigma0/L0; deg for a contact angle) and legal range, the bracket must lie inside it, each probe replaces its expression and regenerates the design, and the solved engine must report it writable, not optimizing and exactly equal to value. The extreme is read from engine element pages over the corner vertices of facets bounding the body (linear soapfilm in 3D only; torus, symmetry, quadratic and Lagrange models are refused). tolerance is a nonnegative plane band in model length: strictly outside counts, inside is indeterminate and stops the search. Endpoints are evaluated first; equal sides return not_bracketed, reversed sides wrong_sense; one midpoint per round; contradictions return non_monotone. Probes are cold private workers; the live engine is never used. require_convergence (default true) uses the generated schedule criterion, which is not mesh convergence; mesh and Hessian evidence are reported as not evaluated. max_attempts counts failed attempts. retries 1 allows one verified replacement only after a silent worker or worker exit (B2); Stop, invalid input, storage loss and the hard attempt_s deadline never retry. silence_s limits solve-stage silence measured by transcript growth. Only state done returns bracket with lower_run and upper_run; other states return last_supported and a reason. spec.json is frozen before launch and every attempt keeps model.fe, run.cmd and mapping.json. Use job_wait, job_cancel and replay_cli. limit_family_find (SE-FIT A5) takes the same arguments except parameter (signed Bo only) plus strictly increasing angles (degrees): each case turns the numeric gravity direction right-handed about rotation_axis (default y; expression directions are refused) and runs one limit search window inside the outer bracket, one at a time. traces forward, reverse or both; predict (default true) pads the previous qualified interval by margin times its width (at least min_pad), widens by widen_factor up to max_widenings, then falls back to a cold search on a new branch. A case that cannot run or publish stays a gap with its reason. on_failure skip (default) runs the next case on that trace cold over the outer bracket on a new branch, whose cold decision names the gap in source_case; on_failure stop ends the family and marks the cases left as stopped. retries 1 replaces a lost or silent worker once first. cold_branch_start {run_id: family_id, case: row case key} (SE-FIT B3) reruns an unresolved or stopped case, and the unfinished cases directly after it on its trace, as a new family with a fresh total_s, a higher branch number and parent {family_id, family_sha256, case, branch, reason, attempts}; the first family is unchanged. total_s stops new searches. family-spec.json is frozen first; family.json and family.csv hold every row. Done rows carry span {run, min, max, value}: the accepted lower run's extremes on the search axis, model length. Optional span_absolute (model length), span_relative (a fraction of max(|previous span|, span_floor); span_floor is then required) flag the span_step from the previous case on the same trace {from_run, previous, change, flags, relative_change, break}; a gap, geometry change or new branch breaks continuity and sets no flags. Thresholds are frozen in family-spec.json as span."},
        {"topology","topology_get reads the selected gas feature's facets and vertices in pages of at most 200, from a matching applied design. Specify gas by ID or unique name when multiple gases exist. voxels defaults to 96 (2..256). It returns advisory:true, voxel size, contact tolerance, ring coverage, liquid regions and drain reachability in engine model units. Analytic containers and zero-thickness vanes come from the exact applied study; unsupported containers, thick obstacles, periodic/nonlinear models and changed runtime geometry parameters are refused. Convergence is not established by this tool. There is no authored drain field: the reported drain assumption uses the tank axis one voxel inside the low end. Region volumes are advisory voxel estimates, never authoritative engine volumes."},
        {"jobs","case_queue_create saves an ordered queue of datafiles and commands with the SHA-256 of every input and of the engine; case_queue_run starts or resumes it, runs only cases that still match and holds changed ones with their dependents; case_queue_check shows approved and current hashes. A failed case or an accepted change needs a new queue. last_attempt in a row is the outcome of its latest attempt; a stopped attempt stays cancelled. job_status and job_wait give stage, elapsed_s and last_progress_s; remaining_s is an estimate and appears only for a queue or sweep after its first finished case. total is 0 when the number of steps is not known, as in every limit, critical-fill and existence search: do not compute a percentage. replay_cli replays a recorded run in a fresh CLI at relative 1e-12 and records the verdict in status and ledger; --cli selects the executable. export_data writes full-precision unit-headed CSV and provenance sidecars under data/tables, from a session or run. where is equality on fields/columns; element pages stop with a warning at 200000 rows. Stored-run geometry is replayed in a budgeted worker with matching build and energy at 1e-12. Long exports return a job after 15 seconds. Existing files require overwrite:true. sweep_run accepts a full design JSON object or session and named document parameters with values, linspace or decimal-exponent logspace. Cold regenerates each point; warm permits runtime parameters only and preserves point order. parallel is a concurrency ceiling (currently actual 1). on_failure stop (default) ends the sweep at the first failed case. on_failure skip keeps the failed row, with failure_record and log (transcript.txt with standard output and error, SHA-256), and runs the other cases; add retry_once for one verified replacement first (cold only). In a warm sweep the later cases of that trace are recorded as blocked with blocked_by. traces forward, reverse or both runs each order as its own chain from a cold start and counts every case against the point budget. Lost storage, changed evidence, an exhausted budget and Stop always end the sweep; not_started counts the cases left. cold_branch_start {run_id: sweep_id, case: point number} restarts a failed or blocked case cold: a cold case alone, a warm case with the rest of its trace, as a new sweep with branch cold-<n> and parent {sweep_id, sweep_sha256, branch, failed_point, failure_record}. Per-point run evidence and sweep.csv/sweep.json retain full precision; parameter units are unspecified. Solves use an owned worker from the applied source and published parameters; the parent stays available. Full evidence lives under runs/<id>/. Intact matching successful runs may return cached:true; custom user text disables reuse. Completion does not establish convergence or CLI replay. Apply a matching design, then use design_solve with fluid_solve or a named applied command or zero-argument procedure. The initial wait defaults to 15 seconds and cannot exceed 20; wait_s: 0 returns immediately. Use job_wait with waits of at most 20 seconds instead of polling. job_status shows published engine boundary progress; job_result returns results and full-precision file links. job_cancel requests cleanup. A nonresponsive owned engine is retired after the existing cancellation deadline; open a new session to continue. Exhausting the cumulative project job-hour budget returns needs_confirmation; only the user can authorize an increase."},
        {"mesh-target","mesh_target_check (SE-FIT C1) relaxes the current mesh with single steps until the energy change is at most tolerance, then measures the same final state. Give one rule: max_free_edge (model length) or min_free_vertices. facet_cap is a budget over all facets and never satisfies a rule. The free selection is every facet that is not fixed, not on a parametric boundary and not on an equality constraint, with its edges and end points; contact lines and fixed rims count. outcome is complete only when energy, rule and cap all pass. It is incomplete with cause facet_cap when the mesh is over the cap or one more refinement (four times the facets) would exceed it, even when the energy passes; other causes are energy, resolution and stopped. An empty selection is unknown. The tool never refines: refine, then check again. Equal to a limit passes. The energy test is the change of one step, not mesh convergence. mesh_cleanup (SE-FIT C2) trials edge collapse and swap on the same free surface. Metric, counted before and after: free edges below short_edge (model length) and free triangles whose smallest angle is below poor_angle_deg. It needs a linear 3D surface model without torus or symmetry, already within tolerance, so relax first. Fixed elements, equality, global and boundary constraints, vertices touching a one-sided constraint and edges without exactly two free facets are never operated on. Each trial starts from a dump under runs/mesh-cleanup-<id>/ and is kept only when the total falls, neither count rises, the smallest angle does not fall, volumes, fixed quantities and constraints stay within tolerance, and orientation, body incidence, constraints and protected elements are unchanged. Any other trial is reloaded from its checkpoint and compared with it; a rejected batch is retried in halves. A reload renumbers elements and raises model_generation. outcome improved, unchanged and cancelled leave the last accepted state; error restores it first. halted (restore_failed or model_changed) means the state is not verified: stop and load current_checkpoint. original_checkpoint undoes the whole cleanup. After an accepted trial earlier convergence results no longer apply: relax and check again. mesh_loop (SE-FIT C3) repeats both. Each cycle relaxes, measures the energy test and the mesh rule on the same final state and then stops or changes the mesh once: a cleanup when max_cleanups allows it and defects are left, else r while the mesh is too coarse. Every change clears earlier results and sets fluid_relax_converged, fluid_window_count and gui_converge_steps to 0 where they exist. outcome complete means both tests pass in final, which is null when the last mesh was not measured; defects left over are in final.mesh_quality. incomplete has the cause oscillation (the energy switches between two values, or a relaxed mesh comes back), facet_cap, iteration_budget (max_steps over the run), cycle_budget, time_budget or energy. Stop is cancelled. start_mesh is a dump of the first mesh; the live model keeps the last one. With cleanup the session may not hold an applied design, because a checkpoint reload cuts that link: open a dump instead."},
        {"physics","acceleration_compute and scales_compute take SI inputs and return analytic references. acceleration_compute defaults to Earth at 320 km with unit density contrast, tension and length; bo_gg=3*rho*omega^2*length^3/(4*sigma), uniform_equivalent_bond=4*bo_gg. oracle_solve provides spherical_cap, tube_meniscus and slot_meniscus references, with assumptions and units; cap/tube use sigma=1 and no gravity. These are reference calculations, not measured simulation results. design_edit set_acceleration accepts all acceleration fields in snake_case, with scalar/vector expression strings."},
        {"matlab-contract","MATLAB scripts read data/inputs/<target>.json and write data/results/<target>.result.json with kind evolver-research-result and format_version 1. Include target, producer tool/version/script/hash, variant, metrics with units, curves, figures and notes. MATLAB results remain files in the research project."}};
    for(auto it=guides.begin();it!=guides.end();++it) {
        const QByteArray text=it.value().toUtf8();
        resources.add({"evolver://guide/"+it.key(),it.key(),it.key(),"Research workflow guide","text/plain",[text](const QString &)->std::optional<QByteArray> { return text; },false});
    }
    // D-258 Task 23: design moved from the map above to design.md.
    for(const auto &name:QStringList{"research","fluid-statics","cad-import","index","ui-assist","tutorials","editor","design","sketch-operations","testing"}) {
        resources.add({"evolver://guide/"+name,name,name,"Research workflow guide","text/markdown",[name](const QString &)->std::optional<QByteArray> {
            QFile file(":/agent-guides/"+name+".md");
            if(!file.open(QIODevice::ReadOnly))return std::nullopt;
            return file.readAll();
        },false});
    }
}
}
