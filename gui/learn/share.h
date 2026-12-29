#pragma once
// D-297 Task 48: a tutorial goes out as one .evtutorial file and comes in again.
// The sheets say what the file holds; nothing is written before their button is
// pressed, and an imported tutorial never starts by itself.
#include <QObject>
#include <QPointer>
#include <functional>

class QDialog;
class QWidget;
class Shell;

namespace Learn {

class Draft;
struct Entry;

class Share : public QObject
{
public:
    // The window's one Share, made at first use. It takes a .evtutorial file
    // that is dropped on the main or the Learn window.
    static Share &of(Shell &shell);
    static bool isShared(const QString &path);   // by its suffix

    void share(const Entry &entry);
    void share(const Draft &draft);
    void import();                       // asks for the file
    void import(const QString &path);
    void remove(const Entry &entry);     // asks, then uses the recycle bin
    QDialog *sheet() const { return sheet_; }

    // Checks replace the file dialogs and the recycle bin.
    std::function<QString()> chooseImport;
    std::function<QString(const QString &suggested)> chooseTarget;
    std::function<bool(const QString &folder)> trash;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    explicit Share(Shell &shell);
    QWidget *over() const;               // the window a sheet belongs to
    void show(QDialog *sheet);
    void refused(const QString &title, const QString &intro, const QStringList &reasons);

    Shell &shell_;
    QPointer<QDialog> sheet_;
};

} // namespace Learn
