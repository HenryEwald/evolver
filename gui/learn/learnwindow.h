#pragma once
// D-297 Task 12: the Learn window. One non-modal instance per Shell, hidden
// (not deleted) on close, so it keeps its page.
#include "learn/index.h"

#include <QDialog>
#include <QPointer>
#include <QUrl>
#include <functional>

class QLineEdit;
class QListWidget;
class QStackedWidget;

namespace Help { struct Entry; }

class Shell;

namespace Learn {

class CatalogPage;
class DetailPane;
class GuidePane;
class FixPage;
class HomePage;
class MinePage;
class SearchResults;
class SidePane;
class TopicsPage;
struct Match;

// Opens and starts a tutorial, or resumes it: the one way for Learn and for a
// tutorial an agent offers. `runsOn` is "practice", "own" or empty. On the user's
// own model the start saves a checkpoint first.
bool startTutorial(Shell &shell, const Entry &entry, bool resume, const QString &runsOn, QString *why = nullptr);

class LearnWindow : public QDialog
{
public:
    explicit LearnWindow(QWidget *parent = nullptr);
    ~LearnWindow() override;

    // Shows (or raises) the window at `page`. With an `id` (lesson or help
    // catalog id) and no page, at the page that holds it. With neither, at the
    // last page; Home the first time.
    void open(const QString &page = {}, const QString &id = {});
    QString currentPage() const;
    QString currentId() const { return id_; }   // what the last way in asked for, until the page changes
    bool compactRail() const { return compact_; }

    // Start (or Start over), Resume and Continue. The shell hides this window
    // and starts the tutorial.
    std::function<void(const Entry &, bool resume, const QString &runsOn)> startLesson;
    // Shows what a tutorial is about, on the page that is open.
    void showEntry(const Entry &entry);
    // The quick guide to a control, on the page that is open.
    void showGuide(const Help::Entry &control);
    // Show me where. The shell hides this window and rings the control.
    std::function<void(const Help::Entry &)> showWhere;
    // The answers to the search field. The shell connects its manual and agent.
    SearchResults *results() const { return results_; }
    std::function<void(const Entry &)> copyLesson;   // Copy to my tutorials
    void refreshPages();                            // progress or the library changed
    std::function<void(const QUrl &)> openManual;   // replaces the system browser in checks
    MinePage *mine() const { return mine_; }   // the shell connects its folder, agent and commands

    static constexpr int CompactBelow = 900;   // px: the rail shows icons only
    static constexpr int DetailBeside = 1240, DetailWidth = 360;   // px: narrower, the details take the page's place

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void showPage(const QString &page);
    void buildPage(int row);
    void showId(const QString &id);
    void fitRail();
    void countRail();
    void fitDetail();
    void closeDetail();
    void showSide(SidePane *pane, const QString &id);
    void openUrl(const QUrl &url);
    bool searching() const;
    void openResult(const Match &match);
    void recolour();
    void saveGeometryNow();

    QLineEdit *search_ = nullptr;
    QListWidget *rail_ = nullptr;
    QStackedWidget *pages_ = nullptr;
    QList<std::function<void()>> builders_;   // by rail row; empty once the page is built
    HomePage *home_ = nullptr;   // like the other pages but My tutorials, null until it is built
    QList<CatalogPage *> catalogs_;   // Tools and Problems
    TopicsPage *topics_ = nullptr;
    FixPage *fix_ = nullptr;
    MinePage *mine_ = nullptr;
    DetailPane *detail_ = nullptr;
    GuidePane *guide_ = nullptr;
    SidePane *side_ = nullptr;   // detail_ or guide_: the one shown while details_
    SearchResults *results_ = nullptr;   // in place of pages_ while the search field has text
    QPointer<QWidget> returnFocus_, chosenFrom_;   // what opened the details
    QString id_;
    bool compact_ = false, placed_ = false, details_ = false;
};

} // namespace Learn
