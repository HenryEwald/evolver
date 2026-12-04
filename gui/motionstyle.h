// gui/motionstyle.h
#pragma once
// D-252 phase 4: fine polish through a QProxyStyle over Fusion.
//
// - Hover and press fills of the workspace buttons, Evolve rail rows and
//   drawer selectors fade (Fast) instead of switching. The style sheet keeps
//   their border, padding, focus and checked state; only the :hover
//   backgrounds this style replaces were removed from it. The fill is painted
//   under the widget's own painting, so the checked fill still covers it.
//   With motion Off the fill is the same raised colour, at once.
// - Dialogs fade in (window opacity, Fast) and give focus back to the control
//   that opened them; a field a form problem names gets an error ring and the
//   problem as its accessible description (property invalid="true"); the
//   message stays in the form's problem line. There is no shake.
// - Hover-intent tooltips: 500 ms for the first, then immediate while the
//   pointer moves across neighbours for 1 s.
// - Double-clicking a splitter handle restores the sizes it first had.
// - Lists, History and the Console scroll per pixel, with a short eased wheel
//   step, except in Off.
#include <QHash>
#include <QPointer>
#include <QProxyStyle>

class QAbstractScrollArea;
class QLabel;

class MotionStyle : public QProxyStyle {
public:
    MotionStyle();
    void polish(QWidget *widget) override;
    void unpolish(QWidget *widget) override;
    using QProxyStyle::polish;
    using QProxyStyle::unpolish;
    int styleHint(StyleHint hint, const QStyleOption *option = nullptr, const QWidget *widget = nullptr,
                  QStyleHintReturn *returnData = nullptr) const override;
    // Applies a mode change to widgets already polished (scroll modes).
    static void modeChanged();
    // Whether this widget's hover fill is drawn here.
    static bool fills(const QWidget *widget);
    // The current hover level (0..1) of a widget, for verification.
    static double hoverLevel(const QWidget *widget);
    // Marks a field invalid with a message, or clears it with an empty one.
    static void setInvalid(QWidget *field, const QString &message);
    static constexpr int TooltipWake = 500, TooltipAsleep = 1000;
protected:
    bool eventFilter(QObject *object, QEvent *event) override;
private:
    void paintFill(QWidget *widget);
    bool wheel(QAbstractScrollArea *area, class QWheelEvent *event);
};
