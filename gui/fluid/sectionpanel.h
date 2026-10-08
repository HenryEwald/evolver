// gui/fluid/sectionpanel.h
// R5 INSPECT Section: a small frame over the Design viewport with the axis,
// an offset slider and value box, and Flip. It edits only the viewport's
// local DesignSection; no engine command, no Design document change, no Undo.
// The rules live in designsection.h.
#pragma once
#include "designsection.h"
#include <QFrame>

class Shell;
class QButtonGroup;
class QDoubleSpinBox;
class QPushButton;
class QSlider;

class SectionPanel : public QFrame {
public:
    SectionPanel(QWidget *viewportCentre, Shell *);
    // Section on at the chosen axis through the scene's middle, or off.
    void open();
    void close();
    // Re-reads the scene bounds after the design was drawn again.
    void syncRange();
    const Fluid::DesignSection &section() const;
protected:
    bool eventFilter(QObject *, QEvent *) override;
private:
    void chooseAxis(int axis);
    void setOffset(double offset);
    void apply(const Fluid::DesignSection &);
    void reposition();
    void refreshControls();
    Shell *shell;
    QButtonGroup *axes = nullptr;
    QSlider *slider = nullptr;
    QDoubleSpinBox *value = nullptr;
    QPushButton *flip = nullptr;
    bool updating = false;
};
