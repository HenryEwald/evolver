#pragma once
#include <QTreeWidget>
#include <QWidget>
#include <functional>
class QLabel;
class QToolButton;

// Drag-to-reorder tree with translucent backing behind each row's own text
// (RD-2, spec 5.3).
class DesignTree : public QTreeWidget {
public:
    std::function<void()> reordered;
    QRect backingRect(const QModelIndex &index) const;
protected:
    void dropEvent(QDropEvent *) override;
    void drawRow(QPainter *, const QStyleOptionViewItem &, const QModelIndex &) const override;
};

class BrowserOverlay : public QWidget {
public:
    explicit BrowserOverlay(QWidget *viewportCentre);
    DesignTree *tree() const { return items; }
    void setCollapsed(bool);
    bool collapsed() const { return folded; }
    void updateMask();
    QRegion rowRegion() const;
    QRect headerRect() const;
protected:
    bool eventFilter(QObject *, QEvent *) override;
private:
    DesignTree *items = nullptr;
    QWidget *header = nullptr;
    bool folded = false;
};
