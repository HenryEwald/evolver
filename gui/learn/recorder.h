#pragma once
// D-297 Task 47: turns what the author does into steps. Pure logic: it is fed
// events and gives a list. RecordStage watches the app and feeds it.
//
// Events of one press, key or commit have the same `turn`. One turn gives one
// step, whichever of its sources is seen, and in whatever order.
#include <QJsonObject>
#include <QList>
#include <QString>

namespace Learn {

struct RecordEvent {
    enum Kind {
        Use,        // a control was pressed, or a value committed in it (value)
        Action,     // Shell::runAction starts one: target is its control, text its title
        Refused,    // that action was not carried out
        Command,    // sent to the engine: text
        Finished,   // the command ended: text is the outcome, "ok" or another
        Edit,       // a committed Design edit: text says what, target its field if known
        Workspace   // text is the workspace now shown; `workspace` the one it was in
    };
    Kind kind = Use;
    int turn = 0;
    QString workspace;   // "Evolve", "Editor" or "Design"
    QString target;      // as a step names it; may be empty
    QString text, value;
    QString origin;      // of an action or a command
};

class Recorder
{
public:
    struct Line {
        QString text;
        bool step = true;   // else something that failed and was left out
    };

    void add(const RecordEvent &);
    QList<Line> lines() const;
    QList<QJsonObject> steps() const;   // for Draft: action steps, marked "recorded"
    int count() const;

    // The agent's and the app's own commands are not the author's.
    static bool ignored(const QString &origin);

private:
    struct Entry {
        int turn = 0, id = 0;
        QString workspace, target, text, value, command, shown;
        bool direct = false;    // the control itself was seen
        bool own = false;       // a step also without a control
        bool edit = false, form = false, done = false;
        QString failure;        // a line of the list, not a step
        bool isStep() const { return failure.isEmpty() && (direct || own); }
    };
    Entry *at(int turn);
    Entry *before(int turn);    // the step before it
    Entry *insert(const RecordEvent &);
    static QString complete(const Entry &);
    static QString title(const Entry &);
    static QString text(const Entry &);

    QList<Entry> list_;         // in turn order
    int next_ = 1, running_ = 0;   // the entry whose command runs
};

} // namespace Learn
