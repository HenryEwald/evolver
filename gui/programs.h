#pragma once
// V09 - the visual program editor: an ordered top-level block of operation,
// assignment and report blocks over named variables.  V10 adds nested
// control flow (compound and repeated blocks, if/else, while, do-while, for,
// foreach, break, continue) and element blocks (set/unset, element attribute
// assignment, element operations) over element generators.
//
// The program is an author document (Authoring::ProgramEditor) with its own
// history, never engine state.  Operation blocks are filled in with the same
// generated registry forms the menus use (ActionForm in block mode);
// expressions come from the V06 builder or checked typed text.  Nothing here
// evaluates a block: Check runs the whole emitted program as the read section
// of a datafile in a disposable engine, and Run hands the whole emitted `.cmd`
// file to the active simulation with the registry's `read` action, so the
// Evolver interpreter executes it exactly as the CLI would.
//
// The block list shows the tree in execution order, one row per block, with
// its label ("3", "3.2", "3.else.1", "4.init") and indentation.  New blocks
// go after the selected one, inside it or into its else branch.
//
// V11 adds procedure and function definition blocks (a name, typed
// parameters, a function's return type; the body is the block's inner
// blocks), local variable, array definition, return and procedure call
// blocks, array-element assignment, and a callable browser listing the
// program's procedures, functions and arrays, the engine's published
// callables (state `symbols`) and the math functions.  A procedure is
// called with a call block; a function or array element is placed into the
// Expression builder with one gesture.
//
// V12 makes the program text editable next to the blocks (D-075).  Apply
// reads the text into blocks as one Program history entry, keeping the exact
// bytes; a visual edit then rewrites only the bytes of the blocks it changed.
// While typed text is not applied, or is invalid, the text stays exactly as
// typed, its problems are listed, and the blocks show the last valid program
// read-only.  Valid built-in syntax without a visual editor is a block kept
// as written, labelled with its coverage row.  Command definitions
// (`name := { ... }`, `x :::= { ... }`) are blocks, and a procedure or
// function defined twice is a redefinition of one entity.
// 21y adds prototype choices and a permanent-command choice. The call
// picker offers both spellings for an engine-published zero-argument symbol.
// 21aa adds file, exec, report, graphics menu and subcommand kinds, a
// redirection for every command kind that takes one, an insertion slot for
// backquoted commands before an assignment's value, and the model origin
// update after a Run whose load block ran.
#include "authoring/programdocument.h"
#include "engine.h"

#include <QWidget>
#include <memory>

class ActionForm;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTemporaryDir;
class QTimer;
class QTreeWidget;
class Shell;
namespace Authoring { class DisposableValidation; struct ValidationResult; }

class ProgramPanel : public QWidget
{
public:
    ProgramPanel(Shell *shell,QWidget *parent=nullptr);
    ~ProgramPanel() override;

    Authoring::ProgramEditor editor;
    void refresh();

    // The block currently selected in the list, or empty.
    Authoring::AuthorId selectedBlock() const;
    // 21i: the element names in scope where the next block goes (the named
    // foreach blocks around the insertion point, outermost first), as the
    // expression builder's element scopes.
    QVector<QPair<QString,QString>> builderScopes() const;
    void selectBlock(const Authoring::AuthorId &id);
    // 21ax: the procedure and file line of the selected block in the file the
    // last Run read, for breakpoint; false with `why` set otherwise.
    bool breakpointTarget(QString *procedure,int *line,QString *why) const;
    QPushButton *breakpointButton=nullptr,*unsetBreakpointButton=nullptr,*unsetAllBreakpoints=nullptr,
                *exprintButton=nullptr,*debugStep=nullptr,*debugContinue=nullptr,*debugAbort=nullptr,
                *debugWhereami=nullptr,*debugCall=nullptr;
    QLabel *debugStatus=nullptr;
    void updateDebugStatus();
    QString debugNote; // the last refusal of a Debugging control
    // The block the form fields describe.  Empty with `why` set when the
    // fields are not a block yet.
    std::optional<Authoring::Statement> formStatement(QString *why);
    // Show a block in the form fields.
    void loadForm(const Authoring::Statement &statement);
    // Open the registry form of the chosen action for this block.
    ActionForm *editActionArguments();

    bool saveProgram(const QString &path,QString *why);
    bool openProgram(const QString &path,QString *why);
    // V12: open a .cmd file's text as a new program (history starts here).
    bool openCommandFile(const QString &path,QString *why);
    // V12: the loaded datafile's read section as a new program.
    bool importReadSection(QString *why);
    // V12: the text pane.  `applyText` reads the typed text into blocks (one
    // history entry); invalid text is kept and nothing else changes.
    bool applyText(QString *why);
    void discardText();
    bool formatText(QString *why);
    // The typed text differs from the program's text.
    bool textPending() const;
    // The typed text, as bytes (the program's newline style kept).
    QByteArray typedText() const;
    // Re-read the typed text for its state and problems; no history entry.
    void parseTypedText();
    QList<Authoring::SourceDiagnostic> textDiagnostics;
    bool typedValid=true;
    int typedOpaque=0;
    bool exportCommandFile(const QString &path,QString *why);
    // The model the program is checked against: the loaded datafile's bytes
    // or the Author model document's canonical emission.
    QByteArray checkModelSource(QString *why) const;
    bool exportDatafile(const QString &path,QString *why);
    void checkProgram();
    bool runProgram(QString *why);

    // Engine diagnostics from the active simulation; those naming the file
    // a Run wrote are mapped to their block.
    void engineDiagnostic(const Engine::Diagnostic &diagnostic);

    struct MappedDiagnostic {
        QString origin;              // "run", "check" or "call" (V13: a typed command ran program code)
        QString code,text,file;
        int line=0;
        int textLine=0;              // V13: the line in the program's text, 0 when outside it
        Authoring::ProgramLocation location;
    };
    QList<MappedDiagnostic> mapped;
    // V13: select the diagnostic's block and its line in the text pane.
    void navigate(const MappedDiagnostic &diagnostic);

    // ---- V13: author/run integration ----------------------------------------
    // Run is one whole-program `read` of the program's exact text (D-074/75);
    // it never dispatches blocks one at a time.  Each Run is remembered with
    // the history record that sent it and the bytes it read, so a session
    // save can name the program file instead of a private temporary path.
    // 21aa: `generation` is the model generation the Run started on; a load
    // block that ran changes it, and the model origin follows (noteRunLoad).
    struct ProgramRun { int record=-1; QByteArray bytes; QString outcome,checkpoint; quint64 generation=0; };
    void noteRunLoad(const ProgramRun &run);
    QList<ProgramRun> runs;
    bool runPending() const { return !runs.isEmpty() && runs.last().outcome.isEmpty() && runs.last().record>=0; }
    // Stop the running program: the toolbar's cooperative Stop.  While a
    // command file runs, the engine ends it at the next iteration boundary
    // and abandons the rest of the file (engine error 2073, D-076).
    bool stopProgram(QString *why);
    // Called with every completed execution (after History records it).
    void commandFinished(const QString &outcome,const QString &boundary);
    // Called on every workflow update: a Run waiting on its pre-run
    // checkpoint proceeds, or is refused, here.
    void pump();
    bool awaitingCheckpoint=false;
    bool checkpointRunQueued=false;
    QString pendingRunCheckpoint;      // the manifest the pending Run waits for
    QString lastRunCheckpoint;         // the valid checkpoint taken before the last Run
    bool restorePreRun(QString *why);

    // The explicit transitions, in words: which model the simulation holds and
    // whether it is the Author document as it is now, whether this program
    // has unsaved changes, and what the last Run did.
    QString transitionText() const;
    // Refuse to replace a program with unsaved changes unless the user says
    // to discard them.
    bool keepUnsavedProgram(const QString &replacing);

    // History to program: the commands of History records, appended to the
    // program's text as one Program history entry.  A record is skipped, and
    // named in `skipped`, when it is not a command a program can repeat: an
    // error or a stopped command, a model load, a program Run, a checkpoint,
    // an answer to a prompt, a camera commit or a file export.
    static QString historySkipReason(const QString &command,const QString &origin,const QString &outcome);
    QList<int> historySinceModel() const;
    bool importHistory(const QList<int> &records,QString *why,QStringList *skipped=nullptr);

    // Save the session for the plain CLI: <base>.fe (the model the simulation
    // loaded, byte for byte), <base>.cmd (the program's text) and
    // <base>-session.cmd (every command sent since that model was loaded,
    // with each program Run naming <base>.cmd, or a <base>-run-N.cmd holding
    // what an earlier Run read).  Refused when the simulation holds a
    // snapshot: an evolved surface is not a generator, and nothing is
    // reconstructed from it.  Existing files are replaced only with `overwrite`.
    bool saveForCli(const QString &directory,const QString &base,bool overwrite,QString *why,
                    QStringList *written=nullptr);
    QString lastSessionScript;

    // The last Run: the exact emission written, where, and the engine's
    // stdout offset at dispatch.
    Authoring::ProgramEmission runEmission;
    QString runPath;
    qsizetype runStdoutStart=-1;
    quint64 runExecution=0;
    // The last Check.
    Authoring::DisposableValidation *validation=nullptr;
    Authoring::ProgramEmission checkEmission;
    QByteArray checkDatafile;
    bool checkFinished=false,checkAccepted=false;
    QByteArray checkStdout;
    QString checkFailure;

    QListWidget *blocks=nullptr,*problems=nullptr,*sourceMap=nullptr;
    QTableWidget *variables=nullptr;
    QComboBox *blockKind=nullptr,*actionChoice=nullptr,*variableName=nullptr,*assignOperator=nullptr,
              *checkModel=nullptr;
    QPushButton *variableManual=nullptr;
    QString variableManualUrl() const;
    // 21x-targets: an assignment's target is a program variable or a named
    // attribute (a quantity's target/modulus/tolerance/volconst, a method
    // instance's modulus, a variable's pdelta/pscale), picked from the
    // owners the engine and model declare.
    QComboBox *assignTarget=nullptr,*targetOwner=nullptr,*targetAttribute=nullptr;
    QString targetOwnerKind() const;
    QLineEdit *expression=nullptr,*format=nullptr,*renameTo=nullptr;
    QPlainTextEdit *values=nullptr,*sourceView=nullptr;
    QLabel *status=nullptr,*actionPreview=nullptr,*runStatus=nullptr,*history=nullptr,*textState=nullptr;
    QPushButton *applyTextButton=nullptr,*discardTextButton=nullptr,*formatButton=nullptr,*openText=nullptr,
                *readSectionButton=nullptr;
    QWidget *formBox=nullptr;
    QPushButton *addBlock=nullptr,*updateBlock=nullptr,*deleteBlock=nullptr,*moveUp=nullptr,*moveDown=nullptr,
                *editAction=nullptr,*expressionFromBuilder=nullptr,*valueFromBuilder=nullptr,
                *undo=nullptr,*redo=nullptr,*newProgram=nullptr,*renameVariable=nullptr,
                *check=nullptr,*run=nullptr;
    // V10 widgets.
    QComboBox *insertWhere=nullptr;          // after, inside (body/then), else
    QPushButton *indentBlock=nullptr,*outdentBlock=nullptr,*renameElement=nullptr,
                *conditionFromBuilder=nullptr,*whereFromBuilder=nullptr;
    QLabel *conditionLabel=nullptr,*nestingHelp=nullptr;
    QLineEdit *condition=nullptr,*forInit=nullptr,*forStep=nullptr,
              *selectorIndex=nullptr,*selectorBinding=nullptr,*selectorWhere=nullptr;
    QCheckBox *hasElse=nullptr;
    QComboBox *selectorElement=nullptr,*selectorSource=nullptr,*selectorParent=nullptr,
              *elementVerb=nullptr,*elementAttribute=nullptr,*setMode=nullptr;
    QSpinBox *levels=nullptr;
    ActionForm *actionForm=nullptr;
    // 21v: the steps of a path selector (element combo, index text).
    QTableWidget *selectorSteps=nullptr;
    QPushButton *addStep=nullptr,*removeStep=nullptr,*selectorManual=nullptr;
    QString selectorManualUrl() const;   // commands.htm#generators or #histogram
    void addPathStep(const QString &element={},const QString &index={});
    QVector<Authoring::SelectorStep> pathSteps() const;
    // 21w: an extra attribute's name, an attribute's indexes (one expression
    // per line), the quantity, method instance or parameter a block names,
    // fix/unfix of a named quantity, and the attribute's manual section.
    QComboBox *extraAttribute=nullptr,*memberName=nullptr,*fixMode=nullptr;
    QPlainTextEdit *attributeIndexes=nullptr;
    QPushButton *attributeManual=nullptr;
    QString attributeManualUrl() const;   // commands.htm#set/#unset/#fix, elements.htm#extra attributes
    QString chosenAttribute() const;      // the attribute the form names (an extra attribute's name)
    // 21z: where a print or printf block's output goes (the transcript, a
    // file appended >> or overwritten >>>, or a shell command |), the file
    // or command as plain text or as a string expression, quit's spelling,
    // the measured effect of abort and quit, and the block's manual section.
    QComboBox *outputTo=nullptr,*outputTargetKind=nullptr,*quitSpelling=nullptr;
    QLineEdit *outputTarget=nullptr;
    QPushButton *outputTargetFromBuilder=nullptr,*outputManual=nullptr;
    QLabel *flowRule=nullptr;
    QString outputManualUrl();      // commands.htm#print/#printf/#errprintf/..., misc.htm#eprint
    // 21aa: the file or system command and its file, directory or command
    // text; the report and its constraint, boundary, quantity or method
    // instance; the graphics menu's choice and answers; the block's measured
    // effect and manual section (commands.htm#read, ..., single.htm#P,
    // syntax.htm#backquote).
    QComboBox *fileVerb=nullptr,*fileArgumentKind=nullptr,*reportVerb=nullptr,*menuChoice=nullptr,
              *menuGrid=nullptr,*menuColors=nullptr,*menuLabels=nullptr;
    QLineEdit *fileArgument=nullptr,*reportArgument=nullptr,*menuFile=nullptr;
    QPushButton *fileArgumentFromBuilder=nullptr,*fileManual=nullptr;
    QLabel *fileRule=nullptr;
    QString fileManualUrl();
    // 21ac1: a runtime command form (g, U, r N, recalc, quiet, ...) and
    // quiet's on/off; the repeat count of U and r is the condition field.
    QComboBox *runtimeVerb=nullptr,*runtimeState=nullptr;

    QMap<QString,QString> actionArguments;   // the operation block being edited

    // V13 widgets.
    QLabel *transitions=nullptr;
    QPushButton *applyModel=nullptr,*stop=nullptr,*restoreCheckpoint=nullptr,*importHistoryButton=nullptr,
                *importSelectedHistory=nullptr,*saveCli=nullptr;
    QCheckBox *checkpointFirst=nullptr;

    // V11 widgets.
    QLineEdit *callableName=nullptr,*parameterName=nullptr;
    QComboBox *dataType=nullptr,*parameterType=nullptr,*callTarget=nullptr,*declarationElement=nullptr;
    QListWidget *parameterList=nullptr;
    QPushButton *addParameter=nullptr,*removeParameter=nullptr,*argumentFromBuilder=nullptr,
                *callSelected=nullptr,*useInBuilder=nullptr,*goToDefinition=nullptr;
    QPlainTextEdit *dimensions=nullptr,*indices=nullptr,*callArguments=nullptr,*localNames=nullptr;
    QTreeWidget *callables=nullptr;
    // The parameters the form describes, as (name, type).
    QVector<QPair<QString,QString>> formParameters;
    // The name the form gives a block: the assigned or declared variable,
    // the array, or the procedure or function.
    QString formName() const;
    // Refresh the call target choices and the callable browser.
    void refreshCallables();
    // Browser entries are keys: "program:<AuthorId>", "array:<name>:<dims>",
    // "engine:<kind>:<name>:<argument count>" or "math:<name>".
    bool selectCallable(const QString &key);
    bool callSelectedCallable(QString *why);
    bool useSelectedInBuilder(QString *why);

private:
    Shell *shell;
    bool refreshing=false;
    QString shownText;                       // what the text pane was last filled with
    QTimer *parseTimer=nullptr;
    QVector<Authoring::AuthorId> rowIds;     // block list row -> block
    std::unique_ptr<QTemporaryDir> runDirectory;
    void updateFormVisibility();
    void showParameters();
    void refreshTargetOwners();
    void refreshTargetAttributes();
    QVector<Authoring::EngineSymbol> engineSymbols() const;
    void updateActionPreview();
    void updateButtons();
    void checkFinishedWith(const Authoring::ValidationResult &result);
    QString builderSource(QString *why) const;
    bool insertFromForm(const QString &action,QString *why,Authoring::AuthorId *inserted);
    // V13: send the program's text to the simulation (after any checkpoint).
    bool dispatchRun(QString *why);
};
