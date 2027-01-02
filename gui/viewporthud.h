#pragma once
#include <QWidget>
#include <functional>
#include "presentation.h"
class Viewport;
class QMenu;
class QToolButton;
class QAction;
class Shell;
class ViewportHud : public QWidget {
public:
    explicit ViewportHud(Viewport *parent);
    void populate(QMenu *view, QToolButton *section, Shell &shell);
    void sync(const ViewPresentation &, bool hasModel, int spaceDimension, bool sectionAvailable);
    void reposition();
    void applyArrival();          // D-313: slides up from below the view with a new model
    void setDesignCompact(bool);
    void setCollapsed(bool);      // D-275 Task 11: viewport/hudCollapsed
    QSize expandedSizeHint() const;
    bool designLayout=false;
    std::function<void()> layoutRequested;
    int bottomInset=0;      // Design: pixels the History bar takes at the bottom of the viewport
    std::function<void(const QString &command)> triggered;
protected:
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *) override;
private:
    Viewport *viewport;
    QList<QToolButton *> controls;
    QToolButton *collapse=nullptr;
    QAction *collapseAction=nullptr;
    bool collapsed=false,designCompact=false;
    QPoint resting;               // where the bar ends up
    QToolButton *button(QAction *, const QString &icon);
    void group();
    bool groupNext=false;
    static constexpr int GroupGap=9;   // critique F5
};
