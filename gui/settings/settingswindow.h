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
class QStackedWidget;
class QToolButton;
class QPushButton;
class QTimer;
class SettingsStore;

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

protected:
    void hideEvent(QHideEvent *event) override;
    bool eventFilter(QObject *watched,QEvent *event) override;

private:
    void build();
    void showPage();
    void applyFilter(bool reselect=false);
    void selectRow(const QString &key);
    void moveSelection(int step);
    QString searchWords() const;
    QString storageText() const;

    SettingsStore *store;
    std::function<QString()> engineLabel;
    std::function<bool(const QStringList &)> confirmReset;
    QLineEdit *search=nullptr;
    QToolButton *modifiedChip=nullptr,*engineChip=nullptr,*restartChip=nullptr;
    QListWidget *categoriesList=nullptr;
    QStackedWidget *pages=nullptr;
    QPushButton *resetPageButton=nullptr;
    QFrame *undoBar=nullptr;
    QLabel *undoText=nullptr;
    QTimer *undoTimer=nullptr;
    QLabel *storage=nullptr;
    QLabel *noMatch=nullptr;
    QWidget *engineEmpty=nullptr;
    std::function<bool()> haveModel;
    std::function<void()> openModel;
    std::function<void(const QString &)> actionSearch;
    QString selectedRow;
    QStringList visibleOrder;
    QHash<QString,int> pageIndex;       // category id -> page in `pages`
    QHash<QString,SettingRow *> rows;   // key -> row widget
    QString resetLabel;                 // history label of the last Reset page group
    QRect lastGeometry;
    QString lastCategory;
};
