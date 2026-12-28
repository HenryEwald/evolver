#pragma once
// D-297 Task 12: the Learn window. One non-modal instance per Shell, hidden
// (not deleted) on close, so it keeps its page.
#include <QDialog>
#include <QHash>
#include <QPointer>

class QLabel;
class QLineEdit;
class QListWidget;
class QStackedWidget;

namespace Learn {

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

    static constexpr int CompactBelow = 900;   // px: the rail shows icons only

protected:
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void showId(const QString &id);
    void fitRail();
    void recolour();
    void saveGeometryNow();

    QLineEdit *search_ = nullptr;
    QListWidget *rail_ = nullptr;
    QStackedWidget *pages_ = nullptr;
    QHash<QString, QLabel *> subject_;   // page id to the line that names currentId()
    QPointer<QWidget> returnFocus_;
    QString id_;
    bool compact_ = false, placed_ = false;
};

} // namespace Learn
