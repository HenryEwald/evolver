#pragma once
// Editor workspace (D-238, plan 5.1, mockup legend 5): file › section ›
// element or block › token. Each crumb opens a menu of its siblings; the
// right side names the model shape.
#include "ide/outlinemodel.h"

#include <QWidget>
#include <functional>

class QHBoxLayout;
class QLabel;

namespace Ide {

class BreadcrumbBar : public QWidget {
public:
    explicit BreadcrumbBar(QWidget *parent=nullptr);
    // `files` are the open documents' names, `file` the current one.
    void setPath(const QStringList &files,int file,const QVector<Crumb> &crumbs,const QString &shape);
    QStringList texts() const;                  // the crumbs as shown, file first
    std::function<void(int line,int column)> jump;
    std::function<void(int file)> fileChosen;
    void setDark(bool on) { dark=on; }          // the crumb menus follow the theme
private:
    QHBoxLayout *row=nullptr;
    QLabel *shapeLabel=nullptr;
    QStringList shown;
    QString key;                                // rebuild only when the path changes
    bool dark=true;
};

}
