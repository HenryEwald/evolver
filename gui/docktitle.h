#pragma once
#include <QWidget>
class QDockWidget;
class DockTitle : public QWidget {
public:
    DockTitle(QDockWidget *, const QString &icon);
    static void install(QDockWidget *);
};
