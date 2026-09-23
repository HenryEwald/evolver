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
    void selectBlock(const Authoring::AuthorId &id);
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
        QString origin;              // "run" or "check"
        QString code,text,file;
        int line=0;
        Authoring::ProgramLocation location;
    };
    QList<MappedDiagnostic> mapped;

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
    QMap<QString,QString> actionArguments;   // the operation block being edited

    // V11 widgets.
    QLineEdit *callableName=nullptr,*parameterName=nullptr;
    QComboBox *dataType=nullptr,*parameterType=nullptr,*callTarget=nullptr;
    QListWidget *parameterList=nullptr;
    QPushButton *addParameter=nullptr,*removeParameter=nullptr,*argumentFromBuilder=nullptr,
                *callSelected=nullptr,*useInBuilder=nullptr,*goToDefinition=nullptr;
    QPlainTextEdit *dimensions=nullptr,*indices=nullptr,*callArguments=nullptr;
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
    QVector<Authoring::EngineSymbol> engineSymbols() const;
    void updateActionPreview();
    void updateButtons();
    void checkFinishedWith(const Authoring::ValidationResult &result);
    QString builderSource(QString *why) const;
    bool insertFromForm(const QString &action,QString *why,Authoring::AuthorId *inserted);
};
