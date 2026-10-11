// gui/fluid/commanddialog.h
// R5 command dialog: a frame over the Design viewport, below the view cube,
// with one row per command field. Every change previews the proposed design
// through Shell::previewDesign; OK commits it with one applyDesignEdit;
// Cancel draws the current document again. Enter is OK, Esc is Cancel.
#pragma once
#include "commandsession.h"
#include <QFrame>
#include <QMap>
#include <functional>

class Shell;
class QFormLayout;
class QLabel;
class QPushButton;

class CommandDialog : public QFrame {
public:
    CommandDialog(QWidget *viewportCentre, Shell *, Fluid::CommandKind, const Fluid::CommandContext &);
    const Fluid::CommandSession &session() const { return state; }
    // A new pick from the viewport fills the selection boxes.
    void setContext(const Fluid::CommandContext &);
    // The selection box the next pick fills; empty when none.
    QString activeSelection() const { return selecting; }
    // Draws the proposal again after the Shell rendered the current document.
    void refreshPreview();
    bool beginGizmo();
    void dragGizmo(int axis, double distanceSI, double degrees);
    bool beginHandle(int index);
    void dragHandle(double displacement);
    void accept();
    void reject();
    // Called once, after OK (true) or Cancel (false), before the frame goes.
    std::function<void(bool accepted)> finished;
protected:
    void keyPressEvent(QKeyEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;
private:
    Shell *shell;
    Fluid::CommandSession state;
    QFormLayout *rows = nullptr;
    QLabel *reason = nullptr;
    QLabel *measurement = nullptr;
    QPushButton *ok = nullptr;
    QString selecting;
    bool closing = false;
    bool finishedOnce = false;
    QMap<QString, QPushButton *> selectionBoxes;
    void buildRows();
    void addRow(const Fluid::CommandField &);
    void addSelectionRow(const Fluid::CommandField &);
    void highlightSelection();
    void refresh();
    void fitHeight();
    void reposition();
    void finish(bool accepted);
};
