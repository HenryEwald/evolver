#pragma once
#include "meshdistribution.h"
#include <QWidget>
#include <optional>
// SE-FIT C5, Screen 08: one or two distributions over the same bins. Painting
// only; the caller says which one describes the current mesh.
class DistributionPlot : public QWidget {
public:
    struct Content {
        std::optional<Fluid::Histogram> before, after;   // equal bin edges
        double factor = 1, marker = NAN;                 // shown value = model value * factor; marker in model units
        QString unit; bool outdated = false;
    };
    explicit DistributionPlot(QWidget *parent = nullptr);
    void setContent(const Content &);
    QSize sizeHint() const override { return {240, 130}; }
    QSize minimumSizeHint() const override { return {160, 130}; }
protected:
    void paintEvent(QPaintEvent *) override;
    bool event(QEvent *) override;
private:
    QRectF area() const;
    Content c;
};
