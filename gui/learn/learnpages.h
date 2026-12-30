#pragma once
// D-297 Task 13: the contents of the Learn window's pages.
#include "learn/autosave.h"
#include "learn/library.h"

#include <QWidget>
#include <functional>

class QButtonGroup;
class QLabel;
class QProgressBar;
class QPushButton;
class QVBoxLayout;

namespace Learn {

class CardGrid;

// Continue, Start here, four ways in and Next for you.
// The bundled tutorials, topics or guides on `page`.
int countOn(const QString &page);

class HomePage : public QWidget
{
public:
    explicit HomePage(QWidget *parent = nullptr);
    void refresh();   // reads progress(); the window calls it when that changes and when it opens

    std::function<void(const QString &lessonId)> chosen;   // a card
    std::function<void(const QString &lessonId)> resume;   // Continue
    std::function<void(const QString &page)> showPage;     // a way in

private:
    void addCard(CardGrid *grid, const Entry &entry);

    QVBoxLayout *column_ = nullptr;
    QWidget *continue_ = nullptr, *next_ = nullptr;
    QLabel *continueTitle_ = nullptr, *continueNote_ = nullptr;
    class LevelBadge *continueLevel_ = nullptr;
    QProgressBar *continueBar_ = nullptr;
    CardGrid *nextGrid_ = nullptr;
    QString continueId_, nextId_;
};

// Tools or Problems: the category's tutorials in sections by group, filtered by
// level and, for Tools, by workspace. The filters last as long as the window.
class CatalogPage : public QWidget
{
public:
    explicit CatalogPage(const QString &category, QWidget *parent = nullptr);
    void refresh();   // as HomePage::refresh

    std::function<void(const QString &lessonId)> chosen;
    std::function<void()> findControl;   // the way to the quick guides

protected:
    void changeEvent(QEvent *event) override;

private:
    struct Section { QWidget *box; QLabel *count; QList<QPair<const Entry *, class LessonCard *>> cards; };
    QButtonGroup *addFilter(const QString &name, const QString &label, const QStringList &values, const QStringList &texts);
    void applyFilters();
    void clearFilters();
    void recolour();

    QLayout *filters_ = nullptr;
    QButtonGroup *workspace_ = nullptr, *level_ = nullptr;   // workspace_ is null on Problems
    QList<Section> sections_;
    QWidget *none_ = nullptr;
};

// Every topic that has tutorials, each with its count and its path of steps.
class TopicsPage : public QWidget
{
public:
    explicit TopicsPage(const Index &index, QWidget *parent = nullptr);   // the index must outlive the page
    void refresh();

    std::function<void(const QString &lessonId)> chosen;

private:
    struct Path { const Topic *topic; QLabel *done; int minutes; QList<class PathStep *> steps; };
    QList<Path> paths_;
};

// The fix guides as rows of symptom and likely cause, in sections by workspace.
class FixPage : public QWidget
{
public:
    explicit FixPage(const Index &index, QWidget *parent = nullptr);
    void refresh();

    std::function<void(const QString &lessonId)> chosen;

private:
    QList<class LessonRow *> rows_;
};

// The tutorials of the user's library folder, read again at each refresh().
class MinePage : public QWidget
{
public:
    explicit MinePage(QWidget *parent = nullptr);
    void refresh();
    const QList<Entry> &entries() const { return entries_; }

    std::function<void(const Entry &)> chosen;
    std::function<QString()> folder;
    std::function<bool()> agentAttached;   // Ask the agent shows while it says so
    std::function<void()> askAgent;
    // Phase 6 (Tasks 38 to 45) sets these. Until then their buttons are not there.
    std::function<void()> make;
    std::function<void()> importFile;   // Task 48
    // Tutorials that do not load yet: edit() opens them. Task 39.
    std::function<QList<Library::Unfinished>()> unfinished;
    // Drafts a window that did not close left behind.
    std::function<QList<Autosave::Left>()> kept;
    std::function<void(const QString &file)> recover, discardKept;
    std::function<void(const Entry &)> edit, share, remove;

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void build();
    void showAgent();

    QList<Entry> entries_;
    QList<Library::Unfinished> unfinished_;
    QList<Autosave::Left> kept_;
    QStringList shown_;   // what the rows were built from
    QList<class LessonRow *> rows_;
    QWidget *list_ = nullptr;
    QLabel *none_ = nullptr;
    QPushButton *make_ = nullptr, *import_ = nullptr, *ask_ = nullptr;
    class QTimer *poll_ = nullptr;
};

} // namespace Learn
