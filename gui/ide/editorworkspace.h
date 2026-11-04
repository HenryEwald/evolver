#pragma once
// Editor workspace (D-238): the source-first IDE that replaces Author. Layout
// and object names follow planning/ide/2026-11-04-fe-ide-plan.md section 5.1
// and the approved mockup. This widget owns its documents and edits only
// text; anything that reaches the engine goes through the callbacks that
// Shell wires to Shell::dispatch (IDE-5).
#include "ide/documentstate.h"
#include "theme.h"

#include <QHash>
#include <QPointer>
#include <QWidget>
#include <functional>

class QFileSystemModel;
class QLabel;
class QSplitter;
class QStackedWidget;
class QTabBar;
class QTabWidget;
class QToolButton;
class QTreeView;
class QListWidget;

namespace Ide {

class FeEditor;

class EditorWorkspace : public QWidget {
public:
    explicit EditorWorkspace(QWidget *parent=nullptr);
    ~EditorWorkspace() override;

    QWidget *ribbon() const { return ribbonWidget; }    // shown in its own tool bar by Shell

    // Documents. `why` explains a refusal.
    bool openFile(const QString &path,QString *why=nullptr);
    void newDocument(const QString &text={},bool script=false,const QString &title={});
    bool save(int index,QString *why=nullptr);
    bool saveAs(int index,const QString &path,QString *why=nullptr);
    bool saveAll(QString *why=nullptr);
    bool closeDocument(int index);              // asks about unsaved changes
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
    void checkDisk();                           // reload or keep a file changed outside
    void applyTheme(Theme::Scheme);

    std::function<void(const QString &)> statusMessage;
    std::function<bool(const QString &question)> askYesNo;     // tests replace the dialog

private:
    struct Doc {
        FeEditor *editor=nullptr;
        DocumentState state;
        QString title;           // untitled name
        bool untitled=false;
    };
    QVector<Doc> docs;
    QWidget *ribbonWidget=nullptr;
    QTabBar *tabs=nullptr;
    QStackedWidget *pages=nullptr;
    QWidget *breadcrumbs=nullptr;
    QLabel *crumbText=nullptr, *crumbShape=nullptr;
    QTreeView *projectTree=nullptr;
    QFileSystemModel *projectModel=nullptr;
    QTreeView *outline=nullptr;
    QListWidget *bookmarks=nullptr;
    QTabWidget *bottom=nullptr;
    QHash<QString,QLabel *> status;
    QHash<QString,QToolButton *> ribbonButtons;
    int untitledCount=0;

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
};

}
