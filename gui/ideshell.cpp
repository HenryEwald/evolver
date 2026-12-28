// D-238: Shell's side of the Editor workspace (planning/ide/). The workspace
// is the second page of the centre stack and has its own ribbon tool bar;
// entering it hides the Explore docks the way Design does and restores them
// on leaving.
#include "shell.h"
#include "commandhistory.h"
#include "refreshprobe.h"
#include "workspacechrome.h"
#include "ide/editorworkspace.h"
#include "appearancedialog.h"
#include "actions.h"
#include "engine.h"
#include "viewport.h"
#include "ide/feindex.h"
#include "ide/fetopology.h"
#include "ide/documentstate.h"
#include "ide/feeditor.h"

#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QStackedWidget>
#include <QStatusBar>
#include <QToolBar>
#include <QTimer>

void Shell::buildEditorWorkspace()
{
    if(editorWorkspace) return;
    editorWorkspace=new Ide::EditorWorkspace;
    editorWorkspace->statusMessage=[this](const QString &text) { notify(text,8000); };
    editorWorkspace->openAppearance=[this] { editAppearance(this,settingsStore); };
    editorWorkspace->attachSettings(settingsStore);   // D-275 Task 11
    editorWorkspace->openPageSettings=[this](QWidget *anchor) { showPageSettings(anchor,"Editor"); };
    // Task 19: ">" in Go to anything lists the registry and opens its form,
    // which sends through Shell::dispatch like every other action.
    editorWorkspace->actionTitles=[] {
        QVector<QPair<QString,QString>> out;
        for(const auto &a:Actions::all()) out.append({a.id,a.title});
        return out;
    };
    editorWorkspace->runAction=[this](const QString &id) { openActionForm(id); };
    // Task 24 (IDE-5): the preview engine is a fresh process of the session's
    // executable; it never receives text through the session.
    editorWorkspace->engineExecutable=[this] { return engine?engine->executablePath():QString(); };
    // Task 27 (IDE-5, IDE-6): what the session holds, read from the engine's
    // published state only, and the two routes out: the startup load and
    // dispatch with the origin "editor", so History records every run.
    editorWorkspace->session=[this] {
        Ide::EditorWorkspace::SessionView s;
        if(!engine) return s;
        s.engine=!engine->failed && !engine->finished;
        const bool fileName=engine->inputContext()=="file_name";
        s.busy=s.engine && (engine->busy() || (!engine->ready && !fileName));
        s.canLoad=s.engine && ((engine->ready && !engine->busy()) || fileName);
        s.haveState=engine->haveState;
        s.modelPresent=engine->haveState && engine->stateValues.value("model_present").toBool(true) && !fileName;
        s.canRun=s.engine && engine->ready && !engine->busy() && engine->inputContext().isEmpty() && s.modelPresent;
        s.engineId=engineSession;
        s.generation=engine->stateGeneration; s.revision=engine->stateRevision;
        s.loadedPath=loadedModelPath;
        s.loadRow=modelLoadRecord;
        if(modelLoadRecord>=0 && modelLoadRecord<historyRecords.size()) {
            const auto &load=historyRecords.at(modelLoadRecord);
            s.loadOutcome=load.outcome;
            s.loadGeneration=load.endGeneration;
        }
        s.loadedSha=modelLoadSha;                                       // D-244 stage 5
        s.breakpoints=engine->stateValues.value("breakpoints").toArray();   // Task 28
        s.prompt=engine->promptFor();
        s.parameters=engine->stateValues.value("parameters").toArray();   // Task 29
        s.bodies=engine->stateValues.value("bodies").toArray();
        return s;
    };
    editorWorkspace->indexSettled=[this] { syncEditorDatafile(); };
    editorWorkspace->openModelFile=[this](const QString &path,QString *why) {
        return openSharedDatafile(path,"Editor Open",why);
    };
    editorWorkspace->applyPath=[this](const QString &path,QString *why) { return applyEditorFile(path,why); };
    // D-244 stage 5: the combined destination, through the same Apply.
    editorWorkspace->applyAndOpen=[this](QString *why) { return applyAndOpenEvolve("Editor",why); };
    editorWorkspace->runCommand=[this](const QString &text) { return dispatch(text,"editor"); };
    editorWorkspace->trackedCommand=[this](const QString &text,Ide::EditorWorkspace::CommandDone done) {
        return dispatch(text,"editor",nullptr,[this,done](Receipt receipt,const CommandHistory::Record &row) {
            done(currentEngineSession(receipt.session) && row.outcome=="ok" &&
                 row.endGeneration==engine->stateGeneration && row.revision==QString::number(engine->stateRevision));
        });
    };
    editorWorkspace->stopRun=[this] { requestStop(); };
    editorWorkspace->fixGuide=[this](const QString &message) { return fixGuide("editor-problem",message); };
    // Task 28: the Debug prompt replies are the registry's debug.* actions.
    editorWorkspace->runActionId=[this](const QString &id) { return runAction(id,{},"editor"); };
    editorWorkspace->actionUnavailable=[this](const QString &id) {
        const auto *spec=Actions::find(id);
        if(!spec || !engine) return QStringLiteral("no engine");
        const auto status=Actions::availability(*spec,engine->stateValues,engine->haveState);
        return status.usable()?QString():status.explanation;
    };
    // Task 29 (legend 13): a second, read-only view of the session's
    // snapshots. Its camera never reaches the engine (no shell dispatch reads
    // it for a sync); a click selects through the ordinary selection route and moves
    // the caret to the element's row through the binding.
    editorPreview=new Viewport;
    editorPreview->setObjectName("idePreviewView");
    // QA-021, QA-022: small enough that the Editor with a bottom dock fits
    // 576 px (1280x720 at 125%) and 512 px (1366x768 at 150%).
    editorPreview->setMinimumHeight(56);
    editorPreview->picked=[this](const Viewport::Pick &pick) {
        if(!pick.hit || !pick.id) return;
        // T4 (FIX-091): no caret jump or selection from a superseded picture.
        if(const auto stale=pictureStaleReason(); !stale.isEmpty()) {
            clearSelection("pick refused: "+stale);
            notify("Pick refused: "+stale,6000);
            return;
        }
        const QString key=editorKeyFor(pick.type,pick.id);
        if(!key.isEmpty()) editorWorkspace->moveCaretToElement(loadedModelPath,key);
        selectElement(pick.type,pick.id,pick.transformIndex,"the Editor preview");
        refreshEditorHighlight();
    };
    editorWorkspace->setPreviewWidget(editorPreview);
    geometryShown=0; renderGeometry();                // the snapshot already published
    editorWorkspace->caretElement=[this] { refreshEditorHighlight(); };
    editorWorkspace->sessionDetail=[this](const QString &key) { return editorBindingDetail(key); };
    editorWorkspace->selectInExplore=[this](const QString &key) {
        selectWorkspace(Workspace::Evolve,WorkspaceReason::Selection);
        QString message;
        selectAuthorElement(key,&message);
        notify(message,8000);
    };
    centreStack->addWidget(editorWorkspace);
    editorRibbonHost=new QToolBar("Editor ribbon",this);
    editorRibbonHost->setObjectName("editorRibbon");
    editorRibbonHost->setMovable(false); editorRibbonHost->setFloatable(false);
    editorRibbonHost->addWidget(editorWorkspace->ribbon());
    Theme::setOverflow(editorRibbonHost,"More toolbar actions");
    addToolBarBreak(Qt::TopToolBarArea);
    addToolBar(Qt::TopToolBarArea,editorRibbonHost);
    editorRibbonHost->hide();
    // D-250: the shared datafile the engine loaded before this workspace
    // existed opens now, before the caller's document (a Detach, a tutorial
    // practice copy, a source File > Open), so that document stays current.
    syncEditorDatafile();
}

void Shell::setEditorMode(bool on)
{
    if(on) buildEditorWorkspace();
    if(!editorWorkspace || editorMode==on) return;
    editorMode=on;
    if(on) setProperty("beforeEditorLayout",saveState());
    // QA-003: a stack is as wide as its widest page, so the hidden Editor
    // page would keep the Design and Explore windows about 1000 px wide.
    // Only the page being shown sets the minimum size; set it before the
    // docks come back, or the window grows for good on the way.
    QWidget *target=on?static_cast<QWidget *>(editorWorkspace):viewportCentre;
    for(int i=0;i<centreStack->count();++i) {
        auto page=centreStack->widget(i);
        const auto policy=page==target?QSizePolicy::Preferred:QSizePolicy::Ignored;
        page->setSizePolicy(policy,policy);
    }
    centreStack->updateGeometry();
    // QA-007: hide the Editor ribbon before the Explore toolbar and docks
    // come back; with both shown the window grows taller and stays so.
    if(!on) editorRibbonHost->hide();
    for(auto dock:findChildren<QDockWidget *>()) {
        // The Tutorial dock follows the learner across workspaces.
        if(dock->property("workspaceIndependent").toBool()) continue;
        if(on) { dock->setProperty("beforeEditorVisible",dock->isVisible()); dock->hide(); }
        else if(dock->property("beforeEditorVisible").toBool()) dock->show();
    }
    // D-244: the shared workspace header replaces the session toolbar's row;
    // like Design, the Editor shows only its own ribbon under the header, and
    // the session actions stay in the Window menu with their shortcuts.
    for(const char *name:{"workflow","workspace","evolveDrawer"}) if(auto bar=findChild<QToolBar *>(name)) {
        if(on) { bar->setProperty("beforeEditorVisible",bar->isVisible()); bar->hide(); }
        else if(bar->property("beforeEditorVisible").toBool()) bar->show();
    }
    // Task 27: the Console tab borrows the console dock's widget (one
    // transcript, one input) and gives it back on leaving.
    if(on) {
        if(QWidget *console=consoleDock->widget()) {
            consoleDock->setWidget(nullptr);
            editorWorkspace->setConsoleWidget(console);
        }
    }
    else if(QWidget *console=editorWorkspace->takeConsoleWidget()) consoleDock->setWidget(console);
    editorRibbonHost->setVisible(on);
    centreStack->setCurrentWidget(on?static_cast<QWidget *>(editorWorkspace):viewportCentre);
    if(!on) restoreState(property("beforeEditorLayout").toByteArray());
    if(on) {
        syncEditorDatafile();
        editorWorkspace->sessionChanged();
    }
    // Critique F19: one status bar. The Editor's caret, indent, encoding and
    // problem facts sit in the window's status bar while the Editor is open.
    if(auto row=editorWorkspace->findChild<QWidget *>("ideStatus")) {
        if(row->parentWidget()!=statusBar()) {
            row->setProperty("statusChipRow",true);
            statusBar()->insertPermanentWidget(0,row,1);
        }
        row->setVisible(on);
    } else if(auto row=statusBar()->findChild<QWidget *>("ideStatus")) row->setVisible(on);
    // Critique F3/F7: a short, timed note instead of a message that stays
    // in the status bar after it stops being news.
    statusLine(on?"Editor: edits change the text only. Apply loads them into Evolve.":
                  "Editor documents stay open",5000);
    refreshWorkspaceBar();
    if(workspaceChrome) workspaceChrome->sync();
}

bool Shell::applyEditorFile(const QString &path,QString *why)
{
    auto refuse=[&](const QString &text) { if(why) *why=text; return false; };
    if(!engine) return refuse("there is no session engine");
    if(seedSweepRunning()) return refuse("a seed sweep is running");
    const QString absolute=QFileInfo(path).absoluteFilePath();
    const bool fresh=engine->failed || engine->finished;
    if(fresh) {
        // Plan 5.8, no session engine: start one with the file, keeping the
        // launch options the last engine ran with.
        if(!relaunchRequested) return refuse("this window cannot start an engine");
        relaunchRequested(engine->options,absolute);
    } else if(!openModel(absolute,"Editor Apply",true)) return refuse("the engine is not at a prompt that takes a model");
    modelOrigin=ModelOrigin::Editor;
    transcript->appendPlainText("[Editor Apply: loading "+QDir::toNativeSeparators(absolute)+"]");
    return true;
}

// Adopt a named load only when the engine has published its new model.
void Shell::observeDatafileLoad()
{
    if(!treeNamePending || !engine || !engine->haveState) return;
    if(modelLoadRecord>=0 && modelLoadRecord<historyRecords.size()) {
        const QString outcome=historyRecords[modelLoadRecord].outcome;
        if(outcome=="sent") return;
        if(outcome!="ok") {
            treeNamePending=false;
            return;
        }
    }
    if(treeNameFromState && engine->stateGeneration==treeNameFrom) return;
    treeNamePending=false;
    if(!engine->stateValues.value("model_present").toBool()) return;
    treeDatafile=treeNamePath;
    treeDatafileGeneration=engine->stateGeneration;
    if(shareDatafileLoad && !modelLoadBytes.isEmpty()) {
        sharedDatafile=treeDatafile;
        sharedDatafileGeneration=treeDatafileGeneration;
        editorDatafilePending=designDatafilePending=true;
    }
    if(editorWorkspace) syncEditorDatafile();
    if(browser) syncDesignDatafile();
}

void Shell::syncEditorDatafile()
{
    if(!engine || !editorWorkspace || treeNamePending ||
       treeDatafileGeneration!=engine->stateGeneration || treeDatafile!=loadedModelPath ||
       QFileInfo(treeDatafile).suffix().compare("fe",Qt::CaseInsensitive)!=0) return;
    if(editorDatafilePending && sharedDatafileGeneration==engine->stateGeneration) {
        editorDatafilePending=false;
        QString why;
        if(!editorWorkspace->openFile(sharedDatafile,&why)) notify(why,8000);
    }
    if(!editorMode) return;
    if(authorBinding.documentId!=treeDatafile || authorBinding.generation!=treeDatafileGeneration) {
        // D-261: the Editor's worker is indexing these exact bytes; bind when
        // it lands (indexSettled) instead of indexing them again here.
        if(editorWorkspace->indexPending(treeDatafile,modelLoadSha) && treeDatafile==loadedModelPath) return;
        beginEditorBinding(treeDatafileGeneration-1,treeDatafile);
    }
    updateAuthorBinding();
    QTimer::singleShot(0,this,[this] { pumpElementQueries(); });
}

// Task 29 (plan section 6 item 8): authorBinding, rebased onto the Editor
// document. The keys are the applied file's datafile labels from its FeIndex
// ("face:2"), in place of the Author model's AuthorIds; the paging, the
// structure check and the refusals in authorbinding.cpp are unchanged.
void Shell::beginEditorBinding(quint64 fromGeneration,const QString &path)
{
    if(path!=loadedModelPath || modelLoadBytes.isEmpty()) return;
    REFRESH_PROBE("Shell::beginEditorBinding");
    // Latency audit section 3: the Editor's worker usually indexed these
    // exact bytes already (same path, SHA-256 of the text equal to the
    // loaded bytes, datafile rules). Otherwise decode and index them here.
    std::shared_ptr<const Ide::FeIndex> shared=editorWorkspace?
        editorWorkspace->indexOfBytes(path,modelLoadSha):nullptr;
    if(shared) { REFRESH_PROBE("Shell::beginEditorBinding shared index"); }
    else {
        REFRESH_PROBE("Shell::beginEditorBinding FeIndex::build");
        const QString text=Ide::DocumentState::fromBytes(modelLoadBytes,path).text();
        shared=std::make_shared<const Ide::FeIndex>(Ide::FeIndex::build(text,path,false,0));
    }
    const Ide::FeIndex &ix=*shared;
    AuthorBinding binding;
    binding.documentId=path;
    binding.fromGeneration=fromGeneration;
    binding.state=AuthorBinding::State::Pending;
    auto key=[](const char *word,int label) { return QString::fromLatin1(word)+u':'+QString::number(label); };
    const bool simplex=ix.shape.representation==u"simplex";
    binding.stringModel=ix.shape.representation==u"string";
    for(int r=0;r<ix.rows.size();++r) {
        const auto &row=ix.rows[r];
        const QString label=QString::number(row.label);
        switch(row.type) {
        case Ide::SymbolKind::Vertex: binding.labels[ElementKey::Vertex].insert(label,key("vertex",row.label)); break;
        case Ide::SymbolKind::Edge: {
            binding.labels[ElementKey::Edge].insert(label,key("edge",row.label));
            const auto ends=Ide::verticesOfEdge(ix,r);
            if(ends.size()==2) binding.edgeEnds.insert(key("edge",row.label),{key("vertex",ends[0]),key("vertex",ends[1])});
            break;
        }
        case Ide::SymbolKind::Face: {
            binding.labels[ElementKey::Facet].insert(label,key("face",row.label));
            QVector<QString> vertices;
            if(simplex) for(int v:row.refs) vertices<<key("vertex",qAbs(v));
            else for(int v:Ide::faceLoop(ix,r).vertices) vertices<<key("vertex",v);
            binding.facetVertices.insert(key("face",row.label),vertices);
            break;
        }
        case Ide::SymbolKind::Body: binding.labels[ElementKey::Body].insert(label,key("body",row.label)); break;
        default: break;
        }
    }
    authorBinding=binding;
    renderAuthorBinding();
}

void Shell::refreshEditorHighlight()
{
    if(!editorPreview || !editorWorkspace) return;
    const auto &binding=authorBinding;
    const QString path=editorWorkspace->pathAt(editorWorkspace->currentIndex());
    const bool sameFile=!path.isEmpty() && (path==binding.documentId ||
        QFileInfo(path)==QFileInfo(binding.documentId));
    const bool matches=engine && !engine->finished && !engine->failed && !treeNamePending &&
        binding.state==AuthorBinding::State::Bound && binding.generation==engine->stateGeneration &&
        engine->stateValues.value("model_present").toBool() &&
        sameFile;
    SceneRenderer::HighlightIds ids;
    int primaryType=ElementKey::None;
    quint64 primaryId=0;
    if(matches) {
        const QString key=editorWorkspace->previewElementKey();
        ids=binding.memberships.value(key);
        const auto entries=binding.byAuthor.value(key);
        if(!entries.isEmpty()) {
            primaryType=entries.first().type;
            primaryId=entries.first().packedId;
        }
        for(const auto &entry:entries) {
            if(entry.type==ElementKey::Body)
                ids[ElementKey::Facet].unite(binding.bodyFacets.value(entry.packedId));
            else
                ids[entry.type].insert(entry.packedId);
        }
        if(binding.stringModel) {
            const auto facets=ids.value(ElementKey::Facet);
            for(const quint64 id:facets) ids[ElementKey::Edge].unite(binding.stringFacetEdges.value(id));
        }
    }
    editorPreview->setToolTip(binding.state==AuthorBinding::State::Invalid
        ? tr("Source highlights are unavailable. Reload the datafile to bind its elements again.")
        : tr("Source highlights follow the caret on the last loaded model."));
    editorPreview->setHighlight(primaryType,primaryId);
    editorPreview->setSourceOverlay(ids,matches && editorWorkspace->showPreviewVertexNumbers()
        ? binding.vertexLabels : QHash<quint64,QString>());
}

QString Shell::editorBindingDetail(const QString &key) const
{
    const auto &b=authorBinding;
    if(b.state!=AuthorBinding::State::Bound) {
        if(b.state==AuthorBinding::State::Invalid) return "binding invalid: "+b.reason;
        return b.state==AuthorBinding::State::None?QString():QStringLiteral("binding the applied model...");
    }
    const auto entries=b.byAuthor.value(key);
    if(entries.isEmpty()) return QString("no engine element (binding rev %1)").arg(b.revision);
    const QString word=elementTypeWord(entries.first().type);
    if(entries.size()==1)
        return QString("engine %1[%2] (binding rev %3)").arg(word).arg(entries.first().ordinal).arg(b.revision);
    return QString("made into %1 engine %2s (binding rev %3)").arg(entries.size()).arg(word).arg(b.revision);
}

// A picked ID carries the orientation bit (src/storage.h SIGNMASK); the
// binding holds the unoriented IDs.
QString Shell::editorKeyFor(int type,quint64 packedId) const
{
    const auto &b=authorBinding;
    if(b.state!=AuthorBinding::State::Bound) return {};
    const quint64 id=unorientedElementId(packedId);
    for(auto it=b.byAuthor.cbegin();it!=b.byAuthor.cend();++it)
        for(const auto &e:it.value()) if(e.type==type && unorientedElementId(e.packedId)==id) return it.key();
    return {};
}

// Task 33: a procedure of the Model tree opens at its definition in the
// Editor (formerly the Source dock's procedure list).
bool Shell::showProcedureInEditor(const QString &name)
{
    selectWorkspace(Workspace::Editor,WorkspaceReason::Selection);
    if(!editorWorkspace || loadedModelPath.isEmpty()) return false;
    int index=editorWorkspace->indexOfPath(loadedModelPath);
    if(index<0) {
        QString why;
        if(!editorWorkspace->openFile(loadedModelPath,&why)) { notify(why,8000); return false; }
        index=editorWorkspace->indexOfPath(loadedModelPath);
    }
    editorWorkspace->setCurrent(index);
    const QStringList lines=editorWorkspace->editorAt(index)->text().split(u'\n');
    const QRegularExpression definition("^\\s*"+QRegularExpression::escape(name)+"\\s*:=",
                                        QRegularExpression::CaseInsensitiveOption);
    for(int line=0;line<lines.size();++line)
        if(definition.match(lines[line]).hasMatch()) return editorWorkspace->jumpTo(loadedModelPath,line,0);
    return true;
}
