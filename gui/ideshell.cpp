// D-238: Shell's side of the Editor workspace (planning/ide/). The workspace
// is the second page of the centre stack and has its own ribbon tool bar;
// entering it hides the Explore docks the way Design does and restores them
// on leaving.
#include "shell.h"
#include "ide/editorworkspace.h"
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

void Shell::buildEditorWorkspace()
{
    if(editorWorkspace) return;
    editorWorkspace=new Ide::EditorWorkspace;
    editorWorkspace->statusMessage=[this](const QString &text) { statusBar()->showMessage(text,8000); };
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
        s.engineId=quint64(quintptr(engine));
        s.generation=engine->stateGeneration; s.revision=engine->stateRevision;
        s.loadedPath=loadedModelPath;
        s.breakpoints=engine->stateValues.value("breakpoints").toArray();   // Task 28
        s.prompt=engine->promptFor();
        s.parameters=engine->stateValues.value("parameters").toArray();   // Task 29
        s.bodies=engine->stateValues.value("bodies").toArray();
        return s;
    };
    editorWorkspace->applyPath=[this](const QString &path,QString *why) { return applyEditorFile(path,why); };
    editorWorkspace->runCommand=[this](const QString &text) { return dispatch(text,"editor"); };
    editorWorkspace->stopRun=[this] { requestStop(); };
    // Task 28: the Debug prompt replies are the registry's debug.* actions.
    editorWorkspace->runActionId=[this](const QString &id) { return runAction(id,{},"editor"); };
    editorWorkspace->actionUnavailable=[this](const QString &id) {
        const auto *spec=Actions::find(id);
        if(!spec || !engine) return QStringLiteral("no engine");
        const auto status=Actions::availability(*spec,engine->stateValues,engine->haveState);
        return status.usable()?QString():status.explanation;
    };
    // Task 29 (legend 13): a second, read-only view of the session's
    // snapshots. It has no submitCommand, so its camera never reaches the
    // engine; a click selects through the ordinary selection route and moves
    // the caret to the element's row through the binding.
    editorPreview=new Viewport;
    editorPreview->setObjectName("idePreviewView");
    // QA-021, QA-022: small enough that the Editor with a bottom dock fits
    // 576 px (1280x720 at 125%) and 512 px (1366x768 at 150%).
    editorPreview->setMinimumHeight(56);
    editorPreview->picked=[this](const Viewport::Pick &pick) {
        if(!pick.hit || !pick.id) return;
        const QString key=editorKeyFor(pick.type,pick.id);
        if(!key.isEmpty()) editorWorkspace->moveCaretToElement(loadedModelPath,key);
        selectElement(pick.type,pick.id,pick.transformIndex,"the Editor preview");
        editorPreview->setHighlight(pick.type,pick.id);
    };
    editorWorkspace->setPreviewWidget(editorPreview);
    geometryShown=0; renderGeometry();                // the snapshot already published
    editorWorkspace->caretElement=[this](const QString &key) {
        const auto entries=authorBinding.state==AuthorBinding::State::Bound?authorBinding.byAuthor.value(key):QVector<AuthorBindingEntry>();
        if(entries.isEmpty()) editorPreview->setHighlight(-1,0);
        else editorPreview->setHighlight(entries.first().type,entries.first().packedId);
    };
    editorWorkspace->sessionDetail=[this](const QString &key) { return editorBindingDetail(key); };
    editorWorkspace->selectInExplore=[this](const QString &key) {
        if(auto mode=findChild<QComboBox *>("workspaceMode")) mode->setCurrentIndex(0);
        else setEditorMode(false);
        QString message;
        selectAuthorElement(key,&message);
        statusBar()->showMessage(message,8000);
    };
    centreStack->addWidget(editorWorkspace);
    editorRibbonHost=new QToolBar("Editor ribbon",this);
    editorRibbonHost->setObjectName("editorRibbon");
    editorRibbonHost->setMovable(false); editorRibbonHost->setFloatable(false);
    editorRibbonHost->addWidget(editorWorkspace->ribbon());
    addToolBarBreak(Qt::TopToolBarArea);
    addToolBar(Qt::TopToolBarArea,editorRibbonHost);
    editorRibbonHost->hide();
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
        if(on) { dock->setProperty("beforeEditorVisible",dock->isVisible()); dock->hide(); }
        else if(dock->property("beforeEditorVisible").toBool()) dock->show();
    }
    if(auto bar=findChild<QToolBar *>("workflow")) {
        if(on) { bar->setProperty("beforeEditorVisible",bar->isVisible()); bar->hide(); }
        else if(bar->property("beforeEditorVisible").toBool()) bar->show();
    }
    // Task 27: the Console tab borrows the console dock's widget (one
    // transcript, one input) and gives it back on leaving.
    if(on) { if(QWidget *console=consoleDock->widget()) { consoleDock->setWidget(nullptr); editorWorkspace->setConsoleWidget(console); } }
    else if(QWidget *console=editorWorkspace->takeConsoleWidget()) consoleDock->setWidget(console);
    editorRibbonHost->setVisible(on);
    centreStack->setCurrentWidget(on?static_cast<QWidget *>(editorWorkspace):viewportCentre);
    if(!on) restoreState(property("beforeEditorLayout").toByteArray());
    if(on) editorWorkspace->sessionChanged();
    statusBar()->showMessage(on?"Editor workspace - edits change only the text; Apply loads it into the simulation":
                                "Explore / Evolve workspace - Editor documents stay open");
}

bool Shell::applyEditorFile(const QString &path,QString *why)
{
    auto refuse=[&](const QString &text) { if(why) *why=text; return false; };
    if(!engine) return refuse("there is no session engine");
    if(seedSweepRunning()) return refuse("a seed sweep is running");
    const QString absolute=QFileInfo(path).absoluteFilePath();
    const bool fresh=engine->failed || engine->finished;
    const quint64 before=fresh?0:engine->stateGeneration;
    if(fresh) {
        // Plan 5.8, no session engine: start one with the file, keeping the
        // launch options the last engine ran with.
        if(!relaunchRequested) return refuse("this window cannot start an engine");
        relaunchRequested(engine->options,absolute);
    } else if(!openModel(absolute,"Editor Apply")) return refuse("the engine is not at a prompt that takes a model");
    modelOrigin=ModelOrigin::Editor;
    beginEditorBinding(before,absolute);              // Task 29
    transcript->appendPlainText("[Editor Apply: loading "+QDir::toNativeSeparators(absolute)+"]");
    return true;
}

// Task 29 (plan section 6 item 8): authorBinding, rebased onto the Editor
// document. The keys are the applied file's datafile labels from its FeIndex
// ("face:2"), in place of the Author model's AuthorIds; the paging, the
// structure check and the refusals in authorbinding.cpp are unchanged.
void Shell::beginEditorBinding(quint64 fromGeneration,const QString &path)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) return;
    const QString text=Ide::DocumentState::fromBytes(file.readAll(),path).text();
    const Ide::FeIndex ix=Ide::FeIndex::build(text,path,false,0);
    AuthorBinding binding;
    binding.documentId=path;
    binding.fromGeneration=fromGeneration;
    binding.state=AuthorBinding::State::Pending;
    auto key=[](const char *word,int label) { return QString::fromLatin1(word)+u':'+QString::number(label); };
    const bool simplex=ix.shape.representation==u"simplex";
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
    bindingQueryInFlight=false;
    renderAuthorBinding();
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
    const quint64 sign=packedId>0xffffffffULL?(1ULL<<58):0x08000000ULL;
    const quint64 id=packedId&~sign;
    for(auto it=b.byAuthor.cbegin();it!=b.byAuthor.cend();++it)
        for(const auto &e:it.value()) if(e.type==type && (e.packedId&~sign)==id) return it.key();
    return {};
}

// Task 33: the workspace selector, formerly built with the Author dock.
// Workspace 1 is the Editor (D-238).
void Shell::buildWorkspaceSelector()
{
    auto mode=new QComboBox;
    mode->setObjectName("workspaceMode"); mode->addItems({"Explore / Evolve","Editor","Design"});
    findChild<QToolBar *>("workspace")->addWidget(mode);
    connect(mode,&QComboBox::currentIndexChanged,this,[this](int index) {
        if(index!=2) setDesignMode(false);
        if(index!=1) setEditorMode(false);
        if(index==1) setEditorMode(true);
        if(index==2) setDesignMode(true);
    });
    // Only a user's choice carries the open .fe across; programmatic switches
    // (templates, Detach, verification routes) keep their own documents.
    connect(mode,&QComboBox::activated,this,[this](int index) { followWorkspaceFile(index); });
}

// Task 33: a procedure of the Model tree opens at its definition in the
// Editor (formerly the Source dock's procedure list).
bool Shell::showProcedureInEditor(const QString &name)
{
    if(auto mode=findChild<QComboBox *>("workspaceMode")) mode->setCurrentIndex(1);
    else setEditorMode(true);
    if(!editorWorkspace || loadedModelPath.isEmpty()) return false;
    int index=editorWorkspace->indexOfPath(loadedModelPath);
    if(index<0) {
        QString why;
        if(!editorWorkspace->openFile(loadedModelPath,&why)) { statusBar()->showMessage(why,8000); return false; }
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
