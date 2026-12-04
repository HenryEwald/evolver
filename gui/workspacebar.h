#pragma once
// D-244: the fixed workspace bar under the native menu bar. Three labelled
// buttons in the order Evolve, Editor, Design, and the live model's name at
// the opposite end. It is part of the main window's menu widget, so no saved
// dock or toolbar state can move, hide or reorder it.
#include <QLabel>
#include <QWidget>
#include <functional>

class QToolButton;
class SelectionIndicator;

// A label that elides its text in the middle when narrow; the full text is in
// its tooltip and accessible description, shown on keyboard focus and copied
// with Ctrl+C.
class ElidedLabel : public QLabel {
public:
    explicit ElidedLabel(QWidget *parent=nullptr);
    void setFullText(const QString &text,const QString &detail);
    QString fullText() const { return full; }
    QString detail() const { return about; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
protected:
    void resizeEvent(QResizeEvent *) override;
    void focusInEvent(QFocusEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
private:
    void elide();
    QString full,about;
};

class WorkspaceBar : public QWidget {
public:
    explicit WorkspaceBar(QWidget *parent=nullptr);
    static QStringList names() { return {"Evolve","Editor","Design"}; }
    // A user's choice: a click, Enter, Return or Space on a button.
    std::function<void(int)> chosen;
    // Shows the shell's workspace; emits nothing.
    void setCurrent(int index);
    int current() const { return shown; }
    void setDesignDirty(bool dirty);
    void setLiveModel(const QString &name,const QString &detail);
    QToolButton *button(int index) const;
    ElidedLabel *liveModel() const { return model; }
    // D-252 S1: the pill that slides between the buttons on a change.
    SelectionIndicator *indicator() const { return pill; }
    // D-251: the open lesson's chip ("<title> · n/m" with a progress ring),
    // shown in every workspace while a lesson is open. A click opens the map.
    void setLessonChip(const QString &title,int done,int total,bool visible);
    QToolButton *lessonChip() const { return chip; }
    std::function<void()> lessonChipClicked;
protected:
    bool eventFilter(QObject *,QEvent *) override;
    void changeEvent(QEvent *) override;
private:
    void fitButtons();
    QToolButton *buttons[3]={};
    QLabel *caption=nullptr;
    QToolButton *chip=nullptr;
    ElidedLabel *model=nullptr;
    SelectionIndicator *pill=nullptr;
    int shown=0;
    bool designDirty=false;
};
