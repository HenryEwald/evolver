#pragma once
// D-297 Task 16: what a tutorial is about, with Start, Resume and Start over.
// It stands beside the Learn window's page, or in its place when there is no room.
#include "learn/index.h"

#include <QPointer>
#include <QWidget>
#include <functional>

class QLabel;
class QPushButton;
class QScrollArea;

namespace Learn {

class DetailPane : public QWidget
{
public:
    explicit DetailPane(QWidget *parent = nullptr);

    void setEntry(const Entry &entry);
    const Entry &entry() const { return entry_; }
    void refresh();                       // reads progress()
    void setBack(const QString &text);    // the text of the button that closes it
    QWidget *mainButton() const;          // Resume when there is a run to resume, else Start

    std::function<void(const Entry &, bool resume)> start;
    std::function<void(const QString &lessonId)> chosen;   // one listed under Before this
    std::function<void()> back;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    Entry entry_;
    QScrollArea *scroll_ = nullptr;
    QPointer<QLabel> state_;                       // rebuilt with the contents
    QList<QPointer<class BeforeRow>> before_;
    QPushButton *back_ = nullptr, *start_ = nullptr, *resume_ = nullptr;
};

} // namespace Learn
