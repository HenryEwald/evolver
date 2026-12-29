#pragma once
// D-297 Tasks 16 and 18: what a tutorial is about, with Start, Resume and Start
// over, and the quick guide to one control. Each stands beside the Learn
// window's page, or in its place when there is no room.
#include "learn/index.h"
#include "learn/quickguide.h"

#include <QPointer>
#include <QWidget>
#include <functional>

class QHBoxLayout;
class QLabel;
class QPushButton;
class QRadioButton;
class QScrollArea;

namespace Learn {

// The panel both share: a way back, contents that scroll, and buttons below.
class SidePane : public QWidget
{
public:
    void setBack(const QString &text);    // the text of the button that closes it
    virtual QWidget *mainButton() const = 0;
    std::function<void(const QString &lessonId)> chosen;   // a tutorial listed in it
    std::function<void()> back;

protected:
    SidePane(const QString &name, const QString &backName, const QString &label, QWidget *parent);
    void paintEvent(QPaintEvent *) override;
    void setContents(QWidget *contents);

    QHBoxLayout *foot_ = nullptr;

private:
    QScrollArea *scroll_ = nullptr;
    QPushButton *back_ = nullptr;
};

class DetailPane : public SidePane
{
public:
    explicit DetailPane(QWidget *parent = nullptr);

    void setEntry(const Entry &entry);
    const Entry &entry() const { return entry_; }
    void refresh();                       // reads progress()
    QWidget *mainButton() const override; // Resume when there is a run to resume, else Start

    // `runsOn` is the choice under Work on: "practice", "own", or empty when there is none.
    std::function<void(const Entry &, bool resume, const QString &runsOn)> start;
    // Task 39: Copy to my tutorials, on a bundled one.
    std::function<void(const Entry &)> copy;

private:
    Entry entry_;
    QString runsOn() const;
    QPointer<QLabel> state_;                       // rebuilt with the contents
    QPointer<QRadioButton> practice_, own_;
    QList<QPointer<class BeforeRow>> before_;
    QPushButton *start_ = nullptr, *resume_ = nullptr;
};

// The quick guide to one control.
class GuidePane : public SidePane
{
public:
    explicit GuidePane(QWidget *parent = nullptr);

    void setGuide(const QuickGuide &guide, const QString &manualUrl);   // no manual button without a URL
    const QuickGuide &guide() const { return guide_; }
    void refresh();                       // reads progress()
    QWidget *mainButton() const override;

    std::function<void(const QString &controlId)> showWhere, related;
    std::function<void(const QString &url)> openManual;

protected:
    void changeEvent(QEvent *) override;

private:
    void drawRelated();
    QuickGuide guide_;
    QPointer<QLabel> related_;                     // rebuilt with the contents
    QString manualUrl_;
    QList<QPointer<class BeforeRow>> tutorials_;
    QPushButton *show_ = nullptr, *manual_ = nullptr;
};

} // namespace Learn
