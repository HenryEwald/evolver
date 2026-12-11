#pragma once
#include <QWidget>
class QDockWidget;
class QHBoxLayout;
class QToolButton;
class DockTitle : public QWidget {
public:
    DockTitle(QDockWidget *, const QString &icon);
    static void install(QDockWidget *);
    QToolButton *addControl(QAction *action,const QString &name);
    void setLeadingWidget(QWidget *widget);
    void setCompact(bool compact);
private:
    void syncTitle();
    QHBoxLayout *row;
    QWidget *caption;
    QToolButton *floatButton=nullptr, *closeButton=nullptr;
    QWidget *leading=nullptr;
    bool compact=false;
};
