#pragma once
#include <QFrame>
class Viewport;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSlider;
// Floating controls for the engine section plane (VP4/VD-6). Every edit goes through
// Viewport::previewSectionPlane / applySectionPlane, so a commit is still the ordinary
// `clip_coeff[n][k] := v; clip_view on` command through Shell::dispatch.
class EngineSectionPanel : public QFrame {
public:
    explicit EngineSectionPanel(Viewport *parent);
    void refresh();      // re-read the viewport's plane; shows/hides with the section
    void reposition();
private:
    Viewport *viewport;
    QLabel *title,*status,*others;
    QPushButton *clearOthers;
    QDoubleSpinBox *normal[3],*azimuth,*elevation,*offset,*step;
    QSlider *azimuthSlider,*elevationSlider,*offsetSlider;
    bool updating=false;
    void applyNormal();
    void applyAngles(bool commit);
    void applyOffset(double distance,bool commit);
    void rotate(int axis,double sign);
};
