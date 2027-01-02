// Phase 19 - files, exports and reproducibility.
//
// Four different things are saved from this window, and the panel exists to
// keep them from being mistaken for one another:
//
//   * Source        the text in the editor. The engine has not seen it.
//   * Snapshot      the engine's own `dump` of the live surface.
//   * Workspace     how this session was set up: engine launch profile,
//                   model, camera, open documents, layout and history.
//   * Export        a picture: one of the engine's graphics output formats,
//                   or a screenshot of what this window drew.
//
// Nothing here writes engine state itself. Every export is an existing
// Evolver command sent through `Shell::dispatch`, the single dispatcher
// (D-031), from the shared action registry (D-038); the workspace, the
// screenshot and the history script are client documents.
#include "theme.h"
#include "atomicwrite.h"
#include "commandhistory.h"
#include "shell.h"
#include "saveprompt.h"
#include "startup.h"
#include "historyscript.h"
#include "modelhistory.h"
#include "refreshprobe.h"
#include "workspacechrome.h"
#include "responsive.h"
#include "actions.h"
#include "engine.h"
#include "feedback.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "testwritepolicy.h"
#include "atomicwrite.h"
#include <QAction>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QTemporaryFile>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QImage>
#include <QImageWriter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QBuffer>
#include <QSpinBox>
#include <QStatusBar>
#include <QTabWidget>
#include <QToolBar>
#include <QVBoxLayout>
#include <QDesktopServices>
#include <QProcess>
#include <QUrl>

namespace {

// Opens the file's folder with the file selected where the platform allows.
void showInFolder(const QString &path)
{
#ifdef Q_OS_WIN
    QProcess::startDetached("explorer.exe",{"/select,"+QDir::toNativeSeparators(path)});
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}

const char *workspaceKind="evolver-gui-workspace";
const char *scriptMarker="// Surface Evolver GUI history script";

// The seven graphics output formats `src/display.c do_gfile()` implements,
// with how each one is actually reached and how a written file is recognised.
struct ExportFormat
{
    const char *id;         // the GUI's name for it
    const char *title;
    const char *action;     // registry entry that sends the command
    const char *choice;     // the engine's own menu choice, when prompted
    const char *suffix;     // the suffix this GUI suggests
    const char *written;    // what the engine actually writes
    const char *magic;      // the first bytes of a correct file, "" if numeric
    // The size of the engine's own buffer for the answered file name, when
    // the name goes to a prompt: `prompt(msg,name,sizeof(name))` truncates at
    // that size and marks the line as continued, so a longer path would not
    // be a file name at all. 0 means the command carries the name itself.
    int answerBuffer;
};

const QList<ExportFormat> &exportFormats()
{
    static const QList<ExportFormat> formats={
        {"postscript","PostScript (.eps)","export.postscript","",".eps",
         "the path exactly as given","%!PS-Adobe",0},
        {"oogl","OOGL / Geomview quadrilaterals","export.oogl","",".oogl",
         "the path with `.quad` appended by the engine","CPOLY",0},
        {"binary_off","Binary OFF (evmovie)","export.binary_off","",".boff",
         "the path exactly as given","OFF BINARY",0},
        // src/filgraph.c OFF_start() and fil_init(): char file_name[200].
        {"off","OFF (Geomview ASCII)","export.graphics_menu","6",".off",
         "the path answered to the engine's own prompt","OFF",200},
        {"triangle","Triangle file","export.graphics_menu","4",".tri",
         "the path answered to the engine's own prompt","",200},
        // src/softimag.c softimage(): char name[100], and it then appends
        // `.mdl` and `.def` into a char[100] of its own.
        {"softimage","Softimage (.mdl and .def)","export.graphics_menu","5","",
         "the answered base name with `.mdl` and `.def` appended",
         "SOFTIMAGE",100}};
    return formats;
}

const ExportFormat *findFormat(const QString &id)
{
    for(const auto &format : exportFormats())
        if(id==QString::fromLatin1(format.id)) return &format;
    return nullptr;
}

QString readHead(const QString &path,qint64 bytes)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) return QString();
    return QString::fromLatin1(file.read(bytes));
}

// A REAL printed so that reading it back gives the same double. The camera a
// workspace records has to survive its own round trip, so nothing here uses a
// shortened decimal form.
QString exact(double value) { return QString::number(value,'g',17); }

}

Shell::FileKind Shell::fileKind(const QString &path)
{
    const QFileInfo info(path);
    if(!info.exists() || !info.isFile()) return FileKind::Unknown;
    const auto suffix=info.suffix().toLower();
    if(suffix=="png"||suffix=="jpg"||suffix=="jpeg"||suffix=="bmp")
        return FileKind::Image;
    const auto head=readHead(path,4096);
    if(head.isEmpty()) return FileKind::Unknown;
    // A workspace is a JSON document, and JSON has no fixed key order, so the
    // whole document is parsed rather than the first bytes searched.
    if(head.trimmed().startsWith("{")) {
        QFile file(path);
        if(file.open(QIODevice::ReadOnly) && file.size()<8*1024*1024) {
            const auto kind=QJsonDocument::fromJson(file.readAll()).object().value("kind").toString();
            if(kind==QString::fromLatin1(workspaceKind))return FileKind::Workspace;
            if(kind=="evolver-fluid-design")return FileKind::FluidDesign;
        }
    }
    if(head.contains(QString::fromLatin1(scriptMarker))) return FileKind::HistoryScript;
    // `src/dump.c do_dump()` writes this first line into every dump.
    if(head.contains(": Dump of structure.")) return FileKind::Snapshot;
    for(const auto &format : exportFormats()) {
        const auto magic=QString::fromLatin1(format.magic);
        if(!magic.isEmpty() && head.startsWith(magic)) return FileKind::Export;
    }
    if(suffix=="fe") {
        QFile file(path);
        if(file.open(QIODevice::ReadOnly)) {
            const auto size=file.size();
            if(size>65536)
                file.seek(size-65536);
            if(file.readAll().contains("/* evolver-design 1"))
                return FileKind::DatafileWithDesign;
        }
        return FileKind::Datafile;
    }
    if(suffix=="cmd"||suffix=="inc") return FileKind::CommandFile;
    return FileKind::Unknown;
}

QString Shell::fileKindName(FileKind kind)
{
    switch(kind) {
    case FileKind::Workspace: return "a GUI workspace";
    case FileKind::FluidDesign: return "a fluid design";
    case FileKind::Snapshot: return "an engine runtime snapshot (dump)";
    case FileKind::HistoryScript: return "a GUI history script";
    case FileKind::Datafile: return "an Evolver datafile";
    case FileKind::DatafileWithDesign: return "Datafile with design";
    case FileKind::CommandFile: return "an Evolver command file";
    case FileKind::Export: return "a graphics export";
    case FileKind::Image: return "an image";
    default: break;
    }
    return "a file of unrecognised kind";
}

namespace {
// A save refuses to overwrite a file that is plainly something else. This is
// the one rule that makes the four save kinds unconfusable in practice: the
// user is told what the existing file is, and nothing is written.
bool overwriteRefused(Shell *shell,const QString &path,Shell::FileKind writing,
                      QString *why)
{
    if(TestWritePolicy::writeRefused(path,why)) return true;
    auto found=Shell::fileKind(path);
    if(found==Shell::FileKind::DatafileWithDesign && writing==Shell::FileKind::Datafile)
        found=Shell::FileKind::Datafile;
    if(found==Shell::FileKind::Unknown || found==writing) return false;
    // A command file and a history script are both Evolver command files; a
    // script may be saved over a script, and source over source.
    if(writing==Shell::FileKind::HistoryScript &&
       found==Shell::FileKind::CommandFile) return false;
    if(writing==Shell::FileKind::CommandFile &&
       found==Shell::FileKind::HistoryScript) return false;
    if(why) *why=QFileInfo(path).fileName()+" is "+Shell::fileKindName(found)+
        ", not "+Shell::fileKindName(writing)+". Nothing was written.";
    Q_UNUSED(shell);
    return true;
}
}

// ---------------------------------------------------------------------------
// The engine's own prompt plan.
// ---------------------------------------------------------------------------

void Shell::pumpPromptPlan()
{
    if(promptPlan.isEmpty() || !engine) return;
    if(engine->failed || engine->finished) {
        transcript->appendPlainText("["+promptPlanName+
            " abandoned: the engine is gone]");
        promptPlan.clear(); promptPlanName.clear(); renderFiles(); return;
    }
    const auto context=engine->inputContext();
    if(context.isEmpty() && engine->ready && !engine->busy()) {
        transcript->appendPlainText("["+promptPlanName+" abandoned: execution returned to the main boundary before all planned prompts]");
        promptPlan.clear(); promptPlanName.clear(); renderFiles(); return;
    }
    if(context.isEmpty()) return;
    const auto text=engine->promptFor();
    // Only a prompt the plan recognises is answered. Anything else ends the
    // plan and is left for the user: guessing an answer to an unknown prompt
    // is exactly the mistake this structure exists to prevent.
    while(!promptPlan.isEmpty()) {
        const auto next=promptPlan.first();
        if(text.contains(next.expect)) {
            promptPlan.removeFirst();
            if(!dispatchAnswer(next.answer,promptPlanName,currentPrompt())) promptPlan.clear();
            if(promptPlan.isEmpty()) { promptPlanName.clear(); renderFiles(); }
            return;
        }
        if(next.optional) { promptPlan.removeFirst(); continue; }
        break;
    }
    transcript->appendPlainText("["+promptPlanName+" abandoned: the engine asked \""+
        text.trimmed()+"\", which this operation did not plan for. Answer it in the "
        "console.]");
    promptPlan.clear(); promptPlanName.clear(); renderFiles();
}

// ---------------------------------------------------------------------------
// Exports.
// ---------------------------------------------------------------------------

bool Shell::exportGeometryFile(const QString &format,const QString &path)
{
    const auto *spec=findFormat(format);
    if(!spec || path.isEmpty() || !engine) return false;
    if(!promptPlan.isEmpty()) {
        transcript->appendPlainText("[Export not sent: "+promptPlanName+
            " is still answering the engine's prompts]");
        return false;
    }
    const auto absolute=QFileInfo(path).absoluteFilePath();
    QString why;
    if(overwriteRefused(this,absolute,FileKind::Export,&why)) {
        transcript->appendPlainText("[Export refused: "+why+"]");
        return false;
    }
    const auto *action=Actions::find(QString::fromLatin1(spec->action));
    if(!action) return false;
    const QString choice=QString::fromLatin1(spec->choice);
    if(choice.isEmpty()) {
        // The command carries its own file name.
        QString problem;
        const auto command=Actions::preview(*action,{{"path",absolute}},&problem);
        if(command.isEmpty()) {
            transcript->appendPlainText("[Export not sent: "+problem+"]");
            return false;
        }
        if(!dispatch(command,"Export "+format)) return false;
    } else {
        // The engine reads an answered file name into a fixed buffer and
        // marks an answer that fills it as a continued line, so a path this
        // long would never become a file name. It is refused here, with the
        // engine's own limit named, rather than sent and silently truncated.
        const auto answer=QDir::toNativeSeparators(absolute);
        const int room=spec->answerBuffer-5;
        if(answer.toUtf8().size()>room) {
            transcript->appendPlainText("[Export not sent: this engine reads the "
                "answered file name into "+QString::number(spec->answerBuffer)+
                " bytes, and "+QString::number(answer.toUtf8().size())+
                " bytes were asked for. Choose a shorter path.]");
            return false;
        }
        // The engine's own output menu. Its prompts are answered from a plan,
        // in the order `src/display.c display_file()` asks them.
        promptPlanName="Export "+format;
        promptPlan={{"Inner clip radius","",true},
                    {"Choice:",choice,false},
                    {"Enter file name",QDir::toNativeSeparators(absolute),false}};
        if(!dispatch(action->commandTemplate,promptPlanName)) {
            promptPlan.clear(); promptPlanName.clear();
            return false;
        }
    }
    lastExportPath=absolute; lastExportFormat=format;
    renderFiles();
    return true;
}

QImage Shell::captureViewportImage(QString &why)
{
    if(!viewport || !viewport->isValid() || !viewport->context()) {
        why="The viewport is unavailable. Wait for it to finish opening and try again.";
        return {};
    }
    viewport->finishArrival();   // D-313: an image shows the model, not its entrance
    const auto image=viewport->grabFramebuffer();
    if(image.isNull()) why="The viewport did not produce an image. Try again once it has redrawn.";
    return image;
}

void Shell::copyViewportImage()
{
    QString why;
    const auto image=captureViewportImage(why);
    if(!image.isNull()) {
        auto clipboard=QGuiApplication::clipboard();
        clipboard->setImage(image);
        if(clipboard->ownsClipboard()) {
            notify("Viewport image copied to the clipboard",4000,int(Feedback::Kind::Good));
            return;
        }
        why="The clipboard is unavailable. Try again.";
    }
    notify("Could not copy viewport image. "+why,8000,int(Feedback::Kind::Error));
}

void Shell::chooseViewportImagePath()
{
    const auto suggestion=QDir(QDir::currentPath()).filePath("viewport.png");
    const auto path=QFileDialog::getSaveFileName(this,"Save viewport image",
        suggestion,"PNG image (*.png)");
    if(!path.isEmpty()) saveViewportImage(path);
}

bool Shell::saveViewportImage(const QString &path,const QByteArray &record)
{
    if(path.isEmpty()) return false;
    const auto absolute=QFileInfo(path).absoluteFilePath();
    const QFileInfo target(absolute);
    auto failed=[&](const QString &why) {
        transcript->appendPlainText("[Could not save viewport image to "+QDir::toNativeSeparators(absolute)+". "+why+"]");
        // The headline names the file and the reason; the full path follows
        // on a muted detail line, elided in the middle.
        notify("Could not save "+target.fileName()+". "+why+"\n"+QDir::toNativeSeparators(absolute),8000,
               int(Feedback::Kind::Error));
        return false;
    };
    QString why;
    if(overwriteRefused(this,absolute,FileKind::Image,&why)) return failed(why);
    const auto image=captureViewportImage(why);
    if(image.isNull()) return failed(why);

    QBuffer png;
    png.open(QIODevice::WriteOnly);
    QImageWriter writer(&png,"PNG");
    if(!writer.write(image)) return failed(writer.errorString());
    if(!(record.isEmpty()?AtomicWrite::replace(absolute,png.data(),&why)
                         :AtomicWrite::replaceTogether({{absolute,png.data()},{absolute+".json",record}},true,&why)))
        return failed(AtomicWrite::reason(absolute,why));

    lastImagePath=absolute;
    // A screenshot is a picture of this window, not engine state and not an
    // engine command, so it is said so rather than recorded as one.
    transcript->appendPlainText("[Screenshot of the viewport written to "+absolute+
        "; this is a picture of the window, not engine state]");
    renderFiles();
    notify("Saved "+target.fileName()+"\n"+QDir::toNativeSeparators(target.absolutePath()),5000,
           int(Feedback::Kind::Good),"Show in folder",[absolute] { showInFolder(absolute); });
    return true;
}

// ---------------------------------------------------------------------------
// History to script.
// ---------------------------------------------------------------------------

bool Shell::exportHistoryScript(const QString &path)
{
    if(path.isEmpty()) return false;
    const auto absolute=QFileInfo(path).absoluteFilePath();
    QString why;
    if(overwriteRefused(this,absolute,FileKind::HistoryScript,&why)) {
        transcript->appendPlainText("[History script refused: "+why+"]");
        return false;
    }
    QStringList lines;
    lines<<QString::fromLatin1(scriptMarker)
         <<"// Written "+QDateTime::currentDateTimeUtc().toString(Qt::ISODate)+" UTC";
    if(engine) {
        CommandHistory::comment(lines,"// Working directory: ",engine->workingDirectory());
        CommandHistory::comment(lines,"// EVOLVERPATH: ",engine->searchPath());
    }
    QList<std::shared_ptr<QTemporaryFile>> staged;
    auto stage=[&](const CommandHistory::Record &row) -> QString {
        // Moving a command file changes the base for nested reads. Do not
        // interpret or rewrite embedded user source to try to repair it.
        static const QRegularExpression nested(R"(\b(read|include)\b)",QRegularExpression::CaseInsensitiveOption);
        if(nested.match(QString::fromUtf8(row.source)).hasMatch()) return {};
        if(agentCommandActive && *agentCommandActive) {
            why="Export programs from the Files panel so you can choose the companion directory";
            return {};
        }
        if(QCryptographicHash::hash(row.source,QCryptographicHash::Sha256).toHex()!=row.sha256) {
            why="Captured program checksum mismatch";
            return {};
        }
        const auto pattern=absolute+".XXXXXX.cmd";
        if(TestWritePolicy::writeRefused(pattern,&why)) return {};
        auto file=std::make_shared<QTemporaryFile>(pattern);
        staged.append(file);
        if(!file->open() || file->write(row.source)!=row.source.size() || !file->flush()) {
            why="Cannot stage program beside "+absolute+": "+file->errorString();
            return {};
        }
        file->close();
        const auto command=Actions::preview(*Actions::find("session.read"),{{"path",file->fileName()}},&why);
        if(command.isEmpty() || command.toUtf8().size()>170) {
            if(why.isEmpty()) why="Program path too long for CLI replay. Choose a shorter script path.";
            return {};
        }
        return command;
    };
    QString model=engine?engine->launchModel:QString();
    // The store may have retired the launch dump after a later explicit Open.
    for(const auto &row:std::as_const(historyRecords))
        if(row.dependency==CommandHistory::Dependency::PrivateModel && row.dependencyPath==model) {
            model.clear();
            break;
        }
    if(modelHistory && modelHistory->privateInput(model)) model.clear();
    lines<<CommandHistory::script(historyRecords,engine?engine->session:QString(),model,
                                  engine?engine->options:QStringList(),stage);
    auto failed=[&] {
        transcript->appendPlainText("[History script save failed: "+why+"]");
        for(const auto &file:staged) {
            const auto path=file->fileName();
            if(!path.isEmpty() && !file->remove() && QFileInfo::exists(path))
                transcript->appendPlainText("[Could not remove staged program: "+path+"]");
        }
        return false;
    };
    if(!why.isEmpty()) return failed();
    const auto text=lines.join('\n')+'\n';
    auto bytes=text.toUtf8();
#ifdef Q_OS_WIN
    bytes.replace("\n","\r\n"); // preserve QFile Text output
#endif
    if(!AtomicWrite::replace(absolute,bytes,&why)) return failed();
    for(const auto &file:staged) file->setAutoRemove(false);
    if(!staged.isEmpty()) transcript->appendPlainText(
        QString("[Keep %1 program file(s) beside the script. See header for paths and SHA256.]").arg(staged.size()));
    if(text.contains("// Replay stops at")) transcript->appendPlainText(
        "[Partial History script. Replay stops at a temporary dependency. See the commented audit.]");
    lastScriptPath=absolute;
    transcript->appendPlainText("[History script written to "+absolute+"]");
    renderFiles();
    return true;
}

// ---------------------------------------------------------------------------
// Workspace.
// ---------------------------------------------------------------------------

QJsonObject Shell::workspaceDocument() const
{
    QJsonObject document;
    document.insert("kind",QString::fromLatin1(workspaceKind));
    document.insert("workspace_version",1);
    document.insert("saved_utc",QDateTime::currentDateTimeUtc().toString(Qt::ISODate));

    QJsonObject engineBlock;
    if(engine) {
        engineBlock.insert("working_directory",engine->workingDirectory());
        engineBlock.insert("options",QJsonArray::fromStringList(engine->options));
        const auto capabilities=engine->stateValues.value("capabilities").toObject();
        // The build settings a later reader needs to know a number came from
        // the same engine: what REAL is, how wide an element ID is, how many
        // threads ran, and which optional libraries were compiled in.
        for(const auto &key : {"real_kind","max_coordinates","element_id_bits",
                               "thread_count","metis_partitioning","threads",
                               "screen_graphics"})
            if(capabilities.contains(key))
                engineBlock.insert(key,capabilities.value(key));
        engineBlock.insert("state_generation",QString::number(engine->stateGeneration));
        engineBlock.insert("state_revision",QString::number(engine->stateRevision));
    }
    document.insert("engine",engineBlock);

    QJsonObject model;
    if(modelHistory && modelHistory->privateInput(loadedModelPath))
        model.insert("origin_model",checkpointOriginModel());
    else model.insert("path",loadedModelPath);
    if(engine && engine->haveState) {
        model.insert("present",engine->stateValues.value("model_present").toBool());
        model.insert("total_energy",engine->stateValues.value("total_energy").toString());
        model.insert("counts",engine->stateValues.value("counts"));
    }
    document.insert("model",model);

    // The camera is in `view_matrix[][]` form (D-029). Navigation is the
    // viewer's own and never reaches the engine, so what is recorded is the
    // Explore camera on screen; in Design it is the last engine camera.
    QJsonObject camera;
    const bool viewer=viewport->cameraMode==CameraMode::Engine && !viewport->camera.isEmpty();
    const Camera &held=viewer?viewport->camera:viewport->published;
    if(!held.isEmpty()) {
        camera.insert("dimension",held.dimension);
        QJsonArray view;
        for(int i=0;i<held.dimension;++i)
            for(int j=0;j<held.dimension;++j) view.append(exact(held.at(i,j)));
        camera.insert("view",view);
        camera.insert("source",viewer?
            QString("viewport camera; navigation is local and not sent to the engine"):
            QString("engine view_matrix at the current published owner state"));
    }
    // A local preview that has not been committed is not the engine's camera
    // and is never recorded as one.
    camera.insert("preview_uncommitted",viewport->previewing);
    document.insert("camera",camera);

    QJsonArray documents;
    // D-238: the Editor's documents.
    if(editorWorkspace)
        for(int i=0;i<editorWorkspace->documentCount();++i) {
            const auto path=editorWorkspace->pathAt(i);
            if(path.isEmpty()) continue;
            QJsonObject entry;
            entry.insert("path",path);
            entry.insert("kind",editorWorkspace->editorAt(i)->styler()->isScript()?".cmd":".fe");
            // Unsaved text stays the client's; a workspace records that the
            // buffer was modified and never copies its contents (phase 18).
            entry.insert("modified",editorWorkspace->editorAt(i)->isModified());
            documents.append(entry);
        }
    document.insert("documents",documents);
    document.insert("recent_models",QJsonArray::fromStringList(recentModels));

    QJsonArray history;
    for(const auto &record : historyRecords) {
        QJsonObject entry;
        entry.insert("command",record.command);
        entry.insert("origin",record.origin);
        if(record.dependency!=CommandHistory::Dependency::None) {
            entry.insert("dependency",record.dependency==CommandHistory::Dependency::Program?"program":
                         record.dependency==CommandHistory::Dependency::Results?"results":"private_model");
            entry.insert("dependency_path",record.dependencyPath);
            if(record.dependency==CommandHistory::Dependency::Program) {
                entry.insert("sha256",QString::fromLatin1(record.sha256));
                entry.insert("program_base64",QString::fromLatin1(record.source.toBase64()));
            }
        }
        entry.insert("outcome",record.outcome);
        entry.insert("row_id",record.id);
        entry.insert("group_id",record.group);
        entry.insert("session",record.session);
        entry.insert("revision",record.revision);
        entry.insert("time",record.time);
        entry.insert("error",record.error);
        entry.insert("elapsed_ms",record.elapsed);
        entry.insert("replay",record.replay==CommandHistory::Replay::Command?"command":
                     record.replay==CommandHistory::Replay::Answer?"answer":
                     record.replay==CommandHistory::Replay::StartingModel?"starting_model":"audit");
        entry.insert("owner",record.disposable?"private":record.kind==CommandHistory::Kind::Display?"system":"applied");
        entry.insert("disposable",record.disposable);
        entry.insert("hidden",record.hidden);
        entry.insert("boundary",record.boundary);
        entry.insert("context",record.context);
        entry.insert("generation",QString::number(record.generation));
        entry.insert("end_generation",QString::number(record.endGeneration));
        entry.insert("request_id",QString::number(record.request));
        entry.insert("execution_id",QString::number(record.execution));
        entry.insert("prompt_id",QString::number(record.prompt));
        entry.insert("stop_requested",record.stopRequested);
        if(record.disposable) entry.insert("run_id",record.runId);
        history.append(entry);
    }
    document.insert("history",history);

    QJsonObject files;
    files.insert("last_snapshot",lastSnapshotPath);
    files.insert("last_export",lastExportPath);
    files.insert("last_export_format",lastExportFormat);
    files.insert("last_script",lastScriptPath);
    files.insert("last_image",lastImagePath);
    files.insert("last_source_save",lastSourceSavePath);
    document.insert("files",files);
    document.insert("layout",QString::fromLatin1(saveState().toBase64()));
    // D-244: which panel and drawer pane the selectors reopen. Older readers
    // ignore the key; a layout without it restores with the defaults.
    if(workspaceChrome) document.insert("evolve_panels",workspaceChrome->state());
    document.insert("presentation",viewport->presentation.toJson());
    return document;
}

bool Shell::saveWorkspace(const QString &path)
{
    lastWorkspaceFailure.clear();
    if(path.isEmpty()) { lastWorkspaceFailure="refused: no path"; return false; }
    if(modelHistory && modelHistory->privateInput(loadedModelPath)) {
        notify("This History state is temporary. Save a snapshot and open it before saving the workspace.",10000);
        lastWorkspaceFailure="refused: the loaded model is a temporary History input";
        return false;
    }
    const auto absolute=QFileInfo(path).absoluteFilePath();
    QString why;
    if(overwriteRefused(this,absolute,FileKind::Workspace,&why)) {
        transcript->appendPlainText("[Workspace refused: "+why+"]");
        lastWorkspaceFailure="refused by the overwrite policy: "+why;
        return false;
    }
    const auto bytes=QJsonDocument(workspaceDocument()).toJson(QJsonDocument::Indented);
    if(!AtomicWrite::replace(absolute,bytes,&why)) {
        transcript->appendPlainText("[Workspace save failed: "+why+"]");
        lastWorkspaceFailure="write failed: "+why;
        return false;
    }
    lastWorkspacePath=absolute;
    workspaceNote="Workspace saved. It records how this session was set up; it "
                  "is not the surface and not the source.";
    transcript->appendPlainText("[Workspace written to "+absolute+
        ". It records the session setup, not the surface: the surface is a "
        "Save snapshot and the source is a source save]");
    renderFiles();
    return true;
}

bool Shell::loadWorkspace(const QString &path)
{
    if(path.isEmpty()) return false;
    const auto absolute=QFileInfo(path).absoluteFilePath();
    QFile file(absolute);
    if(!file.open(QIODevice::ReadOnly)) {
        transcript->appendPlainText("[Workspace could not be read from "+absolute+"]");
        return false;
    }
    QJsonParseError error{};
    const auto document=QJsonDocument::fromJson(file.readAll(),&error).object();
    if(error.error!=QJsonParseError::NoError ||
       document.value("kind").toString()!=QString::fromLatin1(workspaceKind)) {
        transcript->appendPlainText("[Not a GUI workspace: "+absolute+" is "+
            fileKindName(fileKind(absolute))+"]");
        return false;
    }
    if(document.value("workspace_version").toInt()!=1) {
        transcript->appendPlainText("[Workspace version "+
            QString::number(document.value("workspace_version").toInt())+
            " is not one this build reads]");
        return false;
    }
    for(const auto &value:document.value("history").toArray()) {
        if(value.toObject().contains("program_base64")) {
            transcript->appendPlainText("[Workspace program runs are audit only. Recover the original command file "
                "by decoding program_base64 in its History entry and checking sha256.]");
            break;
        }
    }
    const auto model=document.value("model").toObject().value("path").toString();
    QStringList options;
    for(const auto &entry:document.value("engine").toObject().value("options").toArray())
        options.append(entry.toString());
    const bool relaunch=engine && !options.isEmpty() && options!=engine->options && relaunchRequested;
    if(engine && (relaunch ||
       (QFileInfo(model).isFile() && QFileInfo(model)!=QFileInfo(loadedModelPath))) &&
       !SavePrompt::surface(*this)) return false;
    // Client state first: none of it needs the engine.
    const auto recent=document.value("recent_models").toArray();
    recentModels.clear();
    for(const auto &entry : recent) recentModels.append(entry.toString());
    rebuildRecent();
    const auto layout=QByteArray::fromBase64(document.value("layout").toString().toLatin1());
    if(!layout.isEmpty()) {
        restoreState(layout);
        // D-244: a layout saved before the rail keeps every panel open in one
        // tab group; restore its current tab as the open panel.
        if(workspaceChrome && !designMode && !editorMode) workspaceChrome->restored(document.value("evolve_panels").toObject());
    }
    for(const auto &entry : document.value("documents").toArray()) {
        const auto document=entry.toObject().value("path").toString();
        if(QFileInfo(document).isFile()) { buildEditorWorkspace(); editorWorkspace->openFile(document); }
    }
    const auto files=document.value("files").toObject();
    lastSnapshotPath=files.value("last_snapshot").toString();
    lastExportPath=files.value("last_export").toString();
    lastExportFormat=files.value("last_export_format").toString();
    lastScriptPath=files.value("last_script").toString();
    lastImagePath=files.value("last_image").toString();
    lastSourceSavePath=files.value("last_source_save").toString();
    lastWorkspacePath=absolute;

    // Engine state is the engine's to restore. A launch profile that differs
    // from the running engine's needs a new process, because `src/tmain.c`
    // reads those options once at startup; the model and the camera are then
    // applied at the engine's own boundaries by `pumpWorkspace`.
    pendingWorkspace=document;
    if(relaunch) {
        workspaceNote="Restarting the engine with the recorded launch profile "+
            options.join(' ')+".";
        transcript->appendPlainText("["+workspaceNote+"]");
        pendingWorkspace.insert("relaunched",true);
        const auto *previous=engine;
        relaunchRequested(options,model);
        // The recorded profile runs now, so a later restart keeps it (FIX-330).
        if(engine!=previous) syncStartupSettings(settingsStore,options);
    } else {
        workspaceNote="Workspace loaded. The model and camera are applied at the "
                      "engine's next ready boundary.";
    }
    QStringList warnings;
    viewport->setPresentation(ViewPresentation::fromJson(document.value("presentation").toObject(),&warnings));
    if(!warnings.isEmpty()) {
        workspaceNote+=" "+warnings.join("; ");
        pendingWorkspace.insert("presentation_warnings"," "+warnings.join("; "));
        transcript->appendPlainText("[Workspace presentation: "+warnings.join("; ")+"]");
    }
    renderFiles();
    pumpWorkspace();
    return true;
}

void Shell::pumpWorkspace()
{
    if(pendingWorkspace.isEmpty() || !engine) return;
    const QString presentationWarnings=pendingWorkspace.value("presentation_warnings").toString();
    if(engine->failed || engine->finished) return;
    if(!engine->ready || engine->busy() || !engine->inputContext().isEmpty()) {
        // The startup file-name prompt is a ready place to load the model.
        if(engine->inputContext()!="file_name") return;
    }
    const auto model=pendingWorkspace.value("model").toObject().value("path").toString();
    if(!model.isEmpty() && QFileInfo(model).isFile() &&
       QFileInfo(model).absoluteFilePath()!=QFileInfo(loadedModelPath).absoluteFilePath()) {
        if(openModel(model)) return;     // the camera waits for the next boundary
    }
    if(!engine->ready || !engine->inputContext().isEmpty()) return;
    if(!engine->stateValues.value("model_present").toBool()) {
        pendingWorkspace=QJsonObject();
        workspaceNote="Workspace loaded, but no model was restored: "+
            (model.isEmpty()?QString("the workspace recorded none."):
                             QString("%1 is not there.").arg(model));
        workspaceNote+=presentationWarnings;renderFiles(); return;
    }
    const auto camera=pendingWorkspace.value("camera").toObject();
    const int dimension=camera.value("dimension").toInt();
    const auto view=camera.value("view").toArray();
    pendingWorkspace=QJsonObject();
    if(dimension<=0 || view.size()!=dimension*dimension) {
        workspaceNote="Workspace loaded; it recorded no camera, so the engine's "
                      "own view matrix is left alone.";
        workspaceNote+=presentationWarnings;renderFiles(); return;
    }
    Camera restored;
    if(dimension!=viewport->camera.dimension) {
        workspaceNote="View saved for a different model dimension";
        workspaceNote+=presentationWarnings;
        renderFiles();return;
    }
    restored.dimension=dimension;
    restored.view.resize(dimension*dimension);
    for(int i=0;i<view.size();++i) restored.view[i]=view.at(i).toString().toDouble();
    // Restored like a dragged camera: on screen only, nothing sent.
    viewport->camera=restored;
    viewport->commitCamera();
    viewport->update();
    workspaceNote="Workspace loaded; the recorded camera was restored in the viewport.";
    workspaceNote+=presentationWarnings;
    renderFiles();
}

// ---------------------------------------------------------------------------
// The panel.
// ---------------------------------------------------------------------------

void Shell::buildFilesPanel()
{
    auto page=new QWidget;
    auto layout=new QVBoxLayout(page);
    layout->setContentsMargins(8,8,8,8);

    auto status=new QLabel;
    filesControls.status=status;
    status->setObjectName("filesStatus");
    status->setWordWrap(true);
    status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(status);
    auto exactPaths=new QLabel;filesControls.exactPaths=exactPaths;
    exactPaths->setObjectName("filesExactPaths");layout->addWidget(exactPaths);
    layout->addWidget(buildSessionFilesPanel());
    layout->addWidget(buildExternalPanel());

    auto saves=new QGroupBox("What each save writes");
    auto savesForm=new QFormLayout(saves);

    auto sourceButton=new QPushButton("Save source..."); Theme::setRole(sourceButton,"command","save");
    sourceButton->setObjectName("filesSaveSource");
    sourceButton->setToolTip("Writes the text in the active editor tab. The "
                             "engine has not seen it until you run the file.");
    connect(sourceButton,&QPushButton::clicked,this,[this] {
        // D-238: the current Editor document.
        const int index=editorWorkspace?editorWorkspace->currentIndex():-1;
        if(index<0) { transcript->appendPlainText("[No Editor document is open]"); return; }
        const auto suggestion=editorWorkspace->pathAt(index);
        const auto path=QFileDialog::getSaveFileName(this,
            "Save source (editor text, not engine state)",suggestion,
            "Evolver source (*.fe *.cmd);;All files (*)");
        if(path.isEmpty()) return;
        QString why;
        const auto kind=editorWorkspace->editorAt(index)->styler()->isScript()?
            FileKind::CommandFile:FileKind::Datafile;
        if(overwriteRefused(this,path,kind,&why)) {
            transcript->appendPlainText("[Source save refused: "+why+"]");
            return;
        }
        if(editorWorkspace->saveAs(index,path,&why)) { lastSourceSavePath=QFileInfo(path).absoluteFilePath();
                                                       renderFiles(); }
        else transcript->appendPlainText("[Source save refused: "+why+"]");
    });
    savesForm->addRow("Source",sourceButton);

    auto snapshotButton=new QPushButton("Save snapshot..."); Theme::setRole(snapshotButton,"command","camera");
    snapshotButton->setObjectName("filesSaveSnapshot");
    snapshotButton->setToolTip("The engine's own `dump` of the live surface, "
                               "written by the engine, not by this window.");
    connect(snapshotButton,&QPushButton::clicked,this,[this] {
        const auto suggestion=lastSnapshotPath.isEmpty()?
            QDir(QDir::currentPath()).filePath("snapshot.dmp"):lastSnapshotPath;
        const auto path=QFileDialog::getSaveFileName(this,
            "Save runtime snapshot (the live surface)",suggestion,
            "Evolver dumps (*.dmp);;All files (*)");
        if(path.isEmpty()) return;
        QString why;
        if(overwriteRefused(this,path,FileKind::Snapshot,&why)) {
            transcript->appendPlainText("[Save snapshot refused: "+why+"]");
            return;
        }
        saveSnapshot(path);
    });
    savesForm->addRow("Runtime snapshot",snapshotButton);

    auto workspaceButton=new QPushButton("Save workspace..."); Theme::setRole(workspaceButton,"command","save");
    workspaceButton->setObjectName("filesSaveWorkspace");
    workspaceButton->setToolTip("How this session was set up: engine launch "
                                "profile, model, camera, documents and history.");
    connect(workspaceButton,&QPushButton::clicked,this,[this] {
        const auto suggestion=lastWorkspacePath.isEmpty()?
            QDir(QDir::currentPath()).filePath("session.evw"):lastWorkspacePath;
        const auto path=QFileDialog::getSaveFileName(this,"Save workspace (session setup)",
            suggestion,"Evolver GUI workspace (*.evw);;All files (*)");
        if(!path.isEmpty()) saveWorkspace(path);
    });
    savesForm->addRow("Workspace",workspaceButton);

    auto loadWorkspaceButton=new QPushButton("Load workspace..."); Theme::setRole(loadWorkspaceButton,"command","folder-open");
    loadWorkspaceButton->setObjectName("filesLoadWorkspace");
    connect(loadWorkspaceButton,&QPushButton::clicked,this,[this] {
        const auto path=QFileDialog::getOpenFileName(this,"Load workspace",
            QDir::currentPath(),"Evolver GUI workspace (*.evw);;All files (*)");
        if(!path.isEmpty()) loadWorkspace(path);
    });
    savesForm->addRow(QString(),loadWorkspaceButton);
    layout->addWidget(saves);

    auto exports=new QGroupBox("Export the picture");
    auto exportsForm=new QFormLayout(exports);
    auto format=new QComboBox;
    format->setObjectName("filesExportFormat");
    for(const auto &entry : exportFormats())
        format->addItem(QString::fromLatin1(entry.title),QString::fromLatin1(entry.id));
    exportsForm->addRow("Format",format);

    auto note=new QLabel;
    note->setObjectName("filesExportNote");
    note->setWordWrap(true);
    auto describe=[this,format,note] {
        const auto *spec=findFormat(format->currentData().toString());
        if(!spec) return;
        const auto *action=Actions::find(QString::fromLatin1(spec->action));
        QString text="Writes "+QString::fromLatin1(spec->written)+". ";
        if(QString::fromLatin1(spec->choice).isEmpty())
            text+="Command: "+(action?action->commandTemplate:QString())+".";
        else text+="Sends "+(action?action->commandTemplate:QString())+
             ", then answers the engine's own prompts: Choice: "+
             QString::fromLatin1(spec->choice)+", then the file name.";
        note->setText(text);
    };
    connect(format,&QComboBox::currentIndexChanged,this,describe);
    describe();
    exportsForm->addRow(QString(),note);

    auto exportButton=new QPushButton("Export..."); Theme::setRole(exportButton,"command","save");
    exportButton->setObjectName("filesExport");
    connect(exportButton,&QPushButton::clicked,this,[this,format] {
        const auto id=format->currentData().toString();
        const auto *spec=findFormat(id);
        if(!spec) return;
        const auto suffix=QString::fromLatin1(spec->suffix);
        const auto suggestion=QDir(QDir::currentPath()).filePath("export"+suffix);
        const auto path=QFileDialog::getSaveFileName(this,
            "Export "+QString::fromLatin1(spec->title),suggestion,"All files (*)");
        if(!path.isEmpty()) exportGeometryFile(id,path);
    });
    exportsForm->addRow(QString(),exportButton);

    auto shot=new QPushButton("Save viewport screenshot..."); Theme::setRole(shot,"command","image");
    shot->setObjectName("filesScreenshot");
    shot->setToolTip("A picture of this window's viewport. Not engine state, "
                     "and not an engine command.");
    connect(shot,&QPushButton::clicked,this,&Shell::chooseViewportImagePath);
    exportsForm->addRow("Screenshot",shot);
    layout->addWidget(exports);

    auto reproduce=new QGroupBox("Reproduce this session");
    auto reproduceForm=new QFormLayout(reproduce);
    auto script=new QPushButton("Export history as a script..."); Theme::setRole(script,"command","terminal");
    script->setObjectName("filesExportScript");
    script->setToolTip("Export commands for CLI replay. Generated programs are saved beside the script. Check the header for replay limits.");
    connect(script,&QPushButton::clicked,this,[this] {
        const auto suggestion=lastScriptPath.isEmpty()?
            QDir(QDir::currentPath()).filePath("session.cmd"):lastScriptPath;
        const auto path=QFileDialog::getSaveFileName(this,"Export history script",
            suggestion,"Evolver command files (*.cmd);;All files (*)");
        if(!path.isEmpty()) exportHistoryScript(path);
    });
    reproduceForm->addRow("History script",script);

    auto profile=new QLabel;
    filesControls.profile=profile;
    profile->setObjectName("filesLaunchProfile");
    profile->setWordWrap(true);
    profile->setTextInteractionFlags(Qt::TextSelectableByMouse);
    reproduceForm->addRow("Launch profile",profile);
    auto startup=new QPushButton("Startup options..."); Theme::setRole(startup,"command","settings-2");
    startup->setObjectName("filesStartupOptions");
    startup->setToolTip("Compose the engine's startup options with named controls "
                        "and restart the engine with them");
    connect(startup,&QPushButton::clicked,this,[this] { showStartupOptions(); });
    reproduceForm->addRow(QString(),startup);
    layout->addWidget(reproduce);
    layout->addStretch(1);

    auto scroll=new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(page);
    Responsive::makeVerticalScroll(scroll);Responsive::tame(page,scroll->viewport());

    filesDock=new QDockWidget("Files",this);
    filesDock->setObjectName("files");
    filesDock->setWidget(scroll);
    addDockWidget(Qt::RightDockWidgetArea,filesDock);
    if(inspectorDock) { tabifyDockWidget(inspectorDock,filesDock); inspectorDock->raise(); }
    // D-260: the workflow presents a hidden Files dock when it is exposed.
    connect(filesDock,&QDockWidget::visibilityChanged,this,[this](bool visible) { if(visible && filesStale) renderFiles(); });

    // The File menu reaches the same routes, so a menu item and a panel button
    // cannot disagree about which of the four kinds of save they perform.
    QMenu *fileMenu=menuBar()->actions().isEmpty()?nullptr:
        menuBar()->actions().first()->menu();
    if(fileMenu) {
        auto before=fileMenu->actions().isEmpty()?nullptr:fileMenu->actions().last();
        auto separator=new QAction(this); separator->setSeparator(true);
        fileMenu->insertAction(before,separator);
        auto saveWorkspaceAction=new QAction("Save &workspace...",this);
        saveWorkspaceAction->setObjectName("saveWorkspaceAction");
        connect(saveWorkspaceAction,&QAction::triggered,workspaceButton,&QPushButton::click);
        fileMenu->insertAction(before,saveWorkspaceAction);
        auto loadWorkspaceAction=new QAction("&Load workspace...",this);
        loadWorkspaceAction->setObjectName("loadWorkspaceAction");
        connect(loadWorkspaceAction,&QAction::triggered,loadWorkspaceButton,&QPushButton::click);
        fileMenu->insertAction(before,loadWorkspaceAction);
        auto exportAction=new QAction("&Export picture...",this);
        exportAction->setObjectName("exportPictureAction");
        connect(exportAction,&QAction::triggered,exportButton,&QPushButton::click);
        fileMenu->insertAction(before,exportAction);
        auto scriptAction=new QAction("Export &history script...",this);
        scriptAction->setObjectName("exportHistoryScriptAction");
        connect(scriptAction,&QAction::triggered,script,&QPushButton::click);
        fileMenu->insertAction(before,scriptAction);
    }
    for(auto action : menuBar()->actions())
        if(action->menu() && action->text()=="&Window")
            action->menu()->addAction(filesDock->toggleViewAction());
    renderFiles();
}

void Shell::renderFiles()
{
    if(!filesDock) return;
    REFRESH_PROBE("Shell::renderFiles");
    filesStale=false;
    filesPresented=filesInputs();
    renderSessionFiles();
    renderExternalPanel();
    auto status=filesControls.status.data();
    auto profile=filesControls.profile.data();
    if(!status || !profile) return;
    auto shown=[](const QString &path) {
        return path.isEmpty()?QString("-"):QDir::toNativeSeparators(path);
    };
    const int sourceIndex=editorWorkspace?editorWorkspace->currentIndex():-1;     // D-238: the Editor document
    Ide::FeEditor *editor=sourceIndex>=0?editorWorkspace->editorAt(sourceIndex):nullptr;
    QStringList lines;
    lines<<"<b>Source</b> (editor text): "+
           (editor?(editor->isModified()?QString("modified, the engine has not seen it"):
                                                     QString("saved")):
                   QString("no Editor document open"));
    lines<<"<b>Fluid design</b> (GUI document): "+QString(designUndo.isClean()?"saved":"modified");
    if(!promptPlan.isEmpty())
        lines<<"<i>"+promptPlanName+" is answering the engine's prompts.</i>";
    if(!workspaceNote.isEmpty()) lines<<"<i>"+workspaceNote.toHtmlEscaped()+"</i>";
    status->setText(lines.join("<br>"));
    QStringList paths;
    paths<<"Source (editor text): "+(editor?shown(editorWorkspace->pathAt(sourceIndex)):QString("-"));
    paths<<"Runtime snapshot (engine dump): "+shown(lastSnapshotPath);
    paths<<"Fluid design (GUI document): "+shown(designPath);
    paths<<"Workspace (session setup): "+shown(lastWorkspacePath);
    paths<<"Last export: "+shown(lastExportPath)+(lastExportFormat.isEmpty()?QString():" ("+lastExportFormat+")");
    paths<<"Last screenshot: "+shown(lastImagePath);
    paths<<"Last history script: "+shown(lastScriptPath);
    if(auto exactPaths=filesControls.exactPaths.data())Responsive::exactText(exactPaths,paths.join('\n'));

    QStringList settings;
    if(engine) {
        settings<<"Engine options: "+(engine->options.isEmpty()?
            QString("(none)"):engine->options.join(' '));
        // 21ad: -Z waits for a debugger to be attached to this process.
        if(engine->childProcessId()>0)
            settings<<"Engine process id: "+QString::number(engine->childProcessId());
        const auto capabilities=engine->stateValues.value("capabilities").toObject();
        if(!capabilities.isEmpty()) {
            settings<<"REAL: "+capabilities.value("real_kind").toString()+
                ", MAXCOORD "+capabilities.value("max_coordinates").toString()+
                ", element ID bits "+capabilities.value("element_id_bits").toString();
            settings<<"Threads: "+capabilities.value("thread_count").toString()+
                ", METIS: "+(capabilities.value("metis_partitioning").toBool()?
                             QString("available"):QString("not in this build"));
        }
    }
    settings<<"Model: "+shown(loadedModelPath);
    Responsive::exactText(profile,settings.join("\n"));
}
