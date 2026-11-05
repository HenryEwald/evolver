#pragma once

#include "selection.h"
#include "viewport.h"
#include "fluid/fluiddesign.h"
#include "fluid/commanddialog.h"
#include "fluid/datafilescene.h"
#include "fluid/generator.h"
#include "fluid/results.h"
#include "fluid/lifecycle.h"
#include "fluid/sweep.h"
#include <QUndoStack>
#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QMainWindow>
#include <QMap>
#include <QPointer>
#include <QString>
#include <QTemporaryDir>
#include <functional>
#include <memory>
namespace Authoring { class EditorDocument; class DisposableValidation; struct FileResolution; }
namespace Fluid { class SeedSweepRunner; }
namespace Ide { class EditorWorkspace; }
class QStackedWidget;
class ConsoleInput;
class PlaceFluidPanel;
class AiHelp;
class AutomationRuntime;
class ExpressionPanel;
class DeclarationPanel;
class QuantityPanel;
class ModelSettingsPanel;
class ProgramPanel;
struct ActionSpec;
struct ParamSpec;
class ActionForm;
class QAction;
class QDialog;
class QDockWidget;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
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

class Shell : public QMainWindow
{
    friend class ShellWorkspace;
public:
    Shell();
    ~Shell() override;
    void resetLayout();
    void attachEngine(Engine *);
    // Rebuilds the inspector from the engine's last published snapshot. Engine
    // values are shown exactly as published; unapplied edits stay marked
    // pending so a display value is never mistaken for an applied one.
    void renderState();
    // Decodes the engine's last committed geometry snapshot into the viewport.
    // Snapshots are consumed exactly as published; nothing is re-derived here.
    void renderGeometry();
    Engine *engine=nullptr;
    std::unique_ptr<AutomationRuntime> automation;
    void configureAutomation();
    void showAutomationPreferences();
    // Attached workspace observers; Engine callbacks remain owned by Shell.
    std::function<void(const QString &)> agentPrinted;
    std::function<void(const QString &)> agentCommandFinished;
    std::function<void()> agentStateChanged;
    bool agentQueryInFlight=false;
    bool agentDraining=false;
    std::shared_ptr<bool> agentCommandActive;
    // The shell asks the engine for a display once a model exists (D-030).
    // The phase-08 geometry acceptance run turns this off so it keeps testing
    // the engine's own property: that it publishes nothing until a display is
    // requested. Nothing else clears it.
    bool autoDisplay=true;
    std::function<void()> restartRequested;

    // ---- V04: author vertex and edge workspace --------------------------
    // This document and its undo history are GUI-owned and have no route to
    // Engine::submit.  The labels intentionally say "Author" so they cannot
    // be mistaken for the simulation's `u` command or for a checkpoint.
    Authoring::EditorDocument *authorDocument=nullptr;
    QDockWidget *authorDock=nullptr;
    QTableWidget *authorVertexTable=nullptr,*authorEdgeTable=nullptr,
                 *authorFacetTable=nullptr,*authorBodyTable=nullptr;
    Authoring::DisposableValidation *authorValidation=nullptr;
    QTemporaryDir *authorApplyDirectory=nullptr;
    void buildAuthorPanel();
    void renderAuthor();
    void setAuthorMode(bool enabled);
    void previewAuthor(bool applyAfterValidation=false);
    bool authorMode=false;
    // MD-7: Design document and its history are entirely GUI-local.
    Fluid::FluidDesign design=Fluid::FluidDesign::empty();
    QUndoStack designUndo;
    QDockWidget *designDock=nullptr, *propertiesDock=nullptr;
    BrowserOverlay *browser = nullptr;
    QWidget *viewportCentre = nullptr;
    QDockWidget *designFluidDock = nullptr;
    QDockWidget *designMeshDock = nullptr;
    QDockWidget *designStudyDock = nullptr;
    QDockWidget *designResultsDock = nullptr;
    QDockWidget *designResearchDock = nullptr;
    // Task 27: the Datafile dock shows the whole .fe file; generated blocks are locked.
    QDockWidget *designDatafileDock = nullptr;
    DatafilePanel *datafilePanel = nullptr;
    QTimer *datafileRegenerate = nullptr;
    QThread *datafileWorker = nullptr;
    qint64 datafileGenerationMs = 0;
    QByteArray datafileShownHash;
    void buildDatafileDock();
    bool showDatafileDock();
    void scheduleDatafileRegeneration();
    void regenerateDatafile(bool now = false);                  // now: synchronous, even with a worker running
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
    Fluid::Id designSelection;
    QSet<Fluid::Id> designHidden;
    QString designPath;
    void buildDesignWorkspace();
    void startUntitledDesign();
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
    void followWorkspaceFile(int workspace);      // a user's workspace switch keeps one .fe open
    bool openDesign(const QString &,QString *why);
    bool newDesignFromTemplate(const QString &resource,QString *why);
    bool designMeshPreview=false;
    std::optional<Fluid::GeneratedStudy> generatedStudy;
    QString generatedDesignHash,loadedDesignPath,loadedDesignHash,studyStatus;
    quint64 loadedDesignGeneration=0,ghostCandidateGeneration=0;
    QString ghostCandidatePath;
    QPointer<Authoring::DisposableValidation> studyValidation;
    bool generateDesignStudy();
    void previewDesignStudy(bool apply=false);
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
    void retireFluidResults();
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
    QString fluidResultsSession;
    bool applyValidatedSource(const QString &path,const QByteArray &source);
    // ---- V06: visual expression builder (gui/expressions.cpp) ----------
    ExpressionPanel *expressionPanel=nullptr;
    QDockWidget *expressionDock=nullptr;
    void buildExpressionPanel();
    // ---- V07: parameter, constraint and boundary declarations ------------
    // (gui/declarations.cpp) Declarations and their element assignments are
    // author-document edits; formulas come from the V06 builder or exact text.
    DeclarationPanel *declarationPanel=nullptr;
    QDockWidget *declarationDock=nullptr;
    void buildDeclarationPanel();
    // ---- V08-01: named quantities and method instances -----------------
    // (gui/quantities.cpp) The method browser, integrand editor and element
    // naming are author-document edits; nothing is evaluated in the GUI.
    QuantityPanel *quantityPanel=nullptr;
    QDockWidget *quantityDock=nullptr;
    void buildQuantityPanel();
    // ---- V08-02: representation, element order and integration ----------
    // (gui/modelsettings.cpp) Settings and quadratic midpoints are
    // author-document edits.
    ModelSettingsPanel *settingsPanel=nullptr;
    QDockWidget *settingsDock=nullptr;
    void buildModelSettingsPanel();
    // ---- V08-04: the author viewport's 3D projection ---------------------
    // The space axis (0-based) each viewport axis shows, or -1 for none.  A
    // display choice only: it is not document state and is never emitted.
    QVector<int> authorProjection{0,1,2};
    // ---- V09: program documents (gui/programs.cpp) ------------------------
    // An ordered block program with its own Program Undo history.  Check runs
    // the whole emitted program in a disposable engine; Run sends the whole
    // emitted .cmd to the simulation through the registry's `read` action.
    ProgramPanel *programPanel=nullptr;
    // D-238 Task 30: whole-program Runs without the Program dock (Design Solve).
    std::unique_ptr<ProgramRunner> programRunner;
    QDockWidget *programDock=nullptr;
    void buildProgramPanel();
    // ---- V13: author/run integration --------------------------------------
    // Asked before a document with unsaved changes would be replaced; true
    // discards them.  Unset, a dialog asks.  Nothing is replaced silently.
    std::function<bool(const QString &what)> confirmDiscard;
    bool askDiscard(const QString &what);
    // Save the Author model document as a .fe file; it becomes the
    // document's baseline, and Apply then loads that file.
    bool saveAuthorModel(const QString &path,QString *why);
    // ---- 21a: open, save and text/visual synchronization ------------------
    // Open a datafile as an editable Author model (its text is kept exactly
    // and it is the saved baseline), or an author document (JSON) saved by
    // saveAuthorDocument.  Both ask before replacing unsaved changes.
    bool openAuthorModel(const QString &path,QString *why);
    bool openAuthorDocument(const QString &path,QString *why);
    bool saveAuthorDocument(const QString &path,QString *why);
    // The model text pane: typed text is pending until Apply text (one Author
    // history entry; invalid text changes nothing and stays as typed) or
    // Discard; Format replaces kept text with the generated form.
    QPlainTextEdit *authorSourceView=nullptr;
    QString authorShownText;
    bool authorTextPending() const;
    // 21e: where the engine (its working directory and EVOLVERPATH, or this
    // process's without an engine) would open a load_library or
    // parameter_file name, or why it would not find it.
    Authoring::FileResolution engineFileResolution(const QString &spelling,const QString &kind) const;
    // 21e: whether this engine reports it can load dynamic libraries; empty
    // when it can, else why a load_library model would be refused.
    QString dynamicLibraryRefusal() const;
    bool applyAuthorText(QString *why);
    void discardAuthorText();
    bool formatAuthorText(QString *why);
    // The file the Author document was last opened from or saved to, with
    // the bytes it had then.  A save over it asks first when the file has
    // changed on disk since.
    QString authorFilePath;
    QByteArray authorFileBytes;
    bool authorFileChangedOnDisk() const;
    // Reload replaces the document with the file (asking first when it has
    // unsaved changes); Compare puts the datafile's text in the pane as
    // typed text, which Apply text takes as one entry and Discard drops.
    bool reloadAuthorFile(QString *why);
    bool compareAuthorFile(QString *why);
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
        QJsonObject counts,meshCounts;
        QHash<QString,QVector<AuthorBindingEntry>> byAuthor;   // in engine ordinal order
        QHash<int,QHash<QString,QString>> labels;   // type -> datafile label -> AuthorId
        QHash<QString,QVector<QString>> facetVertices; // author facet -> its author vertices
        QHash<QString,QPair<QString,QString>> edgeEnds; // author edge -> tail, head
        QHash<QString,QVector<quint64>> engineCorners;  // author facet -> its engine facets' corner vertex IDs
        QHash<QString,QVector<QPair<quint64,quint64>>> engineEnds; // author edge -> engine tail, head
        int pagingType=ElementKey::Vertex;
        quint64 pagingOffset=0;
        int refusals=0;
        int facetsChecked=0,facetsAgree=0,edgesChecked=0,edgesAgree=0;
        QString reason;
    } authorBinding;
    bool bindingQueryInFlight=false;
    bool selectionFromBinding=false;
    void beginAuthorBinding(quint64 fromGeneration);
    void updateAuthorBinding();
    void consumeAuthorBindingPage(const QJsonObject &page);
    void finishAuthorBinding();
    void invalidateAuthorBinding(const QString &why);
    // Select the first engine element bound to one author element; `message`
    // names every engine element made from it, or why there is none.
    bool selectAuthorElement(const QString &authorId,QString *message);
    QString authorBindingText() const;
    void renderAuthorBinding();
    bool writeAuthorFile(const QString &path,const QByteArray &bytes,QString *why);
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
    QString modelOriginText() const;
    QString modelLoadDescription;   // 21aa: the load block of a Program origin
    void noteModelLoaded(const QString &path,int record);
    // The toolbar's Stop, shared by the Program dock.
    void requestStop();
    QString lastCheckpointManifest;
protected:
    void closeEvent(QCloseEvent *) override;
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
    void submitConsoleLine();
    void consoleCommandFinished();
    void refreshConsoleVocabulary();
    void askConsoleAi(const QString &question);
    void showConsoleTips();
    void editAiKey();
    QString consoleTopicNote(const QString &topic) const;
    QString describeConsoleWord(const QString &word) const;
    Viewport *viewport;

    // ---- phase 10: first complete workflow -------------------------------
    // Every model-changing control submits through this one dispatcher, so a
    // button press and a typed line reach the engine by the same route and
    // History records the actual Evolver command that was sent (plan rule 1).
    bool dispatch(const QString &command, const QString &origin);
    // Loads a model, honouring the two places the engine accepts one: the
    // startup file-name prompt and an ordinary `load` at READY_MAIN.
    bool openModel(const QString &path,const QString &origin=QStringLiteral("Open"));
    // D-238 Task 27: the Editor's Apply. The same load as Open (or a fresh
    // engine when the session one has ended), recorded as an Editor origin.
    bool applyEditorFile(const QString &path,QString *why);
    // D-238 Task 29: the Editor binding reuses authorBinding, keyed by the
    // applied file's datafile labels ("face:2") from its FeIndex, and the
    // Editor's preview is a second, read-only view of the same snapshots.
    void beginEditorBinding(quint64 fromGeneration,const QString &path);
    QString editorBindingDetail(const QString &key) const;
    QString editorKeyFor(int type,quint64 packedId) const;
    Viewport *editorPreview=nullptr;
    // Runtime `dump` of the live surface. Source save and workspace save are
    // deliberately separate ideas (plan rule 8).
    bool saveSnapshot(const QString &path);
    // Busy and input-needed come from the engine's own condition; controls are
    // held rather than allowed to become an accidental answer to a prompt.
    void updateWorkflow();
    // Largest |volume - target| over bodies with a fixed volume, as a decimal
    // string plus its source; empty when the model constrains no volume.
    QString residualText() const;
    // ---- phase 11: the shared action registry ----------------------------
    // Menus, the toolbar controls, the action search and the generated forms
    // all reach the engine here: one parameter schema, one capability rule,
    // one command preview, and then `dispatch`, the single dispatcher.
    bool runAction(const ActionSpec &,const QMap<QString,QString> &values,
                   const QString &origin,bool useLetterDefinition=false);
    bool runAction(const QString &id,const QMap<QString,QString> &values,
                   const QString &origin);
    ActionForm *openActionForm(const QString &id);
    void openActionSearch();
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
    QList<QJsonObject> elementQueue;
    bool elementQueryInFlight=false;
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

    // ---- phase 18: source editor and procedures ------------------------
    // Editor buffers are documents owned by the GUI. They are never treated
    // as engine state: Run file executes the saved file through LOAD/READ,
    // while Run selection explicitly submits only the selected text.
    QDockWidget *sourceDock=nullptr;
    QTabWidget *sourceTabs=nullptr;
    QListWidget *sourceDiagnostics=nullptr,*sourceSymbols=nullptr;
    QComboBox *sourceProcedures=nullptr;
    QWidget *procedureFields=nullptr;
    QLabel *sourceStatus=nullptr,*sourceHelpTarget=nullptr,*procedurePreview=nullptr;
    void buildSourcePanel();
    bool openSourceFile(const QString &path);
    bool saveCurrentSource(const QString &path=QString());
    bool runCurrentSourceFile();
    bool runSourceSelection();
    bool invokeCurrentProcedure();
    void renderSourceAssistance();
    void addSourceDiagnostic(const QString &severity,const QString &code,
        const QString &text,const QString &file,int line,const QString &kind);
    bool navigateSource(const QString &file,int line);
    QString sourceHelpPath(const QString &word) const;
    bool showSourceHelp(const QString &word);
    QPlainTextEdit *currentSourceEditor() const;
    QString activeSourcePath;
    int activeSourceLine=1;
    int activeSourcePrefixLines=0;
    bool activeSourceSelection=false;
    QMap<QString,QJsonObject> procedureMetadata;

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
    bool saveViewportImage(const QString &path);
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
    struct HistoryRecord { QString command,origin,outcome; bool disposable=false; };
    // The History list's rows carry their record index in this role; a
    // [Stop] row is not a record and has none.
    static constexpr int historyRecordRole=Qt::UserRole+1;
    QList<HistoryRecord> historyRecords;
    QString lastExportPath,lastWorkspacePath,lastScriptPath,lastImagePath;
    QString lastSourceSavePath,lastExportFormat;
    QString workspaceNote;
    // Restart the isolated engine with a recorded launch profile and model.
    std::function<void(const QStringList &options,const QString &model)> relaunchRequested;
    QString loadedModelPath;
    // 21ad: the Startup options dialog composes the launch profile from named
    // controls and restarts the engine with it (gui/startup.cpp).
    StartupDialog *startupDialog=nullptr;
    void showStartupOptions();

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
    qint64 exitStartedMs=0;
    // Called when the exit route has ended the engine, just before the
    // window closes: its exit code and process id (the gate checks both).
    std::function<void(int code,qint64 pid)> exitObserved;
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
    // dump preserves was measured in phase 19 rather than assumed - structure,
    // counts and settings identical, coordinates and everything derived from
    // them equal to about 1e-15 relative, because `src/dump.c` writes a
    // coordinate as `%17.15g` - so a restore is reported at that bound and
    // never as an exact return to a previous instant.
    struct Checkpoint
    {
        QString manifestPath,dumpPath,label,createdUtc,modelPath,originModel;
        QString energy,dumpSha256,problem;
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
    static Checkpoint readCheckpoint(const QString &manifestPath);
    QList<Checkpoint> listCheckpoints() const;
    // Create a checkpoint of the live surface. Refused unless the engine is
    // ready at a main boundary with a model and a published snapshot: a
    // checkpoint exists only for validated state.
    bool beginCheckpoint(const QString &label,bool automatic,QString *problem);
    bool checkpointPending=false;
    QJsonObject pendingCheckpoint;
    void pumpCheckpoint();
    // Restore one checkpoint: the manifest is validated first, then the dump
    // is loaded through the ordinary engine model route, then the restored
    // state is compared with what the manifest recorded.
    bool beginRestore(const QString &manifestPath,QString *problem);
    bool restorePending=false;
    QJsonObject pendingRestore;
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
    quint64 autosaveRevision=0;
    QDateTime autosaveLast;
    // Crash restart. A recovery record is written beside the checkpoints
    // while a session is live and marked clean when the window closes; a
    // record that is not clean is a session that did not finish.
    void writeRecoveryRecord(bool clean);
    void scanForRecovery();
    QJsonObject recoveryRecord;
    bool recoveryPending=false,recoveryScanned=false,crashNoted=false;
    QString recoveryNote,checkpointNote;
    // Rebuilding the list hashes every dump, so it is rebuilt only when the
    // store actually changed; the key is the entry names, sizes and times.
    QString checkpointListKey=QStringLiteral(" not scanned");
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

    QDockWidget *historyDock=nullptr;
    QListWidget *historyList=nullptr;
    QSpinBox *runCount=nullptr;
    QLabel *stateLabel=nullptr,*energyLabel=nullptr,*residualLabel=nullptr,*countsLabel=nullptr;
    QLabel *appliedModelLabel=nullptr,*designLifecycleChip=nullptr;
    QStringList recentModels;
private:
    bool layingOutDesignOverlays=false, designBrowserChoice=false;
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
    void buildActionMenus();
    QMap<QString,QAction *> registryActions;
    void recordHistory(const QString &command,const QString &origin);
    void finishHistory(const QString &outcome,const QString &boundary);
    void pumpStop();
    void noteRecent(const QString &path);
    void rebuildRecent();
    QMenu *recentMenu=nullptr;
    QList<QAction *> modelActions;
    QAction *stopAction=nullptr,*forceAction=nullptr;
    int historyPending=-1;
    bool stopRequest=false;
    QString lastSnapshotPath;
    bool closingEngine=false;
    QByteArray initialLayout;
    QFormLayout *inspectorForm=nullptr,*selectionForm=nullptr;
    quint64 elementPagesApplied=0;
    QMap<QString,QString> publishedParameters,pendingEdits;
    // Viewport wiring (phase 09).
    quint64 geometryShown=0,geometryGenerationShown=0;
    bool displayRequested=false,contextReported=false;
    void requestDisplay();
};
int verifyShell(Shell &shell, const QString &directory);

int verifyBridge(Shell &,Engine &,const QString &);
int verifyTankReference(Shell &,Engine &,const QString &);
int verifyLiveGeometry(Shell &,Engine &,const QString &);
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
int verifyDisplay(Shell &,Engine &,const QString &);
int verifySource(Shell &,Engine &,const QString &);
int verifyFiles(Shell &,Engine &,const QString &);
int verifyCheckpoints(Shell &,Engine &,const QString &);
int verifyAuthoring(Shell &,Engine &,const QString &,const QString &);
int verifyExpressions(Shell &,Engine &,const QString &,const QString &);
int verifyConstraints(Shell &,Engine &,const QString &,const QString &);
int verifyQuantities(Shell &,Engine &,const QString &,const QString &);
int verifyModelSettings(Shell &,Engine &,const QString &,const QString &);
int verifyPeriodic(Shell &,Engine &,const QString &,const QString &);
int verifySimplex(Shell &,Engine &,const QString &,const QString &);
int verifyPrograms(Shell &,Engine &,const QString &,const QString &);
int verifyControl(Shell &,Engine &,const QString &,const QString &);
int verifyProcedures(Shell &,Engine &,const QString &,const QString &);
int verifyRoundtrip(Shell &,Engine &,const QString &,const QString &);
int verifyIntegration(Shell &,Engine &,const QString &,const QString &);
int verifyAcceptance(Shell &,Engine &,const QString &,const QString &);
int verifyModelText(Shell &,Engine &,const QString &,const QString &);
int verifyBinding(Shell &,Engine &,const QString &,const QString &);
int verifyLexical(Shell &,Engine &,const QString &,const QString &);
int verifyAliases(Shell &,Engine &,const QString &,const QString &);
int verifyMacros(Shell &,Engine &,const QString &,const QString &);
int verifyInternals(Shell &,Engine &,const QString &,const QString &);
int verifySpecial(Shell &,Engine &,const QString &,const QString &);   // 21g
int verifyStrings(Shell &,Engine &,const QString &,const QString &);   // 21h
int verifyReferences(Shell &,Engine &,const QString &,const QString &);   // 21i
int verifyIntegrands(Shell &,Engine &,const QString &,const QString &);   // 21j
int verifyElementValues(Shell &,Engine &,const QString &,const QString &);   // 21k
int verifyElementFlags(Shell &,Engine &,const QString &,const QString &);    // 21l
int verifyAttributes(Shell &,Engine &,const QString &,const QString &);      // 21m
int verifyTolerances(Shell &,Engine &,const QString &,const QString &);      // 21n
int verifyEvolutionSettings(Shell &,Engine &,const QString &,const QString &);   // 21o
int verifyLegacyEnergies(Shell &,Engine &,const QString &,const QString &);   // 21q
int verifyPhysicalSettings(Shell &,Engine &,const QString &,const QString &);   // 21r
int verifyTorusDisplay(Shell &,Engine &,const QString &,const QString &);   // 21t1
int verifyViewTransforms(Shell &,Engine &,const QString &,const QString &);   // 21t2
int verifyMetricView(Shell &,Engine &,const QString &,const QString &);       // 21u
int verifySelectors(Shell &,Engine &,const QString &,const QString &);        // 21v
int verifyElementOps(Shell &,Engine &,const QString &,const QString &);       // 21w
int verifyVariables(Shell &,Engine &,const QString &,const QString &);        // 21x
int verifyArrays(Shell &,Engine &,const QString &,const QString &);           // 21x-arrays
int verifyTargets(Shell &,Engine &,const QString &,const QString &);          // 21x-targets
int verifyDefinitions(Shell &,Engine &,const QString &,const QString &);      // 21y
int verifyOutput(Shell &,Engine &,const QString &,const QString &);           // 21z
int verifyFileCommands(Shell &,Engine &,const QString &,const QString &);     // 21aa
int verifyStartupOptions(Shell &,Engine &,const QString &,const QString &);  // 21ad
int verifySession(Shell &,Engine &,const QString &,const QString &);         // 21ae
int verifySessionFiles(Shell &,Engine &,const QString &,const QString &);    // 21af
int verifyExternalIO(Shell &,Engine &,const QString &,const QString &);      // 21ag
int verifyDisplayEntry(Shell &,Engine &,const QString &,const QString &);    // 21ah
int verifyDisplayText(Shell &,Engine &,const QString &,const QString &);     // 21ah1
int verifyDisplayBackend(Shell &,Engine &,const QString &,const QString &);  // 21ah2
int verifyRuntimeCommands(Shell &,Engine &,const QString &,const QString &); // 21ac1
int verifyGeometryCalls(Shell &,Engine &,const QString &,const QString &);   // 21ac2
int verifyTransformDefinitions(Shell &,Engine &,const QString &,const QString &);   // 21ac3
int verifyQuantityMethods(Shell &,Engine &,const QString &,const QString &);     // 21p
int verifyWorkerCrash(Shell &,Engine &,const QString &);
int verifyStartupFailure(Shell &,Engine &,const QString &);

int verifyFluidPhysics(Shell &,Engine &,const QString &);
int verifyFluidGg(Shell &,Engine &,const QString &);
int verifyVaneProfiles(Shell &,Engine &,const QString &);
int verifyConsole(Shell &,Engine &,const QString &);    // D-221
int verifyFluidWalls(Shell &,Engine &,const QString &);
int verifyFluidMultiphase(Shell &,Engine &,const QString &);

int verifySection(Shell &,Engine &,const QString &);

int verifyChrome(Shell &,Engine &,const QString &);
int verifySketch(Shell &,Engine &,const QString &);
int verifySketchTools(Shell &, Engine &, const QString &);
int verifyDesignCommands(Shell &, Engine &, const QString &);
int verifyDesignInteraction(Shell &, Engine &, const QString &);
int verifyDesignSaveFollow(Shell &, Engine &, const QString &);
int verifyDesignLayout(Shell &,Engine &,const QString &);
int verifyVisualFixes(Shell &,Engine &,const QString &);
int verifyDesignStart(Shell &,Engine &,const QString &);
int verifyModelTree(Shell &,Engine &,const QString &);
int verifyFluidResults(Shell &,Engine &,const QString &);
int verifyFluidSweep(Shell &,Engine &,const QString &);
int verifyFluidVanes(Shell &,Engine &,const QString &);
int verifyDesignDatafile(Shell &, Engine &, const QString &);
