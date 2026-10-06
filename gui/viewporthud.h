#pragma once
#include <QWidget>
#include <functional>
#include "presentation.h"
class Viewport;
class QMenu;
class QToolButton;
class QAction;
class ViewportHud : public QWidget {
public:
    explicit ViewportHud(Viewport *parent);
    void populate(QMenu *view, QToolButton *section);
    void sync(const ViewPresentation &, bool hasModel, int spaceDimension, bool sectionAvailable);
    void reposition();
    std::function<void(const QString &command)> triggered;
protected:
    void paintEvent(QPaintEvent *) override;
private:
    Viewport *viewport;
    QList<QToolButton *> controls;
    QToolButton *collapse=nullptr;
    QAction *collapseAction=nullptr;
    bool collapsed=false;
    QToolButton *button(QAction *, const QString &icon);
};
