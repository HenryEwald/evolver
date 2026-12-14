#pragma once
// D-275 Task 14: the Settings window. One non-modal instance per Shell; it is
// hidden, not deleted, on close, so it keeps its geometry and last category
// for the life of the window that owns it (Window scope, in memory).
// Rows are placeholders until Task 15 builds SettingRow: each carries the
// property settingKey and the object name settingRow_<key>.
#include <QDialog>
#include <QHash>
#include <QRect>
#include <functional>

class QLabel;
class QLineEdit;
class QListWidget;
class QStackedWidget;
class QToolButton;
class QPushButton;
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
    // Recounts modified rows and reads the engine divider again; the Shell
    // calls it after every published state.
    void refresh();
    static QString rowName(const QString &key);   // settingRow_<key with / and . as _>

protected:
    void hideEvent(QHideEvent *event) override;

private:
    void build();
    void applyFilter();
    QString storageText() const;

    SettingsStore *store;
    std::function<QString()> engineLabel;
    QLineEdit *search=nullptr;
    QToolButton *modifiedChip=nullptr,*engineChip=nullptr,*restartChip=nullptr;
    QListWidget *categoriesList=nullptr;
    QStackedWidget *pages=nullptr;
    QLabel *storage=nullptr;
    QHash<QString,int> pageIndex;       // category id -> page in `pages`
    QHash<QString,QWidget *> rows;      // key -> row widget
    QRect lastGeometry;
    QString lastCategory;
};
