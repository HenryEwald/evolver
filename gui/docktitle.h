#pragma once
#include <QWidget>
#include <functional>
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
    // D-275 Task 23: a settings-2 gear, dockSettings_<dock object name>, before
    // Float and Close. It runs settingsOpener(button, page), which the Shell
    // sets: a popover with the rows of Settings::onPage(page).
    QToolButton *addSettingsButton(const QString &page);
    static inline std::function<void(QToolButton *,const QString &)> settingsOpener;
protected:
    // Critique F13: below the width the title needs, Float and Close step
    // aside so the panel's name reads in full (both stay in the Window menu
    // and the title's context).
    void resizeEvent(QResizeEvent *) override;
private:
    void syncTitle();
    QHBoxLayout *row;
    QWidget *caption;
    QToolButton *floatButton=nullptr, *closeButton=nullptr;
    QWidget *leading=nullptr;
    bool compact=false, tight=false;
};
