#pragma once
#include "research/project.h"
#include <QWidget>
#include <functional>
class Shell;
class QFileSystemWatcher;
class QTableWidget;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class ResearchPanel : public QWidget {
public:
    explicit ResearchPanel(Shell &);
    bool openProject(const QString &directory);
    void reload();
    void action(const QString &id);
    QString directory() const;
    QString selectedTarget() const;
    std::optional<Research::Project> project;
    std::function<QString()> chooseFolder;   // in place of the folder dialog, for a verification route
private:
    Shell &shell;
    QString root;
    QFileSystemWatcher *watcher;
    QTableWidget *table,*discrepancies;
    QComboBox *filter;
    QLabel *message;
    QPlainTextEdit *assumptions;
    void runSelected();
    void approveReview();
    void saveDiscrepancy();
};
void buildResearchDock(Shell &);
bool runResearchAction(Shell &,const QString &);
