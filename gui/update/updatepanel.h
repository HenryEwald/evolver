#pragma once
// D-314: the update panel, the quiet button that opens it, and What's new.
#include <QDialog>

class QLabel;
class QProgressBar;
class QPushButton;
class QTextBrowser;
class QToolButton;
class Shell;

namespace Update {
class Updates;

class UpdatePanel : public QDialog {
public:
    UpdatePanel(Updates &updates, QWidget *parent);

private:
    Updates &updates;
    QLabel *icon, *title, *versions, *status;
    QProgressBar *bar;
    QTextBrowser *notes;
    QPushButton *primary, *close, *skip, *later, *page;
    QString shownNotes;
    void refresh();
    void act();
};

QToolButton *updateButton(Updates &updates);
// Once after an update, with the notes the update came with.
void showWhatsNew(QWidget *parent, const QString &version, const QString &notes);

} // namespace Update
