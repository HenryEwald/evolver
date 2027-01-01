// gui/fluid/placefluidpanel.h
// CC-6/CC-20 (Task 37): the Place fluid frame over the Design viewport. Shape
// cards, host, volume and per-shape fields edit a PlaceRequest; a click on the
// host wall sets the anchor; the candidate previews after a debounce with its
// seed mesh built on a worker thread; OK commits once through applyDesignEdit.
#pragma once
#include "placefluid.h"
#include <QFrame>
#include <QPointer>

class Shell;
class QButtonGroup;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;
class QVBoxLayout;

class PlaceFluidPanel : public QFrame {
public:
    PlaceFluidPanel(QWidget *viewportCentre, Shell *, const Fluid::Id &host);
    Fluid::Id host() const { return controller.request.host; }
    const Fluid::PlaceRequest &request() const { return controller.request; }
    // A pick on the host wall (design scene coordinates) sets the anchor.
    bool picked(const Fluid::Vec3 &point);
    // The marker that follows the cursor over the host wall.
    void hovered(const Fluid::Vec3 &point, bool onHost);
    void accept();
    void reject();
    // Called once, after OK (true) or Cancel (false), before the frame goes.
    std::function<void(bool accepted)> finished;
    int previewGeneration() const { return generation; }
    QString seedVolumeText() const;
protected:
    void keyPressEvent(QKeyEvent *) override;
    void changeEvent(QEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;
private:
    Shell *shell;
    Fluid::PlaceFluidController controller;
    QButtonGroup *cards = nullptr;
    QComboBox *cornerBox = nullptr, *hostBox = nullptr, *mode = nullptr, *sourceBox = nullptr;
    QLineEdit *volume = nullptr, *thickness = nullptr, *radius = nullptr;
    QLabel *description = nullptr, *anchor = nullptr, *volumes = nullptr, *reason = nullptr;
    QWidget *checksStrip = nullptr;
    QVBoxLayout *checksRows = nullptr;
    QFormLayout *form = nullptr;
    QPushButton *ok = nullptr;
    QTimer *debounce = nullptr;
    int generation = 0;
    bool done = false;
    void syncFields();
    void schedule();
    void rebuild();
    void showChecks(const QVector<Fluid::DesignCheck> &, const Fluid::PlaceCandidate *);
    void reposition();
    void finish(bool accepted);
};
