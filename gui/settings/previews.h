#pragma once
// D-275 Task 20: the visual indicator beside a setting row. makePreview
// builds the widget for the row's Preview kind; it follows the store's
// changed signal and, for a Choice row, the candidate the row's list
// highlights (setCandidate). All drawing uses Theme::tokens.
#include "settings/settingspec.h"
#include "motion.h"
#include "presentation.h"
#include "theme.h"
#include <QColor>
#include <QHash>
#include <QPointer>
#include <functional>
#include <QList>
#include <QPair>
#include <QStringList>
#include <QTimer>
#include <QWidget>

class SettingsStore;

namespace Settings {

// The preview for spec.preview, or nullptr (None).
QWidget *makePreview(const Spec &spec,SettingsStore &store,QWidget *parent);
// A choice the row's list highlights, shown until the list closes; an
// invalid value returns the preview to the stored value.
void setCandidate(QWidget *preview,const QVariant &value);

// Pure parts, checked by the settingsPreviews unit suite.
QString numberSampleValue();                    // the published decimal the Number display sample formats
QString numberSampleLine(int digits);           // the sample at that many digits (0: unchanged)
ViewPresentation::NavPreset mousePreset(const QString &value);
// What the button does in the preset, read from Navigation::classifyDrag and
// classifyClick: "Drag: Orbit", "Shift+drag: Pan", "Click: Select". The wheel
// (Qt::NoButton) zooms in every preset (NavigationController::wheel).
QStringList mouseBindings(ViewPresentation::NavPreset preset,Qt::MouseButton button);
// Text colour on surface pairs the previews draw, for contrast checks.
QList<QPair<QColor,QColor>> previewTextPairs(Theme::Scheme scheme);
// Task 31: text colour on surface pairs of the Settings window itself: row
// titles, summaries and notes, the command chip, the restart banner and
// search marks, and links.
QList<QPair<QColor,QColor>> windowTextPairs(Theme::Scheme scheme);
// The SolverSketch drawing for a row ("cg", "ribiere", "check_increase",
// "area_normalization", "jiggle", "runge_kutta", "diffusion", "autopop",
// "autochop"), or empty when the row has none.
QString solverSketchKind(const Spec &spec);

// Task 22: hover preview. Resting the pointer on a choice for hoverDelayMs
// applies it through SettingsStore::preview; leaving or Esc ends it; a click
// commits through setValue as before. Off when Motion is Off and while the
// store serves verification defaults, unless a route forces it on.
constexpr int hoverDelayMs=300;
bool hoverPreviewEnabled(const SettingsStore &store);
void setHoverPreviewForced(bool on);     // verification routes only

class HoverPreviewer : public QObject
{
public:
    HoverPreviewer(const Spec &spec,SettingsStore &store,QObject *parent);
    ~HoverPreviewer() override;
    // Enter on the widget hovers candidate(); Leave ends the preview.
    void watch(QWidget *widget,std::function<QVariant()> candidate);
    void hover(const QVariant &candidate);   // restart the delay for this candidate
    void leave();                            // stop the delay; end a preview this started
    bool previewing() const;
protected:
    bool eventFilter(QObject *watched,QEvent *event) override;
private:
    void fire();
    Spec spec;
    QPointer<SettingsStore> store;
    QTimer delay;
    QVariant pending;
    QHash<QObject *,std::function<QVariant()>> watched;
    bool escWatch=false;
};

} // namespace Settings

// Two slots and a pill that moves between them with the chosen mode's
// Standard duration and curve: a slide in Full, a fade in Reduced, a jump in
// Off. Moved from appearancedialog.cpp (Task 20) unchanged.
class MotionSwatch : public QWidget {
public:
    explicit MotionSwatch(QWidget *parent);
    void setPreviewMode(Motion::Mode m);
    Motion::Mode previewMode = Motion::Mode::Full;
protected:
    void paintEvent(QPaintEvent *) override;
private:
    void step();
    QTimer tick;
    double x = 0, alpha = 1;
    bool on = false;
};
