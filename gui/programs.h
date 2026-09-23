#pragma once
// V09 - the visual program editor: an ordered top-level block of operation,
// assignment and report blocks over named variables.
//
// The program is an author document (Authoring::ProgramEditor) with its own
// history, never engine state.  Operation blocks are filled in with the same
// generated registry forms the menus use (ActionForm in block mode);
// expressions come from the V06 builder or checked typed text.  Nothing here
// evaluates a block: Check runs the whole emitted program as the read section
// of a datafile in a disposable engine, and Run hands the whole emitted `.cmd`
// file to the active simulation with the registry's `read` action, so the
// Evolver interpreter executes it exactly as the CLI would.
#include "authoring/programdocument.h"
#include "engine.h"

#include <QWidget>
#include <memory>

class ActionForm;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class QTemporaryDir;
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
    QLabel *status=nullptr,*actionPreview=nullptr,*runStatus=nullptr,*history=nullptr;
    QPushButton *addBlock=nullptr,*updateBlock=nullptr,*deleteBlock=nullptr,*moveUp=nullptr,*moveDown=nullptr,
                *editAction=nullptr,*expressionFromBuilder=nullptr,*valueFromBuilder=nullptr,
                *undo=nullptr,*redo=nullptr,*newProgram=nullptr,*renameVariable=nullptr,
                *check=nullptr,*run=nullptr;
    ActionForm *actionForm=nullptr;
    QMap<QString,QString> actionArguments;   // the operation block being edited

private:
    Shell *shell;
    bool refreshing=false;
    std::unique_ptr<QTemporaryDir> runDirectory;
    void updateFormVisibility();
    void updateActionPreview();
    void checkFinishedWith(const Authoring::ValidationResult &result);
    QString builderSource(QString *why) const;
};
