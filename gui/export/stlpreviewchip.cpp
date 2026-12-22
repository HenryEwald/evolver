// SE-FIT Screen 12 (D-EXP-5): Viewport member kept beside the export code.
#include "../viewport.h"
#include "../theme.h"
#include <QPainter>
#include <algorithm>

// Drawn over the export preview in the upper left, like a view title.
void Viewport::paintExportPreviewChip(QPainter &painter)
{
    if (exportPreviewChip.isEmpty()) return;
    const auto &t = Theme::tokens(Theme::current());
    painter.save();
    QFont font = painter.font();
    const QFontMetrics fm(font);
    const QStringList lines = exportPreviewChip.split('\n');
    int w = 0;
    for (const auto &l : lines) w = std::max(w, fm.horizontalAdvance(l));
    const int pad = 8, lineH = fm.height();
    const QRect box(12, 12, w + 2 * pad, lines.size() * lineH + 2 * pad - 2);
    QColor ground = t.raised; ground.setAlphaF(0.92);
    painter.setPen(QPen(t.border, 1));
    painter.setBrush(ground);
    painter.drawRoundedRect(QRectF(box).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
    for (int i = 0; i < lines.size(); ++i) {
        painter.setPen(i == 0 ? t.text : t.mutedText);
        painter.drawText(QRect(box.left() + pad, box.top() + pad + i * lineH, w, lineH), Qt::AlignLeft | Qt::AlignVCenter, lines[i]);
    }
    painter.restore();
}
