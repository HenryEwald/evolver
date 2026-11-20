#pragma once
#include "research/project.h"
#include <QWidget>
class Shell;
class QLabel;
class QTableWidget;
class QComboBox;
class FiguresPanel:public QWidget {
public:
    FiguresPanel(Shell &,QString project,QString target);
    void reload();
private:
    Shell &shell;QString root,id;QByteArray shownTrace,shownCalibration,shownOverlay,shownCrop;
    QLabel *published,*overlay,*replication,*summary,*message;
    QTableWidget *metrics;QComboBox *views;bool capturing=false;
    QString path(const QString &relative,bool write=false) const;
    bool approve(bool accepted);
    void capture();
};
