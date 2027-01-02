#pragma once

#include "commandhistorykind.h"   // B1: the record layout is in commandhistory.h
#include "selection.h"
#include "viewport.h"
#include "fluid/fluiddesign.h"
#include "fluid/commanddialog.h"
#include "fluid/datafilescene.h"
#include "fluid/generator.h"
#include "fluid/results.h"
#include "fluid/lifecycle.h"
#include "fluid/sweep.h"
#include "handoff.h"
#include <QUndoStack>
#include <QDateTime>
#include <QLockFile>
#include <QSharedPointer>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QMainWindow>
#include <QMap>
#include <QPointer>
#include <QString>
#include <QTemporaryDir>
#include <future>
#include <functional>
#include <memory>
namespace Authoring { class EditorDocument; class DisposableValidation; struct FileResolution; }
namespace Fluid { class SeedSweepRunner; struct DesignPreparation; struct PreparedDesign; }
namespace Ide { class EditorWorkspace; struct PreviewModel; }
namespace Tutorial { class Player; }
namespace Learn { struct AdviceApp; class Index; class LearnWindow; class MakerDock; class RecordStage; }
namespace Help { class HelpFilter; }
namespace Settings { struct Spec; }
namespace Assist { class AgentOverlay; class ChatQueue; }
class QStackedWidget;
class ConsoleInput;
class PlaceFluidPanel;
class AiHelp;
class AutomationRuntime;
class SettingsStore;
struct ActionSpec;
struct ParamSpec;
class ActionForm;
class QAction;
class QDialog;
class QDockWidget;
class QFormLayout;
class QLabel;
class QGroupBox;
class QPushButton;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QMenu;
class QPlainTextEdit;
class QSpinBox;
class QScrollArea;
class QTabWidget;
class QComboBox;
class Viewport;
class ProgramRunner;
class Engine;
class QCloseEvent;
class SolverPlot;
class QTableWidget;
class QTemporaryDir;
class StartupDialog;
class RibbonBar;
class BrowserOverlay;
class SketchPalette;
class DatafilePanel;
class QThread;
class QTimer;
class QToolBar;
class QMenuBar;

class Shell : public QMainWindow
{
    friend class ShellWorkspace;
    friend class WorkspaceChrome;   // reads awaitingModel() for the start layout
    friend class StlExportController;   // lets a queued selection read go between two pages
public:
    Shell();
    ~Shell() override;
    // D-244: the three workspaces and the one entry point that changes them.
    // A switch changes which tools and documents are shown; it sends no
    // model command and opens, imports or loads no file.
    enum class Workspace { Evolve=0, Editor=1, Design=2 };
    enum class WorkspaceReason { User, FileOpen, Selection, Startup, Programmatic };
    // D-244 stage 5: Apply and open Evolve. One request at a time; each
    // asynchronous completion is resolved against its identity (handoff.h),
    // so a failed, cancelled, superseded or stale one never shows Evolve.
    Handoff::Tracker handoff;
    int navigationEpoch=0;              // counts the user's own workspace choices
    QString handoffMessage;             // the last request's result
    bool applyAndOpenEvolve(const QString &origin,QString *why=nullptr);   // "Design" or "Editor"
    bool cancelHandoff(const QString &reason);
    Handoff::EngineFacts handoffFacts() const;
    void observeHandoff();
    void resolveHandoff(Handoff::Outcome);
    // The Design document against the live model: "Applied", "Changed since
    // apply" or "Not applied".
    QString designApplyState() const;
    bool selectWorkspace(Workspace, WorkspaceReason=WorkspaceReason::Programmatic);
    Workspace workspace() const;
    WorkspaceReason lastWorkspaceReason=WorkspaceReason::Startup;
    // The native menu bar sits in a fixed header with the workspace bar
    // (setMenuWidget); this hides QMainWindow::menuBar(), which would replace
    // a header that is not itself a QMenuBar.
    QMenuBar *menuBar() const;
    class WorkspaceBar *workspaceBar=nullptr;
    class EnergyTrace *energyTrace=nullptr;
    void refreshWorkspaceBar();
    // D-244: the Evolve panel rail and drawer, the Design document strip and
    // the Apply-and-open-Evolve handoff (workspacechrome.h).
    class WorkspaceChrome *workspaceChrome=nullptr;
    // Guided tutorials (planning/gui/tutorial-preview/tutorial-system-plan.md):
    // Help > Tutorials opens a lesson in the Tutorial dock. The player only
    // observes; every step is completed through the ordinary controls.
    Tutorial::Player *tutorial=nullptr;
    void buildTutorials(class QMenu *help);
    void buildLearn(class QMenu *help);        // D-297 Task 12 (learn/learnshell.cpp)
    class QToolButton *createLearnButton();
    bool openTutorial(const QString &path,QString *why=nullptr);
    // Milestone 5: Validate and preview, and the author catalog.
    bool openTutorialForAuthor(const QString &path,QString *why=nullptr);
    void showTutorialCatalog();
    class QDialog *tutorialCatalog=nullptr;
    // Milestone 4: where the Design view shows a visible point of a named
    // feature (window coordinates), for a tutorial pin; null when it cannot.
    QRect tutorialFeatureRect(const QString &feature);
    QString tutorialRegionAt(const QString &target, const QPoint &windowPos);   // D-251: hotspot regions
    void resetLayout();
    void attachEngine(Engine *);
    // Architecture E1: the one replacement path. Starts a new engine with the
    // given launch options and model, attaches it, and retires the old one.
    Engine *replaceEngine(const QStringList &options,const QString &model,
                          const QString &executable,const QString &directory);
    // Monotonic local identity of the attached engine. Deferred work captures
    // it and does nothing once another engine has been attached, even when
    // the new process publishes the same generation and revision numbers.
    quint64 engineSession=0;
    bool currentEngineSession(quint64 session) const { return session==engineSession && engine; }
    // A bounded record of lifecycle events in delivery order, each tagged with
    // the engine session it came from (verification evidence).
    QStringList lifecycleTrace;
    void traceLifecycle(const QString &event);
    // Rebuilds the inspector from the engine's last published snapshot. Engine
    // values are shown exactly as published; unapplied edits stay marked
    // pending so a display value is never mistaken for an applied one.
    void renderState();
    // Decodes the engine's last committed geometry snapshot into the viewport.
    // Snapshots are consumed exactly as published; nothing is re-derived here.
    void renderGeometry();
    void requestDetail(); // D-301: real facets where a simplified mesh is viewed
    Engine *engine=nullptr;
    std::unique_ptr<AutomationRuntime> automation;
    void configureAutomation();
    void showAutomationPreferences();
    // Attached workspace observers; Engine callbacks remain owned by Shell.
    std::function<void(const QString &)> agentPrinted;
    std::function<void(const QString &)> agentCommandFinished;
    std::function<void()> agentStateChanged;
    // D-234 numerical replies of whichever engine is attached now.
    std::function<void(QJsonObject,QString)> agentNumericalState;
    // Called once when the engine is replaced, so an attached workspace can
    // settle a command or query the old engine will never answer.
    std::function<void()> agentEngineReplaced;
    bool agentQueryInFlight=false;
    // SE-FIT E1 (D-EXP-2): the STL export reader (gui/export/stlexportpanel.cpp)
    // hears every published boundary and holds the element-read slot while paging.
    std::function<void()> exportStateChanged;
    bool exportQueryInFlight=false;
    bool agentDraining=false;
    std::shared_ptr<bool> agentCommandActive;
    // The shell asks the engine for a display once a model exists (D-030).
    // The phase-08 geometry acceptance run turns this off so it keeps testing
    // the engine's own property: that it publishes nothing until a display is
    // requested. Nothing else clears it.
    bool autoDisplay=true;
    std::function<void()> restartRequested;

    // MD-7: Design document and its history are entirely GUI-local.
    Fluid::FluidDesign design=Fluid::FluidDesign::empty();
    QUndoStack designUndo;
    QDockWidget *designDock=nullptr, *propertiesDock=nullptr;
    BrowserOverlay *browser = nullptr;
    QWidget *viewportCentre = nullptr;
    QWidget *evolveStartPanel = nullptr;
    QDockWidget *designFluidDock = nullptr;
    QDockWidget *designMeshDock = nullptr;
    QDockWidget *designStudyDock = nullptr;
    QDockWidget *designResultsDock = nullptr;
    QDockWidget *designResearchDock = nullptr;
    // Task 27: the Datafile dock shows the whole .fe file; generated blocks are locked.
    QDockWidget *designDatafileDock = nullptr;
    DatafilePanel *datafilePanel = nullptr;
    QTimer *datafileRegenerate = nullptr;
    QTimer *detailTimer = nullptr;
    QMatrix4x4 detailView;         // the view last asked for, with its picture's
    quint64 detailGeneration=0,detailSource=0; // model and size, so one view asks once
    // FIX-508: the generator and the datafile drawing run in the background.
    mutable std::shared_ptr<Fluid::DesignPreparation> designPreparation;
    int designWaitMs = 15;                                      // a small design shows at once; verification routes wait longer
    Fluid::DesignPreparation &preparation() const;
    std::shared_ptr<const Fluid::PreparedDesign> preparedDesign() const;
    std::shared_ptr<const Fluid::PreparedDesign> waitForDesign() const;
    void designPrepared();
    void showPreparing();                                       // the busy text in the status line, on or off
    void adoptStudy(const Fluid::PreparedDesign &);
    void refreshMeshPreview();
    QByteArray datafileShownHash;
    void buildDatafileDock();
    bool showDatafileDock();
    void scheduleDatafileRegeneration();
    void regenerateDatafile(bool now = false);                  // now: shows the text before it returns
    void showGeneratedDatafile(const QByteArray &fileText, const QByteArray &hash, const QStringList &problems);
    void editDatafileUserText(const QByteArray &userText);
    void compareDatafile();
    // Task 28: the datafile text drawn in the Design viewport, with two-way selection.
    bool designDatafileGeometry = true;
    QString datafileOwnerShown;
    QByteArray datafileSceneKey;
    Fluid::DatafileScene datafileDrawn;
    struct DatafileBase {
        int triangles = 0;
        int lines = 0;
        int pinned = 0;
        int picks = 0;
        double low[3] = {0, 0, 0};
        double high[3] = {0, 0, 0};
    };
    DatafileBase datafileBase;
    QVector<QString> datafilePickOwners;
    bool refreshDatafileScene();
    void datafileGenerated();                                   // the shared cache just gained the current design
    QStringList datafileTreeSignature() const;
    QStringList datafileTreeShown;
    mutable Fluid::GeneratedCache generatedCache;               // one generator run per design hash
    void appendDatafileScene(Fluid::DesignScene &scene);
    void updateDatafileScene();
    void showDatafileOwner(const QString &owner, bool moveEditor);
    void unlinkDesign();
    void stepDesignUndo(bool redo);
    void showDesignUndone();   // the Datafile dock follows an undo or redo at once
    // D-297 Task 22: the design at a position of designUndo; nothing when its command does not tell.
    std::optional<QByteArray> designBytesAt(int index) const;
    quint64 designDocument = 0;     // counts the documents replaceDesignDocument put here
    int designMergeStop = -1;       // an edit made at this position never joins the command before it
    QScrollArea *propertiesScroll = nullptr;
    QWidget *propertiesRail = nullptr;
    bool propertiesCollapsed = false;
    RibbonBar *ribbon = nullptr;
    QToolBar *ribbonHost = nullptr;
    QSpinBox *designRunCount = nullptr;
    bool designMode=false;
    // D-238 Editor workspace (planning/ide/): replaces Author as workspace 1.
    Ide::EditorWorkspace *editorWorkspace=nullptr;
    QStackedWidget *centreStack=nullptr;
    QToolBar *editorRibbonHost=nullptr;
    bool editorMode=false;
    void buildEditorWorkspace();
    void setEditorMode(bool on);
    void buildWorkspaceSelector();      // Task 33, D-244: the fixed Evolve / Editor / Design bar
    bool showProcedureInEditor(const QString &name);   // Task 33: the Model tree's "Open source"
    Fluid::Id designSelection;
    QSet<Fluid::Id> designHidden;
    QString designPath;
    // F1 (FIX-081): the file Design last read or wrote and the SHA-256 hex of
    // those bytes; empty when unknown. Save onto that file compares the disk.
    QString designDiskPath,designDiskSha256;
    void buildDesignWorkspace();
    void startUntitledDesign(WorkspaceReason reason=WorkspaceReason::Programmatic);
    QString designDisplayName() const;
    QByteArray designFileBytes(QStringList *problems) const;
    void setDesignMode(bool on);
    void layoutDesignOverlays();
    void syncDesignTask(QDockWidget *);
    bool runRibbonAction(const QString &id);
    bool showDesignPanel(const QString &name);
    void refreshEngineChip();
    void applyDesignEdit(const Fluid::FluidDesign &, const QString &, int mergeId=-1);
    void renderDesign();
    // Task 44: a command dialog draws its proposed design without touching
    // `design`, its Undo or its clean state; endDesignPreview draws `design` again.
    void previewDesign(const Fluid::FluidDesign &after);
    void endDesignPreview();
    bool designPreviewing = false;
    // Task 45: the active command dialog, and the faces (index -1: a whole feature) it highlights.
    QPointer<CommandDialog> commandDialog;
    QPointer<PlaceFluidPanel> placeFluidPanel;
    bool showPlaceFluid();
    // Task 46: the local Design section plane (view only; not in the document).
    class SectionPanel *designSectionPanel = nullptr;
    void toggleDesignSection();
    QVector<Fluid::PickedFace> designHighlights;
    bool openCommandDialog(const QString &actionId);
    // Task 47: the History bar, and opening a feature's command in edit mode.
    class HistoryBar *historyBar = nullptr;
    class StartCard *designStartCard = nullptr;
    bool openCommandEdit(const Fluid::Id &feature);
    void showCommandDialog(Fluid::CommandKind, const Fluid::CommandContext &);
    int historyReserve() const;     // pixels the bottom of viewportCentre gives the History bar
    bool fillTankFromPanel();
    Fluid::DesignScene designViewScene(const Fluid::FluidDesign &shown, QStringList *errors);
    Fluid::DesignPick designMovingFace;
    Fluid::FluidDesign designDragBefore;
    QPointer<CommandDialog> designDragDialog;
    bool designDragInDialog = false;
    void pickDesignFace(const Fluid::DesignPick &);
    QDockWidget *designPanelDock(const QString &title, const QString &objectName);
    void renderDesignPanels();
    // U1: rebuild the panels for a reason other than a design edit (engine
    // state, results, sweep output, validation status, dock exposure). A value
    // the user is still typing survives when its accepted value and the
    // document are unchanged. renderDesignPanels() alone shows the design.
    void refreshDesignPanels();
    bool designPanelsKeepDrafts = false;
    void buildFluidSetupForm(QFormLayout *form);
    void buildMeshForm(QFormLayout *form);
    void buildStudyForm(QFormLayout *form);
    using DesignTextField = std::function<void(const QString &, const QString &, const QString &,
                                               std::function<void(Fluid::FluidDesign &, const QString &)>, bool, bool)>;
    static QStringList constraintDimKeys();
    void addRoleProperties(QFormLayout *form, const Fluid::Feature &feature, const DesignTextField &text);
    void addGasStartingShape(QFormLayout *form, const Fluid::Feature &gas);
    void addTubeWallProperties(QFormLayout *form, const Fluid::Feature &feature);
    void addFluidShapeProperties(QFormLayout *form, const Fluid::Feature &feature);
    int designFieldId(const QString &id, const QString &field);
    void setPropertiesCollapsed(bool collapsed);
    void applyPropertiesCollapsed(bool collapsed);
    void settleDesignPage();          // D-316: last layout before the page is shown
    QRect designFittedTo;             // view size and card insets of the last fit
    // Another document in the Design view: the page turns into it and the
    // model is drawn in.
    void presentDesignDocument(const std::function<void()> &swap,bool drawIn=true);
    Fluid::Id sketchEditing;
    Fluid::Id designSelectionBeforeSketch;
    std::unique_ptr<Fluid::SketchController> sketchController;
    SketchPalette *sketchPalette = nullptr;
    bool sketchCommitting = false;
    int sketchProfileIndex = 0;
    bool newSketch(Fluid::SketchPlane plane, const QString &offset, const Fluid::Id &planeRef = Fluid::Id());
    void fillConstructionPlaneChoices(QWidget *chooser, QLineEdit *offset);
    void editSketch(const Fluid::Id &);
    void finishSketch();
    bool runSketchAction(const QString &);
    bool projectDesignFace(const Fluid::DesignPick &);
    bool runDesignAction(const QString &);
    bool saveDesign(const QString &,QString *why);
    bool reviewDesignSave(const QString &path);   // the pre-save review of Generate problems; false cancels
    bool openDesign(const QString &,QString *why,bool discard=false);
    bool openDesignFile(const QString &,QString *why);
    bool newDesignFromTemplate(const QString &resource,QString *why);
    bool designMeshPreview=false;
    std::optional<Fluid::GeneratedStudy> generatedStudy;
    QString generatedDesignHash,loadedDesignPath,loadedDesignHash,studyStatus;
    quint64 loadedDesignGeneration=0,ghostCandidateGeneration=0;
    // What the loaded file says about its design, read once per model
    // generation: the embedded design's hash, or the generated header line.
    quint64 ghostCheckedGeneration=0;
    QString ghostFileDesignHash,ghostFileHeader;
    // The ghost needs a generated study, which can take seconds. It waits for
    // an idle engine: a GUI thread that stops reading for 2 s while the engine
    // streams a load ends the engine (protocol write deadline, exit 3).
    bool ghostGeneratePending=false;
    bool ghostStudyPending=false;                               // designPrepared() draws the ghost
    QString ghostCandidatePath;
    QPointer<Authoring::DisposableValidation> studyValidation;
    bool generateDesignStudy();
    // handoffId: the Apply and open Evolve request this Apply serves (0: the
    // Study Apply). False when nothing was started; studyStatus says why.
    bool previewDesignStudy(bool apply=false,quint64 handoffId=0);
    QString designApplyBlocker() const;
    bool solveDesignStudy();
    bool detachDesignStudy();
    void refreshDesignGhosts();
    Fluid::LifecycleFacts designFacts() const;
    void refreshDesignStatus();
    QWidget *buildFluidResults();
    void showSweepDialog();
    bool canRunSweep() const;
    bool runFluidSweep();
    bool seedSweepRunning() const;
    void cancelSeedSweep();
    QPointer<Fluid::SeedSweepRunner> seedSweepRunner;
    QWidget *buildSweepPanel();
    void receiveSweepOutput(const QString &);
    void finishFluidSweep(const QString &);
    bool exportFluidSweep(const QString &);
    QVector<Fluid::SweepRow> fluidSweepRows;
    QString fluidSweepBuffer,fluidSweepToken,fluidSweepStatus,fluidSweepSession,fluidSweepHash;
    quint64 fluidSweepGeneration=0;
    bool fluidSweepActive=false,fluidSweepStarted=false;
    int fluidSweepColumn=0,fluidResultsTab=0;
    bool updateFluidReport();
    bool runFluidResultsAction(const QString &,const QString &offset={});
    bool submitFluidResults(const QString &command,const QString &operation);
    bool exportFluidResults(const QString &);
    void finishFluidResults(const QString &);
    void chainInterfaceRead(const QString &body,const QString &session,quint64 generation,const QString &hash,int triesLeft);
    void retireFluidResults();
    // FIX-083: decide, once the command that moved the revision has settled,
    // whether an explicit report still describes the model.
    void settleFluidResults(const QList<int> &rows);
    // Empty when the operation ("report", "stability", "virtual_work") can be
    // sent now; otherwise the reason it cannot (N1 step 4).
    QString fluidResultsUnavailable(const QString &operation) const;
    bool fluidReportReady() const;   // Update report, stability and virtual work can be sent now
    void refreshFluidResultsButtons();
    std::optional<Fluid::PhysicalResults> fluidResults;
    std::optional<Fluid::ReportSource> fluidResultsSource;
    struct HistoricalReport { Fluid::PhysicalResults results; Fluid::ReportSource source; };
    std::optional<HistoricalReport> fluidHistoricalReport;
    std::optional<Fluid::PhysicalResults> fluidResultsBase;
    std::optional<Fluid::ReportSource> fluidResultsBaseSource;
    QString fluidResultsInterfaceBody;
    QString fluidResultsStatus,fluidResultsPending,fluidResultsOperation;
    QTemporaryDir fluidResultsDirectory;
    quint64 fluidResultsGeneration=0,fluidResultsRevision=0;
    QJsonObject fluidResultsSignature;   // resultsSignature (resultspanel.cpp) when the report was read
    QString fluidResultsSession;
    // N1 step 1 (FIX-083): what a pending Results request was sent against.
    // finishFluidResults reads the reply only while engine and design still
    // match it, and converts with the study and units captured here.
    struct FluidResultsRequest {
        QString path, operation, session, designHash, generatedHash, designId, designName;
        quint64 generation = 0, revision = 0;
        Fluid::Units units;
        Fluid::GeneratedStudy study;
    };
    std::optional<FluidResultsRequest> fluidResultsRequest;
    // Empty when the pending request still describes the engine and design.
    QString fluidResultsRequestMismatch() const;
    bool applyValidatedSource(const QString &path,const QByteArray &source,QString *why=nullptr);
    // D-238 Task 30: whole-program Runs without the Program dock (Design Solve).
    std::unique_ptr<ProgramRunner> programRunner;
    // ---- V13: author/run integration --------------------------------------
    // Asked before a document with unsaved changes would be replaced; true
    // discards them.  Unset, a dialog asks.  Nothing is replaced silently.
    std::function<bool(const QString &what)> confirmDiscard;
    // F1 (FIX-081): asked before Apply replaces a file it did not write, and
    // before Design Save replaces its file after another program changed it.
    // Unset, a dialog asks; true replaces.
    std::function<bool(const QString &question)> confirmReplaceFile;
    bool askDiscard(const QString &what);
    // 21e: where the engine (its working directory and EVOLVERPATH, or this
    // process's without an engine) would open a load_library or
    // parameter_file name, or why it would not find it.
    Authoring::FileResolution engineFileResolution(const QString &spelling,const QString &kind) const;
    // 21e: whether this engine reports it can load dynamic libraries; empty
    // when it can, else why a load_library model would be refused.
    QString dynamicLibraryRefusal() const;
    // ---- 21b: runtime binding of author elements to engine elements -------
    // After Apply, the ephemeral map (document, AuthorId) -> (generation,
    // type, packed engine ID) of the gui/authoring/README.md contract.  It is
    // read from the engine's own element pages: an element's `original` is
    // its datafile label, so the author element with that label is the one
    // the engine made from it.  A reload (new generation) or a topology
    // change (element counts or mesh operation counters moved) invalidates
    // the whole map, and the dock says so; refinement-made elements are never
    // bound.  One author element can name several engine elements: the load
    // splits a facet of more than three edges into triangles around a new
    // centre vertex, and every triangle keeps the facet's `original`.
    struct AuthorBindingEntry {
        int type=ElementKey::None;
        quint64 packedId=0;
        quint64 ordinal=0;
        QString fingerprint;
    };
    struct AuthorBinding {
        enum class State { None, Pending, Paging, Bound, Invalid } state=State::None;
        QString documentId;
        quint64 fromGeneration=0;   // the generation before the Apply load
        quint64 generation=0;       // the generation the map names
        quint64 revision=0;         // the revision it was completed at
        quint64 topologyRevision=0; // last boundary checked for topology changes
        QJsonObject counts,meshCounts;
        QHash<QString,QVector<AuthorBindingEntry>> byAuthor;   // in engine ordinal order
        QHash<int,QHash<QString,QString>> labels;   // type -> datafile label -> AuthorId
        QHash<QString,QVector<QString>> facetVertices; // author facet -> its author vertices
        QHash<QString,QPair<QString,QString>> edgeEnds; // author edge -> tail, head
        QHash<quint64,QSet<quint64>> bodyFacets, stringFacetEdges;
        bool stringModel=false;
        QHash<quint64,QString> vertexLabels;
        QHash<QString,QHash<int,QSet<quint64>>> memberships;
        QHash<QString,QVector<quint64>> engineCorners;  // author facet -> its engine facets' corner vertex IDs
        QHash<QString,QVector<QPair<quint64,quint64>>> engineEnds; // author edge -> engine tail, head
        int pagingType=ElementKey::Vertex;
        quint64 pagingOffset=0;
        int refusals=0;
        int facetsChecked=0,facetsAgree=0,edgesChecked=0,edgesAgree=0;
        QString reason;
    } authorBinding;
    bool selectionFromBinding=false;
    void updateAuthorBinding();
    void consumeAuthorBindingPage(const QJsonObject &page);
    void finishAuthorBinding();
    void invalidateAuthorBinding(const QString &why);
    // Select the first engine element bound to one author element; `message`
    // names every engine element made from it, or why there is none.
    bool selectAuthorElement(const QString &authorId,QString *message);
    QString authorBindingText() const;
    void renderAuthorBinding();
    // Where the model the simulation holds came from, recorded when it was
    // loaded: a datafile, the Author document's Apply, or a snapshot (a
    // dump or a restored checkpoint: an evolved surface, not a generator).
    // 21aa: Program is a model a program Run loaded (a load block) whose
    // file the shell could not resolve; a resolved one is a Datafile.
    // D-238 Task 27: Editor is a datafile the Editor workspace applied.
    enum class ModelOrigin { None, Datafile, Author, Snapshot, Program, Editor };
    ModelOrigin modelOrigin=ModelOrigin::None;
    // The historyRecords index of the command that loaded it (-1: loaded
    // at launch) and the exact bytes that were loaded.
    int modelLoadRecord=-1;
    QByteArray modelLoadBytes;
    // D-244 stage 5: their SHA-256, and the design they were generated from
    // (an embedded design block or a generated file's marker line), if any.
    QByteArray modelLoadSha;
    QString liveDesignId,liveDesignHash;
    bool liveDesignEmbedded=false;
    QString modelOriginText() const;
    QString modelLoadDescription;   // 21aa: the load block of a Program origin
    void noteModelLoaded(const QString &path,int record,bool share=false);
    void observeDatafileLoad();
    void syncEditorDatafile();
    void syncDesignDatafile();
    void refreshEditorHighlight();
    bool shareDatafileLoad=false, editorDatafilePending=false, designDatafilePending=false;
    QString sharedDatafile;
    QByteArray sharedDesignDiscard;
    quint64 sharedDatafileGeneration=0;
    void noteLiveDesign();          // modelLoadSha, liveDesignId and liveDesignHash from modelLoadBytes
    // The toolbar's Stop, shared by the Program dock.
    void requestStop();
    QString lastCheckpointManifest;
protected:
    void closeEvent(QCloseEvent *) override;
    bool eventFilter(QObject *,QEvent *) override;
public:
    QDockWidget *modelDock, *inspectorDock, *consoleDock;
    QLineEdit *input;
    QPlainTextEdit *transcript;
    // D-221 console aids (console/shellconsole.cpp): ghost completion,
    // history, the lexical check, detailed help and optional AI help.
    ConsoleInput *consoleInput=nullptr;
    QLabel *consoleHint=nullptr;
    AiHelp *aiHelp=nullptr;
    QString consolePendingNote;     // local help text printed when the command finishes
    void setupConsoleAssist();
    void showConsoleRunResult(const QString &command,int group,const QString &outcome,const QString &boundary);
    void submitConsoleLine();
    void consoleCommandFinished();
    void refreshConsoleVocabulary();
    void askConsoleAi(const QString &question);
    void showConsoleTips();
    void editAiKey();
    void clearConsoleHistory();    // D-275 Task 15: the console/history row
    QString consoleTopicNote(const QString &topic) const;
    QString describeConsoleWord(const QString &word) const;
    Viewport *viewport;
    // D-275 Task 9: the one reader and writer of registry settings, and the
    // side effects of each key when it changes (theme, digits, motion).
    SettingsStore *settingsStore=nullptr;
    // D-275 Task 14: created on first use, hidden (not deleted) on close.
    class SettingsWindow *settingsWindow=nullptr;
    void showSettingsWindow(const QString &category=QString());
    // D-275 Task 30: evolver-settings:<key> or :@<category> opens the window
    // at that row. True when the link used that scheme (handled or refused).
    bool openSettingsLink(const QString &url);
    // D-297 Task 12: Learn, created on first use and hidden on close. `page` is
    // a Learn::Page id and `id` a lesson or help catalog id; with neither, the
    // last page. openLearnLink is true when the link used evolver-learn:.
    Learn::LearnWindow *learnWindow=nullptr;
    void showLearn(const QString &page={},const QString &id={});
    // D-297 Task 39: the tutorial maker, made on first use and hidden.
    Learn::MakerDock *makerDock=nullptr;
    Learn::RecordStage *recordStage=nullptr;   // D-297 Task 47: Record, made with the maker
    QString makerCommand;   // the author's command that runs now
    void makerCommandFinished(const QString &outcome);
    Learn::MakerDock *maker();
    Learn::AdviceApp adviceApp();   // the controls and values a tutorial's check can ask for
    void keepMakerColumn();   // a workspace puts its own panels below it
    bool openLearnLink(const QString &url);
    // D-297 Task 24: opens in Learn the details of the guide for this notice;
    // empty when no guide fits. `source` is an `offer_on` source.
    std::function<void()> fixGuide(const QString &source,const QString &text);
    // A notice with the guide for an engine warning, once for each command.
    void offerWarningGuide(const QString &code,const QString &text);
    const Learn::Index *fixGuides=nullptr;   // a check's own guides; the bundled ones when null
    // D-275 Task 29: restartPendingChip counts Engine startup changes that wait for a restart.
    void refreshRestartPending();
    // D-275 Task 23: the page popover of a dock's gear (DockTitle::settingsOpener).
    void showPageSettings(QWidget *anchor,const QString &page);
    void addPageSettingsButtons();
    // D-275 Task 24 (gui/contextmenus.cpp): Show in Settings and Reset to
    // default on a bound control, and the reverse from a row's "Also on" link.
    QString settingKeyOf(QWidget *widget) const;
    void addSettingMenuItems(QMenu *menu,const QString &key);
    void showSettingInWindow(const QString &key);
    QWidget *revealSettingOnPage(const QString &key,const QString &page);
    QWidget *openMenuChain(const QList<QAction *> &chain,const QString &key,const QPoint &rootAt);
    QPointer<QWidget> pageSettings;
    QString settingsEngineNote(const Settings::Spec &spec) const;
    QString settingsEngineLabel() const;
    void applySetting(const QString &key);
    void applySettingValue(const QString &key,const QVariant &value,bool preview);

    // ---- phase 10: first complete workflow -------------------------------
    // Every model-changing control submits through this one dispatcher, so a
    // button press and a typed line reach the engine by the same route and
    // History records the actual Evolver command that was sent (plan rule 1).
    struct Receipt {
        quint64 session=0,request=0;
        int row=-1,group=-1;
    };
    using Terminal=std::function<void(Receipt,const CommandHistory::Record &)>;
    bool dispatch(const struct LimitSearchJob &);
    bool dispatch(const struct LimitFamilyJob &);
    bool dispatch(const struct CaseQueueJob &);
    bool dispatch(const QString &command, const QString &origin,
                  Receipt *receipt=nullptr,Terminal terminal={});
    struct PromptTarget {
        quint64 session,execution,id;
        QString context;
    };
    PromptTarget currentPrompt() const;
    bool dispatchAnswer(const QString &,const QString &,const PromptTarget &,
                        Receipt *receipt=nullptr,Terminal terminal={});
    // D-252 S8: every transient message. The status bar keeps the text (its
    // currentMessage() is unchanged), and a notice card, Announce::say and
    // the notice history carry it too; Status is the status line only.
    void notify(const QString &text,int timeout=0,int kind=0,const QString &action=QString(),std::function<void()> run=nullptr);
    void statusLine(const QString &text,int timeout=0);
    void buildFeedback();
    void refreshFeedback();
    class NoticeHost *notices=nullptr;
    class BusyLine *busyLine=nullptr;
    // D-259: the run pill for any command still running after 600 ms,
    // outside lessons (shellfeedback.cpp). Hidden while a lesson shows its own.
    class RunPillHost *runPill=nullptr;
    void refreshRunPill();
    class QFrame *runPillWidget() const;
    class ErrorBanner *errorBanner=nullptr;
    class ConsoleJump *consoleJump=nullptr;
    class SkeletonRows *inspectorSkeleton=nullptr;
    QString lastErrorDiagnostic;
    QSet<QString> offeredWarnings;   // codes whose guide this command has offered (FIX-487)
    // Loads a model, honouring the two places the engine accepts one: the
    // startup file-name prompt and an ordinary `load` at READY_MAIN.
    bool openModel(const QString &path,const QString &origin=QStringLiteral("Open"),bool share=false);
    bool openSharedDatafile(const QString &path,const QString &origin,QString *why=nullptr);
    // D-238 Task 27: the Editor's Apply. The same load as Open (or a fresh
    // engine when the session one has ended), recorded as an Editor origin.
    bool applyEditorFile(const QString &path,QString *why);
    // D-238 Task 29: the Editor binding reuses authorBinding, keyed by the
    // applied file's datafile labels ("face:2") from its FeIndex, and the
    // Editor's preview draws that text's own un-evolved model (D-312).
    void beginEditorBinding(quint64 fromGeneration,const QString &path);
    QString editorBindingDetail(const QString &key) const;
    Viewport *editorPreview=nullptr;
    void pickInEditorPreview(int type,quint64 packedId);
    void openEditorPreviewMenu(const QPoint &pixel,const QPoint &global);
    std::shared_ptr<const Ide::PreviewModel> editorModelShown;
    quint64 editorModelSerial=0;
    QHash<quint64,Camera> editorCameras;          // each document's preview view
    QPair<int,quint64> editorPicked{-1,0};        // the element the last preview click chose
    // Runtime `dump` of the live surface. Source save and workspace save are
    // deliberately separate ideas (plan rule 8).
    bool saveSnapshot(const QString &path);
    // Busy and input-needed come from the engine's own condition; controls are
    // held rather than allowed to become an accidental answer to a prompt.
    // D-260: updateWorkflow runs the ordered transitions (Stop, prompts,
    // workspace, recovery, checkpoints, autosave, program runs) on every
    // engine notification, then presents the workflow controls only when
    // their inputs changed. Pending deadlines schedule their own wakeup.
    void updateWorkflow();
    void orderMenuBar();   // critique F8: File Edit View ... Window Help
    void presentWorkflow();
    void scheduleWorkflowWake();
    void syncDockTabs();
    void queueDockTabs();
    void watchDockTabs(QDockWidget *dock);
    QString workflowInputs() const;
    QString filesInputs() const;
    QString checkpointInputs() const;
    QTimer *workflowWake=nullptr;
    QString workflowPresented,filesPresented,checkpointsPresented;
    bool filesStale=true,dockTabsQueued=false;
    // Largest |volume - target| over bodies with a fixed volume, as a decimal
    // string plus its source; empty when the model constrains no volume.
    QString residualText() const;
    // ---- phase 11: the shared action registry ----------------------------
    // Menus, the toolbar controls, the action search and the generated forms
    // all reach the engine here: one parameter schema, one capability rule,
    // one command preview, and then `dispatch`, the single dispatcher.
    bool runAction(const ActionSpec &,const QMap<QString,QString> &values,
                   const QString &origin,bool useLetterDefinition=false);
    bool carryOutAction(const ActionSpec &,const QMap<QString,QString> &values,
                        const QString &origin,bool useLetterDefinition);   // for runAction only
    bool runAction(const QString &id,const QMap<QString,QString> &values,
                   const QString &origin);
    ActionForm *openActionForm(const QString &id);
    void openActionSearch();
    void openActionSearchFor(const QString &text);   // D-275 Task 16: prefilled from the Settings window
    // The engine's last published values, and whether anything was published:
    // capability filtering is a property of what the engine actually said.
    QJsonObject publishedValues() const;
    bool haveEngineState() const;
    // Enables every registry-backed menu item and names, in its tooltip, the
    // command it would send or the reason it cannot.
    void refreshActionAvailability();

    // ---- phase 12: selection and inspector -------------------------------
    // The selection key is the engine's typed, oriented packed element ID
    // inside one model generation, stamped with the revision it was last
    // confirmed at (D-011, D-042). Every property shown comes from an
    // on-demand engine query, and every edit goes out through `dispatch`.
    // 21an: `entry` is the element's published properties at capture time.
    struct MeshOperand { ElementKey key; QString session; QJsonObject entry; };
    QMap<QString,MeshOperand> meshOperands;
    // 21ap1: explicit interpreter read-backs, never automatic snapshot work.
    QTemporaryDir vertexInspectionDirectory;
    QMap<QString,QString> vertexInspectionPaths;
    QString vertexInspectionPendingPath,vertexInspectionPendingAttribute;
    ElementKey vertexInspectionPendingKey,vertexInspectionResultKey;
    QString vertexInspectionResultAttribute,vertexInspectionResult;
    QString vertexInspectionSession;
    ActionForm *openVertexInspection(const QString &);
    void finishVertexInspection(const QString &);
    QString captureMeshOperand(const ParamSpec &,QString *value);
    QString meshOperandProblem(const ActionSpec &,const QMap<QString,QString> &) const;
    // 21am2: element creation checks that need the published model.
    QString elementCreationProblem(const ActionSpec &,const QMap<QString,QString> &) const;
    // 21an: orientation, wrap and flag checks that need the published model,
    // and the captured element's current published value in words.
    QString elementFlagProblem(const ActionSpec &,const QMap<QString,QString> &) const;
    QString operandCurrentValue(const ActionSpec &,const QMap<QString,QString> &) const;
    // 21ao: quantity tool names checked against the published quantities.
    QString quantityToolProblem(const ActionSpec &,const QMap<QString,QString> &) const;
    ElementKey selection;
    QJsonObject selectionEntry;      // the engine's last published properties
    bool selectionStale=false;       // the revision moved; awaiting an answer
    QString selectionNote;           // why the selection is as it is, in words
    // Resolve one pick to a source element. A primitive from a periodic or
    // symmetry copy resolves to the source element it was made from; a
    // synthetic display point resolves to nothing editable.
    void selectFromPick(const Viewport::Pick &);
    void selectElement(int type,quint64 packedId,int transformIndex,
                       const QString &origin);
    void clearSelection(const QString &why);
    // Ask the engine to confirm the selection still names the element it named.
    bool revalidateSelection();
    // One bounded page of one element type, from the engine.
    bool requestElementPage(int type,quint64 offset);
    void renderSelection();
    // Consume whatever element page the engine just published, and reconcile
    // the selection with the revision that snapshot declared.
    void applyElementPage();
    QString selectionSummary() const;
    int browseType=ElementKey::Vertex;
    quint64 browseOffset=0;
    static constexpr int browsePageSize=50;
    QDockWidget *selectionDock=nullptr;
    void buildSelectionPanel();
    void renderBrowser();
    // Queries are serialized: the engine serves one at a time at a ready
    // boundary, so they queue here rather than race.
    void pumpElementQueries();
    void receiveBindingPage(const QJsonObject &page);
    QList<QJsonObject> elementQueue;
    bool elementQueryInFlight=false;
    // E2: the request ID of the read in flight; only its reply is applied.
    quint64 elementQueryRequest=0,foreignElementPages=0;
    // T1 (FIX-084): the generation the Inspector's reads and browser page
    // belong to, and reads retired by their deadline (ElementRead).
    quint64 elementReadGeneration=0,expiredElementReads=0;
    void retireElementRead();
    QJsonObject browsePage;

    // ---- phase 13: first-order evolution controls ------------------------
    // One sample per state snapshot the engine published: the plot is a view
    // of values that already exist, so drawing it runs no command and changes
    // no solver setting (D-046).
    struct SolverSample
    {
        quint64 generation=0,revision=0;
        double energy=0,scale=0,residual=0;
        bool haveResidual=false;
        QString energyText,command;
    };
    QList<SolverSample> solverHistory;
    QDockWidget *evolutionDock=nullptr;
    QToolButton *dockStop=nullptr;          // the Evolution panel's Stop, shown with the toolbar's
    SolverPlot *solverPlot=nullptr;
    void buildEvolutionPanel();
    // Rebuild the panel from the engine's last published `solver` block. A
    // field or box refreshed from the engine never sends a command.
    void renderSolver();
    // Append one sample if this snapshot is newer than the last one sampled.
    void sampleSolverHistory();
    // Every control here is a registry action run through `Shell::dispatch`.
    bool runSolverAction(const QString &id,const QMap<QString,QString> &values,
                         const QString &origin);
    QString lastDispatched;         // the exact command the last control sent
    bool solverRefreshing=false;    // a refresh is not a user action

    // ---- phase 14: mesh operations ---------------------------------------
    // Scope is a property of the command, never of a mode the panel is in
    // (D-050): the whole-model group sends commands that carry no element
    // generator, and the selected group sends commands whose generator is the
    // phase-12 selection's own reference. A scoped operation is refused while
    // no selection is confirmed at the current revision, for the same reason a
    // phase-12 edit is.
    struct MeshOutcome
    {
        QString command,scope,selectionBefore;
        QMap<QString,QString> countsBefore,countsAfter;
        QMap<QString,QString> meshBefore,meshAfter;
        quint64 revisionBefore=0,revisionAfter=0,generation=0;
        bool complete=false;
    };
    MeshOutcome meshOutcome;
    bool meshPending=false;
    QDockWidget *meshDock=nullptr;
    void buildMeshPanel();
    // Rebuild the panel from the engine's last published snapshot: element
    // counts, the published `mesh_counts` block, and what the last operation
    // actually changed. Nothing here asks the engine anything.
    void renderMesh();
    // Every button here is a registry action run through `Shell::dispatch`.
    bool runMeshAction(const QString &id,const QMap<QString,QString> &values,
                       const QString &origin);
    // The element generator a selection-scoped operation would carry, or an
    // empty string with `why` set when there is nothing it may safely name.
    QString meshSelectionSelector(QString *why) const;
    // E2: why the selection cannot name an element at the current published
    // boundary (empty when it can). Callers add their own type and
    // orientation rules.
    QString selectionIdentityProblem() const;
    // A selection-scoped mesh operation with the selection's own generator,
    // refused (and said so) while no selection is confirmed.
    bool runSelectionMeshAction(const QString &actionId,const QString &origin,
                                const QString &mode=QString());

    // ---- phase 15: parameters, bodies, constraints and boundaries --------
    // Two distinctions the panel exists to keep visible:
    //
    //  * applied vs pending. Every value shown is the engine's own published
    //    decimal string. A field the user has typed into and not yet had
    //    published back is marked pending and named as such; committing a
    //    field that still holds the published value sends nothing at all, so
    //    a no-op edit can never round an authoritative REAL.
    //  * runtime vs source. A constraint, boundary or parameter *declaration*
    //    is datafile source and is shown read-only. What this panel changes is
    //    runtime state: which elements are on a declared constraint or
    //    boundary, a parameter's current value, a body's target volume or
    //    pressure (D-052).
    QDockWidget *modelPanelDock=nullptr;
    void buildModelPanel();
    // Rebuild from the engine's last published snapshot. Nothing here asks the
    // engine anything and nothing is computed except the volume residual,
    // which is a derived display of two published numbers.
    void renderModel();
    // Every control here is a registry action run through `Shell::dispatch`.
    bool runModelAction(const QString &id,const QMap<QString,QString> &values,
                        const QString &origin);
    // The element reference an assignment would carry, restricted to the
    // element types the engine accepts for it, or an empty string with `why`
    // set when there is nothing it may safely name.
    QString modelSelectionSelector(QString *why,const QStringList &types) const;
    // Fix or unfix the confirmed selection (model.fix / model.unfix).
    bool runSelectionFixed(const QString &actionId,const QString &origin);
    QMap<QString,QString> modelPublished,modelPending;
    int modelConstraint=-1,modelBoundary=-1;   // the rows the user has open

    // ---- phase 16: quantities and advanced analysis ---------------------
    QDockWidget *analysisDock=nullptr;
    void buildAnalysisPanel();
    void renderAnalysis();
    bool runAnalysisAction(const QString &id,const QMap<QString,QString> &values,
                           const QString &origin);
    bool analysisRefreshing=false;

    // ---- phase 17: advanced display -------------------------------------
    // The display panel is a reader of the engine's published `display` block
    // and a sender of existing Evolver display commands. It never re-derives a
    // coordinate and never repeats a transformation graphgen already applied.
    QDockWidget *displayDock=nullptr;
    void buildDisplayPanel();
    // Rebuild every control from the engine's last published display state and
    // hand the renderer exactly those settings. Nothing here asks the engine
    // anything, and a refresh sends no command.
    void renderDisplay();
    bool runDisplayAction(const QString &id,const QMap<QString,QString> &values,
                          const QString &origin);
    bool displayRefreshing=false;


    // ---- phase 19: files, exports and reproducibility -------------------
    // Four different things are saved from this window and they are kept
    // unconfusable on purpose: the *source* the user is editing, a *runtime
    // snapshot* of the live surface (the engine's own `dump`), a *workspace*
    // that records how this session was set up, and *exports/screenshots*
    // that are pictures rather than state. Each writes a file whose kind is
    // detectable, and a save refuses to overwrite a file of another kind.
    enum class FileKind { Unknown, Workspace, FluidDesign, Snapshot, HistoryScript,
                          Datafile, CommandFile, Export, Image, DatafileWithDesign };
    static FileKind fileKind(const QString &path);
    static QString fileKindName(FileKind);

    // The engine prompts for the file name of four of its seven graphics
    // output formats. A plan is a declared list of (prompt text, answer): the
    // shell answers only a prompt whose published text it recognises, and
    // abandons the plan visibly rather than guessing if anything else asks.
    struct PromptAnswer { QString expect,answer; bool optional=false; };
    QList<PromptAnswer> promptPlan;
    QString promptPlanName;
    void pumpPromptPlan();

    struct FilesControls {
        QPointer<QLabel> status;
        QPointer<QLabel> profile;
        QPointer<QLabel> exactPaths;
    } filesControls;
    QDockWidget *filesDock=nullptr;
    void buildFilesPanel();
    void renderFiles();
    QWidget *buildSessionFilesPanel();
    QWidget *buildExternalPanel();
    void renderExternalPanel();
    void renderSessionFiles();
    bool runFileScope(const QString &scope,const QString &path);
    // One engine export. `format` is one of postscript, oogl, binary_off,
    // off, triangle, softimage; the first three carry their own file name and
    // the rest go through the engine's `P` menu and its prompts.
    bool exportGeometryFile(const QString &format,const QString &path);
    // The window's own picture of the viewport. This is a screenshot of what
    // the GUI drew, never engine state and never an engine command.
    QImage captureViewportImage(QString &why);
    void copyViewportImage();
    void chooseViewportImagePath();
    // A record is stored beside the image as path.json: both are written, or neither.
    bool saveViewportImage(const QString &path,const QByteArray &record={});
    // Every command this session actually sent, as a command file the plain
    // CLI runs with `-f`.
    bool exportHistoryScript(const QString &path);
    bool saveWorkspace(const QString &path);
    bool loadWorkspace(const QString &path);
    QJsonObject workspaceDocument() const;
    // Applied once the engine is ready again after a workspace load: the
    // recorded camera is committed as ordinary view_matrix assignments.
    QJsonObject pendingWorkspace;
    void pumpWorkspace();
    using HistoryRecord=CommandHistory::Record;
    // The History list's rows carry their record index in this role; a
    // [Stop] row is not a record and has none.
    static constexpr int historyRecordRole=Qt::UserRole+1;
    // Append-only for the window lifetime. Row IDs are immutable offsets,
    // independent of the drawer, private jobs and engine replacements.
    // B1 pilot: the journal owns the storage; historyRecords is the
    // compatibility view consumers use until they move to the journal.
    // A reader of the records includes commandhistory.h itself.
    std::unique_ptr<CommandHistory::Journal> journal;
    QList<HistoryRecord> &historyRecords;
    int lastAppliedRow=-1;
    void renderHistoryRow(int id,bool append);
    void rebuildHistory();
    void trimHistory();
    bool dispatchInput(const QString &,const QString &,CommandHistory::Kind,
                       const PromptTarget *target=nullptr,Receipt *receipt=nullptr,Terminal terminal={});
    QString lastExportPath,lastWorkspacePath,lastScriptPath,lastImagePath;
    // FIX-071: why the last saveWorkspace returned false, by stage; empty after a success.
    QString lastWorkspaceFailure;
    QString lastSourceSavePath,lastExportFormat;
    QString workspaceNote;
    // Restart the isolated engine with a recorded launch profile and model.
    std::function<void(const QStringList &options,const QString &model)> relaunchRequested;
    QString loadedModelPath;
    // 21ad: the Startup options dialog composes the launch profile from named
    // controls and restarts the engine with it (gui/startup.cpp).
    StartupDialog *startupDialog=nullptr;
    void showStartupOptions();
    // D-275 Task 18: the running engine's Engine startup values by settings key,
    // and the dialog opened with the values waiting for a restart.
    QVariantMap startupRunningValues() const;
    void showPendingStartupOptions();

    // ---- 21ae: close, exit, help and working directory (gui/session.cpp) --
    // File > Close model is the registry's `quit`; File > Exit (and closing
    // the window) asks before unsaved documents are lost, then ends the
    // engine with its own `quit` at the main prompt and again at the
    // file-name prompt, where it exits with code 0.  A prompt or a running
    // command it cannot answer that way falls back to the protocol shutdown.
    QStringList unsavedDocuments() const;
    void requestExit();
    void pumpExit();
    bool exitConfirmed=false,exitPending=false,exitDispatched=false;
    // I5 / FIX-092: consent covers the unsaved documents at their revisions
    // when it was given; a later edit is asked about again before the close,
    // and refusing cancels Exit and keeps the window usable.
    QStringList exitConsent;
    bool exitAsking=false;
    QList<QPointer<QWidget>> exitSuspended;
    QPointer<QTimer> exitTimer;
    QStringList unsavedRevisions() const;
    bool exitConsentHolds();
    void cancelExit(const QString &why);
    qint64 exitStartedMs=0;
    // Called when the exit route has ended the engine, just before the
    // window closes: its exit code and process id (the gate checks both).
    std::function<void(int code,qint64 pid)> exitObserved;
    std::function<void()> exitRefused;   // D-314: the user kept the window open at Exit's question
    qint64 exitEnginePid=0;
    // Output the engine prints while a Command help request is shown.
    std::function<void(const QString &)> outputTap;
    QDialog *commandHelpDialog=nullptr,*workingDirectoryDialog=nullptr;
    void showCommandHelp(const QString &topic=QString());
    void showWorkingDirectory();
    void buildSessionControls();
    void renderSession();
    // The engine that last published a model: a model it releases (Close
    // model, a typed q) is no longer the simulation's origin.
    const Engine *modelPresentEngine=nullptr;
    // The doc/*.htm page and anchor that document a help topic, as
    // "file#anchor", or empty.
    static QString helpAnchor(const QString &docRoot,const QString &topic);

    // ---- phase 20: checkpoints and recovery -----------------------------
    // A checkpoint is *not* an Undo (D-010). It is a labelled, validated pair
    // of files: the engine's own `dump` of the live surface, and a manifest
    // that records what that dump was taken from and what it is worth. What a
    // dump preserves is measured (scripts/dump-check.py): structure, counts,
    // settings, coordinates and parameters identical, recomputed energies and
    // volumes equal to about 1e-15 relative. A restore is reported at that
    // bound and never as an exact return to a previous instant.
    struct Checkpoint
    {
        QString manifestPath,dumpPath,label,createdUtc,modelPath,originModel;
        QString energy,dumpSha256,manifestSha256,problem;
        QMap<QString,QString> counts;
        quint64 generation=0,revision=0;
        qint64 dumpBytes=0;
        bool automatic=false,valid=false;
        QJsonObject document;
    };
    // The fidelity a restore is allowed to claim. The measured dump/reload
    // figure is about 1e-15 relative (validation/19-dump-reload/audit.txt);
    // this is the bound the gate asserts, well above the measurement and far
    // below anything that would hide a real difference.
    static constexpr double checkpointFidelity=1e-12;
    // Where checkpoints and the crash-recovery record live. Empty means the
    // per-user application data directory; the acceptance run points it at
    // its own evidence directory.
    QString checkpointRoot;
    QString checkpointDirectory() const;
    // The datafile this line of work started from. A restore loads a dump,
    // so what the engine holds afterwards is that dump; the original source
    // travels along the manifest chain instead of being lost.
    QString checkpointOrigin;
    QString checkpointOriginModel() const;
    // Read one manifest and decide whether it names a usable checkpoint. A
    // manifest that is not JSON, not this kind, not this version, or whose
    // dump is missing, the wrong size, the wrong hash or not an engine dump
    // at all comes back with `valid` false and `problem` saying which.
    // knownSha256: the dump's hash if it was just calculated, so that the file is not read again.
    static Checkpoint readCheckpoint(const QString &manifestPath,const QString &knownSha256=QString());
    QList<Checkpoint> listCheckpoints() const;
    // E3: what the last listing read, keyed by manifest path, with the size
    // and modification time of the manifest and dump it was read from.
    struct CachedCheckpoint { QString manifestStamp,dumpStamp; Checkpoint entry; };
    mutable QHash<QString,CachedCheckpoint> checkpointCache;
    mutable quint64 checkpointReads=0;
    // Create a checkpoint of the live surface. Refused unless the engine is
    // ready at a main boundary with a model and a published snapshot: a
    // checkpoint exists only for validated state.
    bool beginCheckpoint(const QString &label,bool automatic,QString *problem);
    bool checkpointPending=false;
    // FIX-080: one typed request per checkpoint write. It names the exact
    // history row of the engine's `dump`, so publication waits for that
    // execution's own terminal outcome and its own error diagnostics,
    // independent of the bounded diagnostic list.
    struct CheckpointRequest {
        QString engineId,label,createdUtc,dumpPath,manifestPath;
        bool automatic=false;
        quint64 generation=0,revision=0,session=0,execution=0;
        qint64 deadline=0;                 // counts only while the engine is idle (FIX-644)
        qint64 started=0,cost=0;           // when the dump was sent, and how long it held the engine
        int row=-1,errors=0;
        QString firstError;
        // The manifest without its hashes, taken when the dump finished. The
        // files are hashed in another thread, and the engine is free meanwhile.
        QJsonObject document;
        QStringList files;                 // the dump, then each dependency
        struct FileRead { QString sha256,stamp; qint64 bytes=0; };
        std::shared_future<QList<FileRead>> reading;
        // D-297 Task 21: told once how it ended, with the manifest or the reason.
        std::function<void(bool ok,const QString &manifestOrReason)> done;
    };
    CheckpointRequest pendingCheckpoint;
    qint64 engineIdleLimit=180000;   // ms an idle engine may leave a dump or load unanswered
    void observeCheckpointDiagnostic(const QString &severity,const QString &text,quint64 execution);
    void pumpCheckpoint();
    void publishCheckpoint(const std::function<void(const QString &)> &abandon);
    // Restore one checkpoint: the manifest is validated first, then the dump
    // is loaded through the ordinary engine model route, then the restored
    // state is compared with what the manifest recorded.
    bool beginRestore(const QString &manifestPath,QString *problem);
    bool restorePending=false;
    // FIX-080: what was validated at begin is pinned, so a pair replaced or
    // removed while the request waits is noticed, and the comparison uses
    // the validated values rather than an unchecked reread.
    struct RestoreRequest {
        enum class Stage { AwaitEngine, Load, Settle } stage=Stage::Load;
        QString manifestPath,dumpPath,manifestSha256,dumpSha256,label,energy,originModel;
        qint64 dumpBytes=0,deadline=0;
        QMap<QString,QString> counts;
        QJsonObject recordedEngine;
        quint64 generationBefore=0,loadSession=0;
        int loadRow=-1;
        bool recovering=false;
        std::function<void(bool ok,const QString &note)> done;   // D-297 Task 21
    };
    RestoreRequest pendingRestore;
    static QString checkpointPinProblem(const RestoreRequest &,const Checkpoint &);
    static QString capabilityProblem(const QJsonObject &recorded,const QJsonObject &capabilities);
    void pumpRestore();
    bool deleteCheckpoint(const QString &manifestPath,QString *problem);
    struct RestoreReport
    {
        QString label,manifestPath,energyBefore,energyAfter,relative,note;
        bool attempted=false,loaded=false,countsMatch=false,withinFidelity=false;
    };
    RestoreReport restoreReport;
    // The honest list: what a restore does not put back. It is shown with
    // every restore and never shortened, because the one claim this feature
    // must not make is that it reversed something outside the surface.
    static QStringList notRestoredNotes();
    // Bounded autosave. At most one per interval, only at the same validated
    // boundary a manual checkpoint needs, and at most `autosaveKeep` kept:
    // the oldest is deleted when a new one is written.
    bool autosaveEnabled=true;
    int autosaveIntervalSeconds=120,autosaveKeep=5;
    void pumpAutosave();
    struct AutosaveState {
        QString engineId;
        quint64 generation=0,revision=0;
        QDateTime last;                    // end of the last attempt
        qint64 cost=0;                     // ms the last save held the engine
        int failures=0;                    // attempts in a row that wrote nothing
    } autosave;
    // ms from the end of one autosave to the next: the interval, or longer if
    // saves are slow or fail.
    static qint64 autosaveWait(int intervalSeconds,qint64 cost,int failures);
    QString checkpointEngineId;
    qint64 autosaveDelay() const;
    QSharedPointer<QLockFile> recoveryLock,recoveryClaim;
    QString recoverySource;
    void resolveRecovery();
    QJsonObject currentRecovery() const;
    void rotateAutosaves();
    // Each live owner holds a lock until shutdown. A second lock reserves
    // an interrupted owner's record while its recovery choices are visible.
    void writeRecoveryRecord(bool clean);
    void scanForRecovery();
    QJsonObject recoveryRecord;
    bool recoveryPending=false,recoveryScanned=false,crashNoted=false;
    QString recoveryNote,checkpointNote;
    // Rebuilding the list hashes every dump, so it is rebuilt only when the
    // store actually changed; the key is the entry names, sizes and times.
    QString checkpointListKey=QStringLiteral(" not scanned");
    struct CheckpointControls {
        QPointer<QLabel> status;
        QPointer<QListWidget> list;
        QPointer<QGroupBox> recovery;
        QPointer<QLabel> recoveryText;
        QPointer<QLabel> exactPaths;
        QPointer<QPushButton> restoreNewest;
        QPointer<QPushButton> restoreButton;
        QPointer<QPushButton> createButton;
    } checkpointControls;
    QDockWidget *checkpointDock=nullptr;
    void buildCheckpointsPanel();
    void renderCheckpoints();
    QString sessionId;

    // ---- VP6: live Model tree and context menus (gui/contextmenus.cpp) ----
    // The tree is a view of the last published state (ModelTree::build) and
    // sends nothing by itself; opening an item opens its owning panel.
    class QTreeWidget *modelTree=nullptr;
    // The state publishes no datafile name. A path this window loaded names
    // the first model generation published after it, and only that one; a
    // model loaded any other way (a typed load) is shown unnamed.
    QString treeNamePath,treeDatafile;
    quint64 treeNameFrom=0,treeDatafileGeneration=0;
    bool treeNamePending=false,treeNameFromState=false;
    void renderModelTree();
    void activateModelTreeItem(const QString &key);
    void showModelTreeMenu(const QPoint &at);
    // Right click in the viewport: on an element it picks and confirms exactly
    // as a left click does, then offers the panels' selection-scoped actions.
    void showViewportContextMenu(const QPoint &pixel,const QPoint &global);
    // One element context action by its registry id (or selection.inspect),
    // through the same function the owning panel calls, with its refusals.
    bool runElementContextAction(const QString &id);
    QString elementContextRefusal(const QString &id) const;
    static const QList<QPair<QString,QString>> &elementContextActions();
    static QStringList elementContextTypes(const QString &id);
    QPointer<QMenu> contextMenu;   // the menu on screen, for evidence
    void installContextMenus();
    // D-258 Task 7: short tooltip, hover card, F1 and "Help on this control".
    Help::HelpFilter *controlHelp=nullptr;
    // D-258 Task 11: the agent's rings and callouts; cleared on a workspace
    // switch and on Revoke.
    Assist::AgentOverlay *agentOverlay=nullptr;
    // D-258 Task 13: the chat with the attached agent (chat_wait, chat_reply);
    // the Agent dock's Chat tab shows it (Task 14).
    Assist::ChatQueue *chat=nullptr;

    QDockWidget *historyDock=nullptr;
    struct HistoryControls {
        QListWidget *list=nullptr;
    } historyControls;
    QListWidget *&historyList=historyControls.list; // Existing verification and replay clients.
    class ModelHistory *modelHistory=nullptr;
    QSpinBox *runCount=nullptr;
    QLabel *stateLabel=nullptr,*energyLabel=nullptr,*residualLabel=nullptr,*countsLabel=nullptr;
    QLabel *appliedModelLabel=nullptr,*designLifecycleChip=nullptr;
    QStringList recentModels;
private:
    bool layingOutDesignOverlays=false, designBrowserChoice=false, designBrowserFoldedForHeight=false;
    bool syncingTask=false;
    void replaceDesignDocument(const Fluid::FluidDesign &next, const QString &path);
    // D-149: persistent, uniquely named dock controls. Cache identity only;
    // published values and availability are still refreshed every boundary.
    // QPointer clears when a control is destroyed, so a rebuilt dock is found.
    QHash<QString,QPointer<QObject>> controlCache;
    template<class T> T persistentControl(const QString &name) {
        const auto cached=controlCache.constFind(name);
        if(cached!=controlCache.cend() && !cached.value().isNull())
            if(auto control=qobject_cast<T>(cached.value().data())) return control;
        const auto control=findChild<T>(name);
        if(control) controlCache.insert(name,control);
        return control;
    }
    void buildWorkflow();
    QWidget *buildEvolveStartPanel();
    void refreshEvolveStartPanel();
    bool wantsEvolveStart() const;
    // D-313: covers the window while a model and its panels arrive.
    void dropCurtain();
    void buildActionMenus();
    class QMenu *workspaceMenu(const QString &workspace);   // D-310: Model > Evolution, Model > Fluid design
    bool awaitingModel() const;              // at the startup file-name prompt, with no model
    void presentRunControls(bool lasted);    // D-310: which run controls and readouts show
    QList<class QAction *> modelTools;       // toolbar items shown only with a model
    class QTimer *stopReveal=nullptr;
    QMap<QString,QAction *> registryActions;
    bool historyAtEnd() const;
    QHash<int,Terminal> historyTerminals;
    void recordHistory(const QString &,const QString &,CommandHistory::Kind,const QString &context,
                       Receipt *,Terminal);
    void finishHistory(const QString &outcome,const QString &boundary);
    void pumpStop();
    void noteRecent(const QString &path);
    void rebuildRecent();
    QMenu *recentMenu=nullptr;
    QList<QAction *> modelActions;
    QAction *stopAction=nullptr,*stopTool=nullptr,*forceAction=nullptr;
    QList<int> historyPending;
    QElapsedTimer historyRunTimer;
    bool stopRequest=false;
    QString lastSnapshotPath;
    bool closingEngine=false;
    QByteArray initialLayout;
    // D-244: the header (menu bar, workspace bar) and each workspace's last
    // keyboard focus, restored when the user returns to it.
    QMenuBar *shellMenuBar=nullptr;
    void buildHeader();
    bool workspaceSwitching=false;
    QPointer<QWidget> workspaceFocus[3];
    struct InspectorControls {
        QFormLayout *state=nullptr,*selection=nullptr;
    } inspectorControls;
    quint64 elementPagesApplied=0;
    QMap<QString,QString> publishedParameters,pendingEdits;
    // Viewport wiring (phase 09).
    quint64 geometryShown=0,geometryGenerationShown=0;
    // T4 (FIX-091): the state the shown picture belongs to (both views show it).
    PictureIdentity shownPicture;
public:
    // Empty when the shown picture is the current model's picture, else why not.
    QString pictureStaleReason() const;
    // Label both views historical when the model moved past their picture.
    void reviewPicture();
    // The one-time automatic "autodisplay on" of this engine session.
    bool displayRequested=false;
    void requestDisplay();
private:
    bool contextReported=false;
};
int verifyShell(Shell &shell, const QString &directory);

int verifyBridge(Shell &,Engine &,const QString &);
int verifyTankReference(Shell &,Engine &,const QString &);
int verifyLiveGeometry(Shell &,Engine &,const QString &);
int verifyDenseMesh(Shell &,Engine &,const QString &);
int verifyState(Shell &,Engine &,const QString &);
int verifyGeometry(Shell &,Engine &,const QString &);
int verifyViewport(Shell &,Engine &,const QString &);
int verifyVisualStyles(Shell &,Engine &,const QString &);
int verifyPresentation(Shell &,Engine &,const QString &);
int verifyNavigation(Shell &,Engine &,const QString &);
int verifyDesignWorkspace(Shell &,Engine &,const QString &);
int verifyFluidTemplates(Shell &,Engine &,const QString &);
int authorFluidTemplates(Shell &,Engine &,const QString &);
int verifyFluidCore(Shell &,Engine &,const QString &);
int verifyWorkflow(Shell &,Engine &,const QString &);
int verifyActions(Shell &,Engine &,const QString &);
int verifySelection(Shell &,Engine &,const QString &);
int verifyEvolution(Shell &,Engine &,const QString &);
int verifyMesh(Shell &,Engine &,const QString &);
int verifyModel(Shell &,Engine &,const QString &);
int verifyAnalysis(Shell &,Engine &,const QString &);
int verifyCriticalPoint(Shell &,Engine &,const QString &);
int verifyDisplay(Shell &,Engine &,const QString &);
int verifyFiles(Shell &,Engine &,const QString &);
int verifyCheckpoints(Shell &,Engine &,const QString &);
int verifyStartupOptions(Shell &,Engine &,const QString &,const QString &);  // 21ad
int verifySession(Shell &,Engine &,const QString &,const QString &);         // 21ae
int verifySessionFiles(Shell &,Engine &,const QString &,const QString &);    // 21af
int verifyExternalIO(Shell &,Engine &,const QString &,const QString &);      // 21ag
int verifyDisplayEntry(Shell &,Engine &,const QString &,const QString &);    // 21ah
int verifyDisplayText(Shell &,Engine &,const QString &,const QString &);     // 21ah1
int verifyDisplayBackend(Shell &,Engine &,const QString &,const QString &);  // 21ah2
int verifyWorkerCrash(Shell &,Engine &,const QString &);
int verifyStartupFailure(Shell &,Engine &,const QString &);

int verifyFluidPhysics(Shell &,Engine &,const QString &);
int verifyFluidGg(Shell &,Engine &,const QString &);
int verifyVaneProfiles(Shell &,Engine &,const QString &);
int verifyConsole(Shell &,Engine &,const QString &);    // D-221
int verifyFluidWalls(Shell &,Engine &,const QString &);
int verifyFluidMultiphase(Shell &,Engine &,const QString &);

int verifySection(Shell &,Engine &,const QString &);

int verifySketch(Shell &,Engine &,const QString &);
int verifySketchTools(Shell &, Engine &, const QString &);
int verifyDesignCommands(Shell &, Engine &, const QString &);
int verifyTankFamily(Shell &, Engine &, const QString &);
int verifyPlanarCavity(Shell &, Engine &, const QString &);   // SE-FIT D2
int verifySteadySpin(Shell &, Engine &, const QString &);   // SE-FIT D3
int verifyCadImport(Shell &, Engine &, const QString &);   // D-259 Task 5
int verifyCadConvert(Shell &, Engine &, const QString &);  // D-259 Task 9
int verifyCadSection(Shell &, Engine &, const QString &);  // D-259 Task 15
int verifyDesignBooleans(Shell &, Engine &, const QString &);  // D-259 Task 20
int verifyCadBody(Shell &, Engine &, const QString &);  // D-259 Task 23
int verifyDesignModify(Shell &, Engine &, const QString &);  // D-259 Tasks 24-27
int verifyCadReimport(Shell &, Engine &, const QString &);  // D-259 Task 28
int verifyDesignInteraction(Shell &, Engine &, const QString &);
int verifyDesignSaveFollow(Shell &, Engine &, const QString &);
int verifyDesignLayout(Shell &,Engine &,const QString &);
int verifyVisualFixes(Shell &,Engine &,const QString &);
int verifyDesignStart(Shell &,Engine &,const QString &);
int verifySettings(Shell &,Engine &,const QString &);
int verifyEvolveStart(Shell &,Engine &,const QString &);
int verifyEvolveDrop(Shell &,Engine &,const QString &,const QString &model);
int verifyViewportImage(Shell &,Engine &,const QString &);
int verifyEvolveHistory(Shell &,Engine &,const QString &);
int verifyModelHistory(Shell &,Engine &,const QString &);
int verifyPointer(Shell &,Engine &,const QString &);
int verifyModelTree(Shell &,Engine &,const QString &);
int verifyMenus(Shell &,Engine &,const QString &);
int verifyFluidResults(Shell &,Engine &,const QString &);
int verifyFluidSweep(Shell &,Engine &,const QString &);
int verifyFluidVanes(Shell &,Engine &,const QString &);
int verifyStlExport(Shell &,Engine &,const QString &);   // SE-FIT-EXPORT E1
int verifySequence(Shell &,Engine &,const QString &);   // SE-FIT-EXPORT E3
int verifyViewer(Shell &,Engine &,const QString &);   // SE-FIT E4
int verifyEarlyFixes(Shell &,Engine &,const QString &);
int verifyDesignDatafile(Shell &, Engine &, const QString &);
int verifyDesignPreparation(Shell &, Engine &, const QString &);
