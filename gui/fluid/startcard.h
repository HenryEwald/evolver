#pragma once
#include <QFrame>
class Shell;

// Session-only guidance for an empty Design; actions retain their normal owners.
class StartCard : public QFrame {
public:
    StartCard(QWidget *parent, Shell *owner);
    bool dismissed() const { return sessionDismissed; }
    QSize sizeHint() const override;
    // QA-024: the compact form hides the one-line descriptions so the card
    // still fits a short Design viewport. These give either form's size
    // whatever form is shown now.
    void setCompact(bool);
    bool compact() const { return compactForm; }
    QSize formSizeHint(bool compactSize) const;
    int formMinimumHeight(bool compactSize) const;
protected:
    void changeEvent(QEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;
private:
    void refreshTheme();
    Shell *shell;
    int descriptionHeight() const;
    bool sessionDismissed = false;
    bool compactForm = false;
    QList<QWidget *> descriptions;
};
