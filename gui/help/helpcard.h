#pragma once
// D-258 Task 7: the control help card (plan section 4.1, the mockup's hover
// scenario). A frameless child of the top-level window that shows one
// catalog entry: title, id with command and shortcut, What it does, How it
// works, When to use, Inputs and Related, and a footer with Open manual,
// Copy command, Report broken, Ask agent and Quick guide. It only presents: it sends
// nothing to the engine and never presses the control it explains.
//
// Placement uses the coach's Tutorial::placeCard, so the card never covers
// its control while the window has room beside it. Show and hide fade (and
// slide in Full) by Interface motion; with motion Off both are immediate.
// Colours come from the application palette, so light, dark and high
// contrast all work; sizes are logical pixels, so 150% and 200% scale.
#include <QFrame>
#include <QPointer>
#include <QString>
#include <functional>

class QKeyEvent;
class QLabel;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

namespace Help {

struct Entry;

class HelpCard : public QFrame
{
public:
    explicit HelpCard(QWidget *window);

    // Fills the card from an entry and places it beside `control` (a widget
    // in this window, or null to centre). `takeFocus` moves keyboard focus to
    // the first footer button (F1 and the context menu); hover leaves focus
    // where it is.
    void showFor(const Entry &entry, QWidget *control, bool takeFocus);
    // Fades out; focus returns to the control when the card held it.
    void dismiss();
    bool isShowing() const { return showing_; }
    QString entryId() const { return id_; }
    QWidget *control() const { return control_; }
    // The local manual URL for the entry ("" when the page is not installed).
    QString manualUrl() const { return manualUrl_; }

    // Footer callbacks. Report broken is shown only while onReportBroken is
    // set; Ask agent only while onAskAgent is set.
    std::function<void(const QString &id)> onAskAgent, onReportBroken;
    // D-297 Task 18: opens Learn at this control's quick guide, or at a tutorial
    // that uses it (a lesson id). Neither is offered while it is not set.
    std::function<void(const QString &id)> onLearn;
    // Opens the manual URL; the default is QDesktopServices::openUrl.
    // Verification replaces it so no browser starts.
    std::function<bool(const QString &url)> openUrl;

    // The rich text the catalog's plain text becomes: HTML-escaped, with
    // `code` spans in a monospace face.
    static QString richText(const QString &plain);

protected:
    bool event(QEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    void place();
    void restyle();
    void addSection(const QString &heading, const QString &rich, const char *name);

    QPointer<QWidget> control_;
    QString id_, command_, manualUrl_;
    bool showing_ = false, focused_ = false, styling_ = false;
    QLabel *title_ = nullptr, *meta_ = nullptr;
    QScrollArea *scroll_ = nullptr;
    QWidget *body_ = nullptr;
    QVBoxLayout *bodyLayout_ = nullptr;
    QPushButton *manual_ = nullptr, *copy_ = nullptr, *report_ = nullptr, *ask_ = nullptr, *guide_ = nullptr;
};

} // namespace Help
