#pragma once
// D-275 Task 14: the Settings window. One non-modal instance per Shell; it is
// hidden, not deleted, on close, so it keeps its geometry and last category
// for the life of the window that owns it (Window scope, in memory).
// Each row is a SettingRow (Task 15) with the property settingKey and the
// object name settingRow_<key>.
#include "settings/settingrow.h"
#include <QDialog>
#include <QJsonObject>
#include <QHash>
#include <QRect>
#include <functional>

class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QStackedWidget;
class QToolButton;
class QPushButton;
class QTimer;
class SettingsStore;
class HistorySheet;

class SettingsWindow : public QDialog
{
public:
    // engineLabel: "Engine · <model file name>", "Engine · model" or
    // "Engine · no model", read again at every refresh.
    SettingsWindow(SettingsStore *store,std::function<QString()> engineLabel,QWidget *parent=nullptr);

    // Shows (or raises) the window at `category`, or at the last one shown.
    void open(const QString &category=QString());
    QString currentCategory() const;
    bool selectCategory(const QString &category);
    // Task 24: opens the window at the row of `key`, selects and flashes it.
    bool showRow(const QString &key);
    // Recounts modified rows, reads every row and the engine divider again;
    // the Shell calls it after every published state.
    void refresh();
    static QString rowName(const QString &key);   // settingRow_<key with / and . as _>

    SettingRow *row(const QString &key) const { return rows.value(key); }
    void setActionHandler(const QString &key,const QString &label,std::function<void()> run);
    void setEngineNote(SettingRow::EngineNote fn);
    // Task 17: the published state for the engine rows' command chips, and the
    // no-model page: haveModel says whether a model is loaded, openModel runs
    // the window's Open action from the page's Open… button.
    void setEngineState(std::function<QJsonObject()> fn);
    void setEngineModel(std::function<bool()> haveModel,std::function<void()> openModel);
    bool engineEmptyShown() const;

    // Task 18: the Engine startup page. `running` gives the value of each
    // Engine startup key in the running engine's options; a stored value that
    // differs waits for a restart and counts on settingsRestartChip. `open`
    // runs from the page's "Open Startup options…" button.
    void setStartup(std::function<QVariantMap()> running,std::function<void()> open);
    QStringList restartKeys() const;
    // Task 29: the same count for a window that is not built yet (the status
    // bar's restartPendingChip): Engine startup keys whose stored value
    // differs from `running`.
    static QStringList pendingRestartKeys(const SettingsStore *store,const QVariantMap &running);
    // Task 29: settingsRestartBanner's Restart engine runs `restart`; Later
    // hides the banner until another key starts waiting.
    void setRestart(std::function<void()> restart);
    bool restartBannerShown() const;

    // Task 18: the Automation page is a read-only summary of the Automation
    // dialog's values; settingsAutomationEdit runs `edit`.
    struct AutomationSummary {
        bool attach=false;
        int folders=0;
        QString consent="ask";      // explain, ask or edit
        QString budget;
    };
    void setAutomation(std::function<AutomationSummary()> read,std::function<void()> edit);
    // Asked before Reset page with the titles of the rows that will change;
    // false cancels. The default asks with a message box.
    void setResetConfirm(std::function<bool(const QStringList &)> fn) { confirmReset=std::move(fn); }
    // Rows on the current page that Reset page would change.
    QStringList resetPageKeys() const;
    void resetPage();
    void undoReset();
    static constexpr int resetUndoDelay=10000;    // ms the Undo bar stays after Reset page

    // Search (Task 16). The link under "No settings match" runs this with the
    // search words (filter tokens removed).
    void setActionSearch(std::function<void(const QString &)> fn) { actionSearch=std::move(fn); }
    QString selectedKey() const { return selectedRow; }
    // Visible rows in page order, across categories.
    QStringList visibleKeys() const { return visibleOrder; }
    // Task 27: the History side sheet, opened by settingsHistoryButton.
    HistorySheet *historySheet() const { return history; }
    void showHistory(bool on);
    // Task 28: the engineSettingsExport menu (engine pages and footer).
    // openInEditor puts the text in a new untitled Editor document.
    void setEngineExport(std::function<void(const QString &)> openInEditor) { editorOpener=std::move(openInEditor); }
    QString engineChangeText() const;   // empty when no Engine row is modified
    bool copyEngineChanges();           // false when there is nothing to copy
    void saveEngineChanges();
    QMenu *engineExportMenu() const { return exportMenu; }

protected:
    void hideEvent(QHideEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched,QEvent *event) override;

private:
    void build();
    void recolour();
    void applyTabOrder();   // Task 31
    void showPage();
    void applyFilter(bool reselect=false);
    void setRowVisible(SettingRow *r,bool show);
    bool rowShown(SettingRow *r) const;
    void selectRow(const QString &key);
    void moveSelection(int step);
    QString searchWords() const;
    QString storageText() const;
    QWidget *buildAutomationSummary();
    QWidget *buildStartupBar();
    void refreshAutomation();
    void refreshRestart();

    SettingsStore *store;
    std::function<QString()> engineLabel;
    std::function<bool(const QStringList &)> confirmReset;
    QLineEdit *search=nullptr;
    QToolButton *modifiedChip=nullptr,*engineChip=nullptr,*restartChip=nullptr;
    QFrame *restartBanner=nullptr;
    bool recolourQueued=false;
    QLabel *restartBannerText=nullptr;
    QPushButton *restartNowButton=nullptr;
    QStringList restartDismissed;     // keys waiting when Later was pressed
    std::function<void()> restartRun;
    QListWidget *categoriesList=nullptr;
    QStackedWidget *pages=nullptr;
    QPushButton *resetPageButton=nullptr;
    QFrame *undoBar=nullptr;
    QLabel *undoText=nullptr;
    QTimer *undoTimer=nullptr;
    QLabel *storage=nullptr;
    QLabel *noMatch=nullptr;
    HistorySheet *history=nullptr;
    QPushButton *historyToggle=nullptr;
    QWidget *engineEmpty=nullptr;
    std::function<bool()> haveModel;
    std::function<void()> openModel;
    std::function<QJsonObject()> engineState;
    std::function<void(const QString &)> editorOpener;
    QMenu *exportMenu=nullptr;
    QToolButton *pageExport=nullptr;
    std::function<void(const QString &)> actionSearch;
    std::function<QVariantMap()> startupRunning;
    std::function<void()> startupOpen;
    std::function<AutomationSummary()> automationRead;
    std::function<void()> automationEdit;
    QWidget *automationPanel=nullptr;
    QLabel *automationAttach=nullptr,*automationFolders=nullptr,*automationBudget=nullptr;
    QHash<QString,QToolButton *> consentMarks;     // explain, ask, edit
    QPushButton *automationEditButton=nullptr,*startupOpenButton=nullptr;
    QString selectedRow;
    QStringList visibleOrder;
    QHash<QString,int> pageIndex;       // category id -> page in `pages`
    QHash<QString,SettingRow *> rows;   // key -> row widget
    QHash<SettingRow *,bool> pendingVisible;  // Task 32: wanted state of rows on pages not shown
    QString resetLabel;                 // history label of the last Reset page group
    QRect lastGeometry;
    QString lastCategory;
};
