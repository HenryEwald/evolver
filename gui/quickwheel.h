// Viewport shortcut surface over the existing context actions.
#pragma once
#include <QMenu>
#include <QPointer>
#include <array>

class QAbstractButton;

class QuickWheel final : public QMenu {
public:
    using QMenu::QMenu;
    void bind(int sector, const QString &label, const QString &icon, QAction *);
    void bind(int sector, const QString &label, const QString &icon, QAbstractButton *);
    void openWheel(const QPoint &global, const QString &context);
    QStringList shortcuts() const;
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void leaveEvent(QEvent *) override;
    bool event(QEvent *) override;
private:
    struct Entry {
        QString label;
        QIcon normal, highlighted;
        QPointer<QAction> action;
        QPointer<QAbstractButton> button;
        bool enabled() const;
        bool checked() const;
        QString tip() const;
    };
    std::array<Entry,8> entries;
    QString caption;
    int hover = -1, pressed = -1, chosen = -1;
    int hit(QPointF) const;
    void choose(int);
    void highlight(int);
};
