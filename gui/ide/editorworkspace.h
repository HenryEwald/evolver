#pragma once
// Editor workspace (D-238): the source-first IDE that replaces Author. Layout
// and object names follow planning/ide/2026-11-04-fe-ide-plan.md section 5.1
// and the approved mockup. This widget owns its documents and edits only
// text; anything that reaches the engine goes through the callbacks that
// Shell wires to Shell::dispatch (IDE-5).
#include "ide/documentstate.h"
#include "ide/fecompletion.h"
#include "ide/idenavigation.h"
#include "ide/projectindex.h"
#include "ide/fesearch.h"
#include "ide/ferename.h"
#include "ide/manualindex.h"
#include "ide/snippets.h"
#include "ide/problemsmodel.h"
#include "ide/runstate.h"
#include "theme.h"
#include "authoring/validation.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QPointer>
#include <QWidget>
#include <optional>
#include <functional>
#include <memory>

class QCheckBox;
class SettingsStore;
class QFileSystemModel;
class QSortFilterProxyModel;
class ElidedLabel;
class QLabel;
class QSplitter;
class QStackedWidget;
class QTabBar;
class QTabWidget;
class QToolButton;
class QTreeView;
class QListWidget;
class QMenu;
class QSaveFile;
class QSettings;
class QThread;
class QTimer;
class QUrl;
namespace Ide {

class FeEditor;
class FeIndex;
struct IndexView;
struct PreviewModel;
class OutlinePanel;
class BreadcrumbBar;
class CompletionPopup;
class StructureHelp;
class HoverCard;
class ReferencesPanel;
class PeekView;
class GoToBox;
class FindBar;
class SearchPanel;
class RenamePreview;
class ProblemsPanel;
class EngineOutputView;
class Minimap;

class EditorWorkspace : public QWidget {
public:
    explicit EditorWorkspace(QWidget *parent=nullptr);
    ~EditorWorkspace() override;

    QWidget *ribbon() const { return ribbonWidget; }    // shown in its own tool bar by Shell

    // Documents. `why` explains a refusal.
    bool openFile(const QString &path,QString *why=nullptr);
    bool openChosenFile(const QString &path,QString *why=nullptr);
    std::function<bool(const QString &path,QString *why)> openModelFile;
    void newDocument(const QString &text={},bool script=false,const QString &title={});
    bool save(int index,QString *why=nullptr);
    bool saveAs(int index,const QString &path,QString *why=nullptr);
    bool saveAll(QString *why=nullptr);
    bool closeDocument(int index);              // asks about unsaved changes
    bool confirmClose(int index);
    bool confirmCloseAll();                     // false: the user cancelled
    QStringList unsavedNames() const;
    int documentCount() const { return int(docs.size()); }
    int currentIndex() const;
    FeEditor *currentEditor() const;
    FeEditor *editorAt(int index) const;
    QString pathAt(int index) const;
    DocumentState *stateAt(int index);
    int indexOfPath(const QString &path) const;
    void setCurrent(int index);
    void settlePage();                          // D-316: pending refreshes run before the page is shown
    void checkDisk();                           // reload or keep a file changed outside
    void applyTheme(Theme::Scheme);
    // Task 12: the index of the document's current revision, or null while
    // one is being built (IDE-3b).
    const FeIndex *indexAt(int index) const;
    // Latency audit section 3: the worker's index of the open datafile at
    // `path` when its current text is exactly the bytes hashed by `sha`
    // (SHA-256), so a consumer of those bytes can share it; null otherwise.
    std::shared_ptr<const FeIndex> indexOfBytes(const QString &path,const QByteArray &sha) const;
    // D-261: the worker is still indexing the open datafile at `path`, whose
    // current text hashes to `sha`; indexOfBytes will share it once it lands.
    bool indexPending(const QString &path,const QByteArray &sha) const;
    // Called when an index build ends or its index is accepted.
    std::function<void()> indexSettled;
    void reindexNow(int index);                 // skips the 250 ms debounce
    // Task 14: writing help of a document, for the routes.
    CompletionPopup *completionPopup(int index) const;
    StructureHelp *structureHelp(int index) const;
    const QVector<SnippetDef> &snippetLibrary() const { return snippets; }
    void triggerCompletion(FeEditor *,bool explicitly);
    void insertSnippetById(const QString &id);   // at the caret, on its own line
    std::function<QJsonArray()> engineSymbols;   // published values.symbols (read and script slots)
    // Task 16: hover cards and F1. `openManual` lets verification routes
    // inspect the target before the internal manual opens.
    HoverCard *hoverCard(int index) const;
    void showHoverAt(FeEditor *,QPoint viewportPoint);
    const ManualIndex &manualIndex();
    bool openManualAtCaret();                   // F1
    std::function<void(const QUrl &)> openManual;
    // Task 18: definitions, references, peek, Back and Forward, bookmarks
    // (plan 5.2 and 5.3, card K).
    bool goToDefinition(FeEditor *,int line,int column);         // F12, Ctrl+click
    bool findReferences(FeEditor *,int line,int column);         // Shift+F12
    bool peekDefinition(FeEditor *,int line,int column);         // Alt+F12
    bool jumpTo(const QString &path,int line,int column);        // records Back
    bool goBack();                                               // Alt+Left
    bool goForward();                                            // Alt+Right
    void toggleBookmark(FeEditor *,int line);                    // Ctrl+F2, marker column
    ReferencesPanel *referencesPanel() const { return references; }
    PeekView *peekView(int index) const;
    QListWidget *bookmarkList() const { return bookmarks; }
    // Task 19: Go to anything (card H). `actionTitles` lists the registry's
    // actions for ">" and `runAction` opens one; Shell sets both.
    void openGoTo(const QString &prefix,bool projectScope=false);
    GoToBox *goToBox() const { return gotoBox; }
    bool projectIndexReady() const { return !projectIndex.pending; }
    std::function<QVector<QPair<QString,QString>>()> actionTitles;   // (id, title)
    std::function<void(const QString &id)> runAction;
    // Task 20: find and replace in the file (Ctrl+F, Ctrl+H) and the project
    // (Ctrl+Shift+F, Ctrl+Shift+H), card G.
    FindBar *findBar() const { return finder; }
    SearchPanel *searchPanel() const { return projectSearch; }
    void openFind(bool replace);
    void openProjectSearch(bool replace);
    // Asks first; the number replaced. F2: refuses an incomplete search (FIX-095)
    // and any file whose text changed since the preview, before changing anything.
    int replaceInProject(const QVector<FileMatches> &,const SearchManifest *covered=nullptr);
    // F2 (FIX-082): Replace all, Rename and Renumber commit here. Every file is
    // checked first; one stale, duplicate or unwritable file refuses the batch.
    ProjectEditReport commitProjectEdits(const QVector<ProjectEdit> &);
    // Routes replace the closed-file writer to fail one commit on purpose (F2).
    std::function<qint64(QSaveFile &,const QByteArray &)> projectWriter;
    // Task 21: F2 renames the symbol or renumbers the element at the caret;
    // Renumber relabels the section 1..N. Both preview first (IDE-7).
    bool renameAtCaret();
    bool renumberSectionAtCaret();
    RenamePreview *renamePreview() const { return renamer; }
    // `baseline` holds the texts the plan was made from, by path (F2).
    bool applyRenamePlan(const RenamePlan &,const QString &path,const QHash<QString,QString> &baseline);
    // Task 24 (plan 5.7, IDE-5): local checks run with the index; the preview
    // engine checks the bytes 1200 ms after the last edit, on save and on
    // Validate (Ctrl+Shift+V), in a throwaway engine, never the session.
    ProblemsPanel *problemsPanel() const { return problems; }
    EngineOutputView *engineOutput() const { return engineText; }
    QVector<Problem> problemsAt(int index) const;          // merged, unfiltered
    void validateNow(int index);
    bool previewRunning(int index) const;
    PreviewOutcome previewOutcome(int index) const;        // of the current text, else ran=false
    bool applyFix(int index,const Problem &,int fix);      // a fix without edits opens Engine output
    bool quickFixAtCaret();                                 // Ctrl+.
    // D-297 Task 24: opens the fix guide for a problem's message; empty when
    // there is none. Problems and Ctrl+. list it.
    std::function<std::function<void()>(const QString &message)> fixGuide;
    // Session diagnostics from Shell's engine; kept for the document whose
    // path the engine named (source_file).
    void sessionDiagnostic(const QString &severity,const QString &code,const QString &text,const QString &sourceFile,int line);
    void clearSessionDiagnostics(const QString &path);
    std::function<QString()> engineExecutable;              // the session engine's executable
    std::function<void(const QPoint &,QMenu *)> showMenu;   // tests replace QMenu::exec
    // Task 25 (card F): Shift+Alt+F formats the document, Ctrl+K Ctrl+F the
    // selected lines; one undo step, refused when the tokens would change.
    bool formatDocument(int index,bool selection,QString *why=nullptr);
    // Task 27 (plan IDE-5, IDE-6, 5.8, card J): Apply and runs. Shell fills
    // the session view from its engine and sends through its own load and
    // Shell::dispatch(text, "editor"); this widget never talks to the engine.
    struct SessionView {
        bool engine=false;          // a session engine process that has not ended
        bool canLoad=false;         // at READY_MAIN or the startup file-name prompt
        bool canRun=false;          // at READY_MAIN with a model
        bool busy=false, haveState=false, modelPresent=false;
        quint64 engineId=0, generation=0, revision=0;
        int loadRow=-1;
        QString loadOutcome;
        quint64 loadGeneration=0;
        QString loadedPath;
        QByteArray loadedSha;       // D-244 stage 5: SHA-256 of the bytes the live model was loaded from
        QJsonArray breakpoints;     // Task 28: values.breakpoints as published
        QString prompt;             // the engine's prompt text ("Debug (...)" at a breakpoint)
        QJsonArray parameters, bodies;   // Task 29: values.parameters and values.bodies as published
    };
    std::function<SessionView()> session;
    std::function<bool(const QString &path,QString *why)> applyPath;
    std::function<bool(const QString &command)> runCommand;
    using CommandDone=std::function<void(bool)>;
    std::function<bool(const QString &,CommandDone)> trackedCommand;
    std::function<void()> stopRun;
    void sessionChanged();                      // Shell: each published state and command end
    RunState runStateAt(int index,int line=-1) const;
    int selectionLine(int index) const;         // first line Run selection would send
    RunAvailability availability(int index,RunAction,const QString &procedure={},int line=-1) const;
    bool inSync(int index) const;
    bool applyDocument(int index,QString *why=nullptr,QByteArray *submittedSha=nullptr,QString next={});                         // F5
    // D-244 stage 5: the tab row states how the current document stands
    // against the live model ("Applied source", "Changed since apply",
    // "Different live model: cube.fe", or why the live source cannot be
    // opened), offers Open live source, and for a datafile Apply and open
    // Evolve, which Shell runs through applyDocument.
    std::function<bool(QString *why)> applyAndOpen;
    void setHandoff(bool pending,const QString &message);
    QString liveRelationText() const;
    bool openLiveSource(QString *why=nullptr);
    void refreshLiveRelation();
    bool runProcedure(int index,const QString &name,QString *why=nullptr);     // Ctrl+F5, ▶
    bool runSelection(int index,QString *why=nullptr);                         // Ctrl+Enter
    bool runScript(int index,QString *why=nullptr,QString next={});
    QString procedureAt(int index,int line) const;          // the procedure defined on that line
    QVector<int> runLines(int index) const;                 // lines that get ▶
    void openRunMenu(int index,int line);                   // ▶ click (card J)
    void setConsoleWidget(QWidget *);                       // the session console, borrowed from Shell
    QWidget *takeConsoleWidget();                           // gives it back
    void showConsole();                                     // QA-022: brings the Console tab forward
    // Task 28 (plan 5.8, protocol 21ax): F9 and Ctrl+click in the marker
    // column toggle the engine's `breakpoint <procedure> <line>`; markers
    // come from values.breakpoints. At the Debug prompt the Console takes
    // focus and Continue, Step and Abort send the registry's prompt replies.
    bool breakpointTarget(int index,int line,QString *procedure,int *fileLine,QString *why) const;
    bool toggleBreakpoint(int index,int line,QString *why=nullptr);
    bool atDebugPrompt() const;
    std::function<bool(const QString &actionId)> runActionId;               // Shell::runAction(id, {}, "editor")
    std::function<QString(const QString &actionId)> actionUnavailable;      // empty, or the published reason
    // Task 29 (plan IDE-6, section 6 items 3, 5 and 8; legend 6 and 13):
    // session hints, the preview and the inspector. Elements are named by
    // keys "vertex:6", "edge:10", "face:2", "body:1" (the datafile labels).
    QString elementKeyAt(int index,int line) const;          // the element row on that line, or empty
    // The row of an element key, or the declaration of a PreviewModel key.
    bool moveCaretToElement(const QString &path,const QString &key);
    bool moveCaretToKey(int index,const QString &key);      // a preview click
    // D-312: the un-evolved model of the document's last valid text, and a
    // number that is that document's own while the workspace lives.
    std::shared_ptr<const PreviewModel> previewModel(int index) const;
    quint64 previewSerial(int index) const;
    void setPreviewWidget(QWidget *);                       // Shell's preview view
    QString previewCaption() const;
    QString previewElementKey() const;
    bool showPreviewVertexNumbers() const;

    std::function<void()> caretElement;  // Shell highlights it in the preview
    std::function<void(const QString &key)> selectInExplore;
    std::function<QString(const QString &key)> sessionDetail;   // the binding's word on that element


    // Task 32 (plan 5.1, IDE-9): the minimap, View › Split (a second view of
    // the current document, SCI_SETDOCPOINTER) and large-file mode.
    Minimap *minimapWidget() const { return minimap; }
    FeEditor *splitEditor() const { return splitView; }
    bool splitShown() const;
    void setSplit(bool on);
    void setMinimapShown(bool on);
    bool minimapShownSetting() const { return minimapWanted; }   // D-275 Task 11
    // D-242 Task 6: the math view mode, "off", "preview" or "edit" (QSettings
    // `ide/math`), applied to every editor and the split view alike.
    void setMathMode(const QString &key);
    QString mathModeKey() const { return mathKey; }
    // D-242 Task 9: the math keys live in appSettings() (QSettings::defaultFormat()),
    // as the theme does; a verification route neither reads nor writes them
    // unless it names its own INI file here.
    void setMathSettingsFile(const QString &iniPath) { mathStoreFile=iniPath; }
    // D-275 Task 11: Shell's store owns ide/minimap and ide/math. Attaching
    // copies this workspace's current choices into it without history.
    void attachSettings(SettingsStore *store);
    bool largeFileMode(int index) const { return largeFile(index); }
    void refreshOutline(int index);             // runs the index now, also in large-file mode

    std::function<void(const QString &)> statusMessage;
    std::function<bool(const QString &question)> askYesNo;     // tests replace the dialog
    std::function<void()> openAppearance;                      // Shell: Preferences > Appearance
    std::function<void(QWidget *)> openPageSettings;           // D-275 Task 23: the Editor settings popover
    // The activity bar: "Files", "Outline", "Bookmarks" show and focus that
    // side pane (a second click on the current one hides the side panel);
    // "Search" opens project search; "Settings" opens the editor options menu.
    void activate(const QString &name,bool toggle=true);
    void openSettingsMenu(QWidget *anchor);       // FIX-014: ideSettingsMenu beside anchor
    void revealPanel(const QString &object);

protected:
    void resizeEvent(QResizeEvent *) override;
    bool eventFilter(QObject *,QEvent *) override;
    void showEvent(QShowEvent *) override;

private:
    // D-260: sessionChanged runs the pending Apply and queued commands every
    // time, and presents the session (live relation, breakpoints, hints,
    // Inspector, status, ribbon) once per changed input set, while shown.
    QString sessionInputs(const SessionView &) const;
    void presentSession(bool force);
    QString sessionPresented;
    bool sessionStale=true;
    // D-260: one status pass computes the caret's run state once; the text
    // and session cannot change inside the pass. Valid only while set.
    struct RunStateMemo { int index=-1, line=-1; RunState state; };
    mutable std::optional<RunStateMemo> runStateMemo;
    int runLine=-1;                             // the line Run sel. was last refreshed for
    struct Doc {
        FeEditor *editor=nullptr;
        DocumentState state;
        QString title;           // untitled name
        bool untitled=false;
        std::shared_ptr<const FeIndex> index;    // last result that matched its revision
        std::shared_ptr<const IndexView> view;   // D-261: built with `index` on the worker
        // D-261: one index build per document at a time, and at most one
        // queued behind it for the text as it is when the build finishes.
        bool indexRunning=false, indexQueued=false;
        QTimer *indexTimer=nullptr;
        CompletionPopup *popup=nullptr;
        StructureHelp *structure=nullptr;
        HoverCard *hover=nullptr;
        PeekView *peek=nullptr;                // created on the first Alt+F12
        int structureDismissed=-1;             // header line of a block the user closed with Esc
        CompletionContext completion{};
        std::shared_ptr<const QVector<LintIssue>> lint;   // with `index`, same revision
        QTimer *previewTimer=nullptr;
        QPointer<QObject> preview;                         // the running DisposableValidation
        quint64 previewRevision=0;                         // of the running or last outcome
        QElapsedTimer previewClock;
        PreviewOutcome previewResult;
        QByteArray previewOut, previewErr;
        // D-312: what the accepted check read, until the index of the same
        // revision is there to join it.
        std::shared_ptr<const Authoring::ValidationResult::Model> collected;
        quint64 collectedRevision=0;
        std::shared_ptr<const PreviewModel> model;
        quint64 modelSerial=0;
        QVector<EngineMessage> session;
        QVector<Problem> merged;                           // what Problems and the squiggles show
        // Task 27: an Apply or Run script waiting for the session to answer,
        // and what to run once it has (Apply, then run).
        struct Pending {
            quint64 read=0, session=0, generation=0, revision=0;
            int loadRow=-1;
            QByteArray sha;
            QString path,next;
            bool applying() const { return session && !read; }
        } pending;
        quint64 appliedEngine=0;
        // SHA-256 of toBytes(editor text), kept for one revision. The session
        // refresh compares it with the saved and applied hashes many times a
        // second; recomputing it each time stalls on a large file.
        mutable quint64 shaRevision=~quint64(0);
        mutable QByteArray shaOfText;
    };
    QByteArray textSha(int index) const;
    QVector<Doc> docs;
    QWidget *ribbonWidget=nullptr;
    QTabBar *tabs=nullptr;
    QStackedWidget *pages=nullptr;
    BreadcrumbBar *crumbBar=nullptr;
    ::ElidedLabel *liveRelation=nullptr;
    QToolButton *openLiveButton=nullptr,*applyOpenButton=nullptr;
    QTimer *liveTimer=nullptr;
    // D-316: a change of document moves only the editor area.
    void showDocument(int index);
    void changeDocument(int index);
    int shownDocument=-1;
    bool opening=false;
    void applySplit(bool on);
    bool handoffPending=false;
    QString handoffNote;
    QTreeView *projectTree=nullptr;
    QSplitter *mainSplit=nullptr, *sideSplit=nullptr;
    QHash<QString,QToolButton *> activityButtons;
    QMenu *settingsMenu=nullptr;
    QFileSystemModel *projectModel=nullptr;
    QSortFilterProxyModel *projectFilter=nullptr;   // critique F9: hides generated run folders
    OutlinePanel *outline=nullptr;
    QListWidget *bookmarks=nullptr;
    QTabWidget *bottom=nullptr;
    QHash<QString,QLabel *> status;
    QHash<QString,QToolButton *> ribbonButtons;
    struct RibbonView { QWidget *expanded; QToolButton *folded; QLabel *caption; };
    QVector<RibbonView> ribbonViews;            // QA-004: a group and its folded menu button
    void relayoutRibbon();
    int untitledCount=0;
    Theme::Scheme scheme;
    QVector<QPointer<QThread>> indexThreads;
    QVector<SnippetDef> snippets;
    ManualIndex manual; bool manualLoaded=false, manualStarted=false;
    void manualIndexStep();               // FIX-151: one manual file per event-loop turn
    QTimer *hoverTimer=nullptr, *hoverHideTimer=nullptr;
    QPointer<FeEditor> hoverEditor; QPoint hoverPoint;
    ReferencesPanel *references=nullptr;
    LocationStack history;
    GoToBox *gotoBox=nullptr;
    FindBar *finder=nullptr;
    SearchPanel *projectSearch=nullptr;
    RenamePreview *renamer=nullptr;
    QVector<SearchFile> searchFiles(const QString &filter,SearchManifest *covered=nullptr);
    int documentFor(const QString &pathOrTitle) const;   // an untitled document by its title
    ProjectIndex projectIndex;
    QPointer<QThread> projectWorker;
    GoToSources goToSources(bool projectScope);
    void refreshProjectIndex();
    void goToChosen(const GoToCandidate &);

    Location here() const;
    std::shared_ptr<const FeIndex> indexOrBuild(int index) const;   // the current index, else a fresh one
    QString resolveInclude(int index,const QString &spelling) const;
    void saveBookmarks(int index);
    void restoreBookmarks(int index,const QVector<Bookmark> &);
    QVector<Bookmark> currentBookmarks(int index) const;
    void refreshBookmarkList();

    void buildRibbon();
    QWidget *buildSide();
    QWidget *buildCentre();
    QWidget *buildRight();
    QWidget *buildStatus();
    void adopt(Doc doc);
    void refreshTitle(int index);
    void refreshStatus();
    void setProjectRoot(const QString &folder);
    void rememberRecent(const QString &path);
    void ribbonAction(const QString &id);
    bool confirm(const QString &question);
    int indexOfEditor(const FeEditor *) const;
    void runIndex(FeEditor *);
    void indexReady(FeEditor *,std::shared_ptr<const FeIndex>,std::shared_ptr<const QVector<LintIssue>>);
    void viewReady(FeEditor *,std::shared_ptr<const IndexView>);
    void applyView(int index);                  // D-261: spans, fold summaries and outline of the index
    ProblemsPanel *problems=nullptr;
    EngineOutputView *engineText=nullptr;
    QWidget *consolePage=nullptr;                  // Task 27: the Console tab, hosting Shell's console
    QPointer<QWidget> borrowedConsole;
    SessionView sessionNow() const { return session?session():SessionView{}; }
    quint64 nextRead=0;
    void finishPending(int index,const SessionView &,quint64 read=0);
    void refreshRunButtons();                      // the Run group follows plan 5.8
    quint64 queueSession=0,queueGeneration=0,queueRevision=0;
    bool breakpointInFlight=false;
    QPointer<FeEditor> queueEditor;
    QStringList commandQueue;                      // Task 28: sent one at a time when the session is ready
    QWidget *debugBar=nullptr;                     // Continue, Step, Abort, Where am I
    QWidget *previewPage=nullptr, *inspectorPage=nullptr;   // Task 29
    QLabel *previewLabel=nullptr, *inspectorText=nullptr;
    QCheckBox *vertexNumbers=nullptr;
    QToolButton *reverseButton=nullptr, *exploreButton=nullptr;
    QString caretKey;                              // the element the caret is on
    void refreshSessionHints(int index);
    void refreshInspector();
    void pumpCommands();
    void refreshBreakpoints();
    bool largeFile(int index) const;               // IDE-9 thresholds
    Minimap *minimap=nullptr;                      // Task 32
    bool minimapWanted=true;                       // QA-027: the View > Minimap choice
    FeEditor *splitView=nullptr;                   // created on the first Split
    QWidget *splitHost=nullptr;
    QString mathKey;                               // D-242 Task 6: the current math view mode
    QString mathLast=QStringLiteral("edit");       // Task 9: the last mode on, when there is no store
    SettingsStore *settingsStore=nullptr;            // D-275 Task 11: Shell's store, or none
    QString mathStoreFile;                         // Task 9: a route's INI file, or empty
    std::unique_ptr<QSettings> mathStore() const;  // null while verifying without a file
    QMenu *mathMenu=nullptr;                       // the View › Math drop-down (ideMathMode)
    void attachSplit();                            // shows the current document in the split view
    void startPreview(int index,bool forced);
    void buildPreviewModel(int index);
    quint64 modelSerials=0;
    void previewFinished(FeEditor *,quint64 revision,const PreviewOutcome &,const QByteArray &out,const QByteArray &err);
    void refreshProblems(int index);               // Problems, squiggles, status
    void showIndex(int index);                  // semantic styles, fold summaries, outline
    void refreshCrumbs();
    void moveCaret(int line,int column);
    void attachWritingHelp(int index);
    void acceptCompletion(FeEditor *,const CompletionItem &);
    void refreshStructure(FeEditor *,bool explicitly);
    QStringList fileCandidates(int index) const;
    QString completionDoc(const CompletionItem &) const;
};

}
