#pragma once
// D-297 Task 17: search results in the Learn window, in place of the page.
#include "ide/manualindex.h"
#include "learn/search.h"

#include <QSet>
#include <QWidget>
#include <functional>

class QLabel;
class QListWidget;

namespace Learn {

// Three sections (Tutorials, Quick guides for controls, Manual) in one list,
// then "Ask the agent" while one is attached. The search field keeps the
// focus and passes its keys to handleKey().
class SearchResults : public QWidget
{
public:
    static constexpr int SectionRows = 8;   // more than this are behind a "Show all" row

    explicit SearchResults(QWidget *parent = nullptr);
    void setText(const QString &text);
    QString text() const { return text_; }
    // Up, Down, Page Up, Page Down and Enter. False for any other key.
    bool handleKey(int key);
    void openCurrent();

    // Loads the manual, a file per event-loop turn. A search does not wait for
    // it: its manual rows follow. manual() loads what is left.
    void loadManual(const QString &folder);
    const Ide::ManualIndex &manual();

    std::function<bool()> agentAttached;
    std::function<void(const Match &)> chosen;
    std::function<void(const QString &text)> askAgent;

    // For checks: what a row of the list is.
    enum Row { Header, Result, More, Ask };
    static constexpr int RowRole = Qt::UserRole, MatchRole = Qt::UserRole + 1;   // MatchRole: the place in matches()
    const QList<Match> &matches() const { return matches_; }

protected:
    void changeEvent(QEvent *event) override;

private:
    void fill();
    void addManual();
    bool agentIsHere() const;

    Ide::ManualIndex manual_;
    QString text_;
    QList<Match> matches_;
    QSet<int> all_;   // the kinds shown whole
    bool asks_ = false;   // the list ends with "Ask the agent"
    QLabel *none_ = nullptr;
    QListWidget *list_ = nullptr;
};

} // namespace Learn
