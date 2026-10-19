#pragma once
#include "sketchsnap.h"
#include "sketchcontroller.h"
#include <QWidget>
#include <QVector>

class Shell;
class QLabel;
class QLineEdit;
class QToolButton;

class SketchPalette : public QWidget {
public:
    SketchPalette(QWidget *viewportCentre, Shell *);
    void refresh();
    QSize sizeHint() const override;
protected:
    bool eventFilter(QObject *, QEvent *) override;
    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;
private:
    Shell *shell;
    QWidget *content = nullptr;
    Fluid::SnapSettings snaps;
    QToolButton *normal = nullptr;
    QToolButton *construction = nullptr;
    QLabel *hint = nullptr;
    QLabel *status = nullptr;
    QWidget *driven = nullptr;
    QVector<QLineEdit *> inputs;
    QVector<QLabel *> inputLabels;     // R4 value kinds: one caption per box
    bool labelledInputs = false;
    QVector<Fluid::SketchInputKind> inputKinds;
    void reposition();
    void openContextMenu(QPoint);
    void changed();
};
