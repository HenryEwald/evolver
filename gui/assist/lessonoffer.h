#pragma once
// D-297 Task 53: the tutorial an attached agent offers (lesson_offer). It shows
// as a card in the Chat tab with Start and Save. Only the user can press these:
// guard() is the reason the agent may not. An offer that is not saved goes when
// the agent's session ends, or when the tutorial is closed if it is open then.
#include "learn/index.h"

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <memory>
#include <optional>
#include <vector>

class QTemporaryDir;
class QWidget;
class Shell;

namespace Learn { class Draft; }

namespace Assist {

class ChatQueue;

class LessonOffer : public QObject
{
public:
    static constexpr int NoteLimit = 300, TitleLimit = 120, DetailsHeight = 180;

    // The window's one offer book, made at first use.
    static LessonOffer &of(Shell &shell);
    ~LessonOffer() override;

    // Shows a draft that passed lesson_draft's checks; `basedOn` holds ids of
    // bundled tutorials. The draft gets an id of its own. Returns offer-<n>, or
    // empty with *why set. A new offer takes the place of the last one, except
    // while the user is in that tutorial and has not saved it.
    QString offer(Learn::Draft &draft, const QStringList &basedOn, const QString &note, QString *why);
    // {id, lesson, title, state: offered|started|finished, step?, saved} for
    // tutorial_state; empty when there is none.
    QJsonObject state() const;
    // Why the agent may not press this control; empty when it is not one of the
    // controls that start or save a tutorial.
    QString guard(const QString &object) const;

    QWidget *card();   // for the Chat tab
    void start();
    bool save(QString *why = nullptr);
    void endSession();

private:
    struct Offer {
        QString id, note;
        QStringList basedOn;
        Learn::Entry entry;
        QString draftPath;   // the lesson file as offered
        bool saved = false, ended = false;
    };
    explicit LessonOffer(Shell &shell);
    bool open() const;       // the offered tutorial is the one in the player
    void drop();
    void refresh();
    void rebuild();

    Shell &shell_;
    QPointer<ChatQueue> chat_;
    std::optional<Offer> offer_;
    // The files of every offer: the player may still read those of an earlier one.
    std::vector<std::unique_ptr<QTemporaryDir>> folders_;
    QPointer<QWidget> card_;
    QTimer timer_;
    QString shown_, message_;
    int next_ = 0;
};

}  // namespace Assist
