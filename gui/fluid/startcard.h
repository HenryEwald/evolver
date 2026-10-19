#pragma once
#include <QFrame>
class Shell;

// Session-only guidance for an empty Design; actions retain their normal owners.
class StartCard : public QFrame {
public:
    StartCard(QWidget *parent, Shell *owner);
    bool dismissed() const { return sessionDismissed; }
    QSize sizeHint() const override;
protected:
    void changeEvent(QEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;
private:
    void refreshTheme();
    Shell *shell;
    bool sessionDismissed = false;
};
