#pragma once
// Guided tutorials, overlay coach (overlay-coach-plan.md section 1,
// "Spotlight and scrim"; D-251): the layer over one top-level window that
// draws the scrim, the ring on the step's primary target, thin numbered
// rings on annotation targets and their tags. It replaces the milestone 2
// outline layer (Overlay) and keeps its object name and public surface, so
// the older routes read it the same way.
//
// Input: under Dim and None the layer is transparent to the mouse; under
// Block a click outside the cutout is swallowed (onScrimClicked, one pulse)
// and a click inside the cutout reaches the control. It never takes keyboard
// focus. It sends nothing to the engine.
#include "tutorial/placement.h"
#include <QList>
#include <QPainterPath>
#include <QPointer>
#include <QRect>
#include <QString>
#include <QWidget>
#include <functional>

class QVariantAnimation;

namespace Tutorial {

class Coach : public QWidget
{
public:
    struct Ring {
        QRect rect;           // the target, window coordinates
        int number = 0;       // annotation number; 0 for the primary
        bool primary = false;
    };
    struct Note {
        QRect target;
        int number = 0;
        QString label, text, placement;
    };
    enum class ScrimPolicy { Dim, Block, None };

    explicit Coach(QWidget *window);

    // The step's scene. `dim` is the scrim's opacity (0.55 for reading and
    // tours, 0.30 for action steps).
    void setScene(const QList<Ring> &rings, const QList<Note> &notes, ScrimPolicy policy, double dim = 0.55);
    // Where tags may go: whether they are shown, the docked Lesson panel and
    // the buttons and fields they should leave uncovered.
    static bool inspectorTarget(QWidget *field,const QString &key);
    static QWidget *namedTarget(QWidget *window,const QString &name,bool mainWindowOnly,
                                QWidget **fallback);
    static QList<QRect> controlRects(QWidget *window,QWidget *dock=nullptr);
    void setTagContext(bool tags, const QRect &dock, const QList<QRect> &controls);
    // The milestone 2 surface the routes use: the primary target's rectangle,
    // the tag placements and the notes.
    QRect primary() const { return primary_; }
    const QList<TagPlacement> &placements() const { return placed_; }
    const QList<Note> &notes() const { return notes_; }
    const QList<Ring> &rings() const { return rings_; }
    ScrimPolicy scrim() const { return policy_; }
    double dim() const { return dim_; }
    // The ring as drawn now (it glides to `primary()` grown by the pad).
    QRect ringRect() const { return shown_; }
    QRect cutout() const;
    bool animating() const;
    bool edgeMarkerShown() const { return edgeShown_; }
    QString edgeSide() const { return edgeSide_; }
    void pulse();   // one expanding halo, as a scrim click or Show me does

    std::function<void()> onScrimClicked;
    // A hotspot quiz (D-251): every click is the coach's, none reaches the
    // control; one inside the cutout is reported with its window position.
    void setCapture(bool capture);
    bool capturing() const { return capture_; }
    std::function<void(const QPoint &windowPos)> onCutoutClicked;

    static constexpr int Pad = 6;
    // Reduced motion: appearance/motion (Interface motion), the environment
    // variable EVOLVER_TUTORIAL_REDUCE_MOTION=1, or (Windows) client area
    // animation switched off. Every change is then immediate.
    static bool reduceMotion();
    // High contrast: a 3 px ring and no glow.
    static bool highContrast();

protected:
    bool eventFilter(QObject *, QEvent *) override;
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;

private:
    int markerSize() const;
    void drawMarker(QPainter &, const QPoint &centre, int number, const QColor &accent);
    void drawRing(QPainter &, const QRectF &r, const QColor &accent, bool primary);
    bool sameNotes(const QList<Note> &) const;
    void layoutTags();
    void applyInput();
    void moveRing(const QRect &to);

    QPointer<QWidget> window_;
    QRect primary_, dock_, shown_;
    // The cutout the input mask last left out of this layer, and the scrim
    // path built for a given ring and size (rebuilt only when they change).
    QRect maskedCut_, scrimFor_;
    QSize scrimSize_;
    QPainterPath scrimPath_;
    QList<QRect> controls_;
    QList<Ring> rings_;
    QList<Note> notes_;
    QList<TagPlacement> placed_;
    bool tags_ = true;
    ScrimPolicy policy_ = ScrimPolicy::None;
    double dim_ = 0.55, alpha_ = 0, pulse_ = -1;
    bool edgeShown_ = false, capture_ = false;
    QString edgeSide_;
    QPoint edgePoint_;
    QVariantAnimation *ringAnim_ = nullptr, *scrimAnim_ = nullptr, *pulseAnim_ = nullptr;
};

} // namespace Tutorial
