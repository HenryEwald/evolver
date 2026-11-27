#pragma once
#include <QTreeWidget>
#include <QWidget>
#include <functional>
class QLabel;
class QToolButton;

// Drag-to-reorder tree inside the rectangular Browser panel (D-176).
class DesignTree : public QTreeWidget {
public:
    std::function<void()> reordered;
    QRect contentRect(const QModelIndex &index) const;
protected:
    void dropEvent(QDropEvent *) override;
    void drawRow(QPainter *, const QStyleOptionViewItem &, const QModelIndex &) const override;
};

class BrowserOverlay : public QWidget {
public:
    explicit BrowserOverlay(QWidget *viewportCentre);
    ~BrowserOverlay() override;
    void setTriangleCount(qsizetype);
    QSize sizeHint() const override;
    std::function<void()> layoutRequested, collapseChosen;
    DesignTree *tree() const { return items; }
    void setCollapsed(bool);
    bool collapsed() const { return folded; }
    int foldedHeight() const;            // QA-024: header only
    int expandedMinimumHeight() const;   // QA-024: header and one row
    void updateMask();
    void setBottomInset(int pixels);    // rows the panel leaves free at the bottom of the viewport (the History bar)
    QRect panelRect() const;
    QRect headerRect() const;
protected:
    bool eventFilter(QObject *, QEvent *) override;
    void paintEvent(QPaintEvent *) override;
private:
    DesignTree *items = nullptr;
    QWidget *header = nullptr;
    QLabel *triangleCount = nullptr;
    QString triangleText = "0 triangles";
    bool folded = false;
    bool updating = false;
    int bottomInset = 0;
    QRect panel;
};
