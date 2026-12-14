#pragma once
// D-275 Task 14: the Settings window. One non-modal instance per Shell; it is
// hidden, not deleted, on close, so it keeps its geometry and last category
// for the life of the window that owns it (Window scope, in memory).
// Each row is a SettingRow (Task 15) with the property settingKey and the
// object name settingRow_<key>.
#include "settings/settingrow.h"
#include <QDialog>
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
    // Asked before Reset page with the titles of the rows that will change;
    // false cancels. The default asks with a message box.
    void setResetConfirm(std::function<bool(const QStringList &)> fn) { confirmReset=std::move(fn); }
    // Rows on the current page that Reset page would change.
    QStringList resetPageKeys() const;
    void resetPage();
    void undoReset();
    static constexpr int resetUndoDelay=10000;    // ms the Undo bar stays after Reset page

protected:
    void hideEvent(QHideEvent *event) override;

private:
    void build();
    void applyFilter();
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
    QHash<QString,int> pageIndex;       // category id -> page in `pages`
    QHash<QString,SettingRow *> rows;   // key -> row widget
    QString resetLabel;                 // history label of the last Reset page group
    QRect lastGeometry;
    QString lastCategory;
};
