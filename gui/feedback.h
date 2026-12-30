// gui/feedback.h
#pragma once
// D-252 phase 3: feedback that tells the user what changed and whether the
// engine is working. Nothing here interpolates a number: a value is replaced
// by the engine's exact text and then flashes; progress is determinate only
// from published counts.
//
// The overlays (notices, the error banner, the busy line, the console pill and
// skeleton rows) are new widgets. Verification routes lock motion Off and also
// keep these overlays off unless a route turns them on (--verify-motion), so
// existing gates see the D-244 window exactly.
#include "motion.h"
#include <QDateTime>
#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <functional>

class QAbstractScrollArea;
class QLabel;
class QPushButton;
class QToolButton;

namespace Feedback {
bool overlaysEnabled();
void setOverlaysEnabled(bool on);
// Flashes a row or label: accent at 34% decaying to 0 over Motion::Flash.
// Returns false when nothing is drawn (Off, hidden).
bool flash(QWidget *target);
// Notice kinds. Auto picks one from the text (classify).
enum class Kind { Auto, Status, Info, Good, Warning, Error };
Kind classify(const QString &text);
QString kindName(Kind kind);
// Determinate run progress only from published counts: the optional solver
// keys iterations_done and iterations_requested. Absent means unknown, and the
// run control then shows only the busy line.
struct RunCount { bool known = false; int done = 0, requested = 0; };
RunCount runCount(const class QJsonObject &solver);
QString stopLabel(const RunCount &count);
}

// A 2 px accent line under the workspace bar while the engine is busy. It
// appears only after 300 ms and, once shown, stays at least 400 ms, so fast
// commands never flicker. Full sweeps; Reduced and Off draw a static line.
class BusyLine : public QWidget {
public:
    static constexpr int ShowDelay = 300, MinimumVisible = 400;
    explicit BusyLine(QWidget *parent);
    void setBusy(bool busy);
    bool busy() const { return wanted; }
    // For verification: how many times the line became visible.
    int shownCount = 0;
protected:
    void paintEvent(QPaintEvent *) override;
private:
    void place();
    bool eventFilter(QObject *, QEvent *) override;
    QTimer delay, hold;
    QElapsedTimer visibleFor;
    class QVariantAnimation *sweep = nullptr;
    double phase = 0;
    bool wanted = false;
};

struct Notice {
    Feedback::Kind kind = Feedback::Kind::Info;
    QString text, action;
    std::function<void()> run;
    QDateTime time;
};

class NoticeCard;
// Bottom-right notices over the work area: good, info, warning and error, at
// most three. Info and good dismiss after 4 s (hover pauses); warnings and
// errors stay. Each is announced (Announce::say) and kept, last 20, in the
// status bar's notice history menu.
class NoticeHost : public QWidget {
public:
    static constexpr int MaxShown = 3, HistorySize = 20, LifeMs = 4000;
    NoticeHost(QWidget *window, QWidget *anchor);
    NoticeCard *post(const Notice &notice);
    QList<NoticeCard *> cards() const;
    const QList<Notice> &history() const { return kept; }
    // The status bar button whose menu lists the history.
    QToolButton *historyButton(QWidget *parent);
    // Space kept free at the bottom of the anchor (the viewport HUD).
    int bottomReserve = 56;
    void relayout();
protected:
    bool eventFilter(QObject *, QEvent *) override;
private:
    friend class NoticeCard;
    void remove(NoticeCard *card);
    QPointer<QWidget> anchor;
    QList<QPointer<NoticeCard>> shown;
    QList<Notice> kept;
};

class NoticeCard : public QWidget {
public:
    NoticeCard(NoticeHost *host, const Notice &notice);
    const Notice &notice() const { return data; }
    bool paused() const { return pausedNow; }
    int remaining() const;
    void dismiss();
    bool dismissing() const { return leaving; }
    QRect actionRect() const;
    QRect closeRect() const;
    QSize sizeHint() const override;
    void enter();
protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
private:
    void startLife();
    NoticeHost *host;
    Notice data;
    QTimer life, tick;
    QElapsedTimer running;
    int left = 0;
    double alpha = 1, offset = 0;
    bool pausedNow = false, leaving = false;
};

// The command error banner: grows from 0 height under the workspace bar
// (never over the viewport) with Edit in Console and Dismiss, and Fix guide when
// `guide` can open one.
class ErrorBanner : public QWidget {
public:
    explicit ErrorBanner(QWidget *parent);
    void showError(const QString &command, const QString &detail, std::function<void()> guide = {});
    void dismiss();
    bool open() const { return target > 0; }
    QString command() const { return failed; }
    std::function<void(const QString &)> editInConsole;
    QPushButton *guideButton = nullptr, *editButton = nullptr, *dismissButton = nullptr;
    QLabel *label = nullptr;
private:
    void grow(int to);
    std::function<void()> openGuide;
    QString failed;
    int target = 0;
};

// "↓ n new lines" over a console the reader has scrolled back in; a click,
// or Ctrl+End, scrolls to the end (Standard).
class ConsoleJump : public QWidget {
public:
    explicit ConsoleJump(QAbstractScrollArea *console);
    void linesArrived(int lines, bool following);
    int unread() const { return count; }
    void jump();
    QPushButton *button = nullptr;
protected:
    bool eventFilter(QObject *, QEvent *) override;
private:
    void place();
    void sync();
    QAbstractScrollArea *area;
    int count = 0;
};

// Placeholder rows over a panel whose explicit read is pending; shown only if
// the read is still pending after 150 ms, then faded away when it answers.
class SkeletonRows : public QWidget {
public:
    static constexpr int Delay = 150;
    explicit SkeletonRows(QWidget *panel);
    void pending(bool on);
    bool showing() const { return isVisible(); }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QTimer delay;
};
