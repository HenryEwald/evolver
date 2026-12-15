#pragma once
// D-275 Task 27: the Settings window's History side sheet. It lists the
// store's change history newest first: a source icon, the time ("2 min ago"),
// the setting's title, before -> after (secrets as the store's mask) and a
// Revert button that sets the values back as a new entry. Undo and Redo at
// the top run the store's undo and redo.
// Object names: settingsHistory (the sheet), settingsHistoryUndo,
// settingsHistoryRedo, settingsHistoryClose, settingsHistoryEmpty,
// settingsHistoryNote, and per entry settingsHistoryEntry_<n> with its
// settingsHistoryRevert_<n>, n counted from 0 at the newest entry.
#include "settings/settingsstore.h"
#include <QDateTime>
#include <QFrame>

class QLabel;
class QPushButton;
class QTimer;
class QVBoxLayout;

namespace Settings {

// Pure text helpers, unit-tested.
QString relativeTime(const QDateTime &then,const QDateTime &now);
QString sourceIcon(const QString &source);      // user-round, layers, file-diff, bot, rotate-ccw
QString sourceText(const QString &source);      // "You", "Page", "Profile Projector", "Agent", "Reset"
QString historyValue(const QString &key,const QVariant &value);
QString historyTitle(const SettingsStore::HistoryEntry &entry);
QString historyChange(const SettingsStore::HistoryEntry &entry);   // "before → after" or "3 settings"

} // namespace Settings

class HistorySheet : public QFrame
{
public:
    explicit HistorySheet(SettingsStore *store,QWidget *parent=nullptr);
    void rebuild();
    int entryCount() const { return shown; }

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    SettingsStore *store;
    QPushButton *undoButton=nullptr,*redoButton=nullptr;
    QLabel *empty=nullptr,*note=nullptr;
    QWidget *list=nullptr;
    QVBoxLayout *listLayout=nullptr;
    QTimer *clock=nullptr;
    int shown=0;
};
