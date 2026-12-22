#pragma once
// SE-FIT E4 (D-EXP-9): a read-only viewer window for one saved frame. It holds
// a second Viewport in Local camera mode that paints a snapshot of the frame's
// preview scene through the shared renderer. It has no engine, no document, no
// History, no command input and no save: Local navigation never submits a
// command (MD-7), and the frame was read by the sandboxed reader engine.
#include "previewoverlay.h"
#include "../fluid/designscene.h"
#include <QWidget>
class QLabel;
class QPushButton;
class Viewport;

class ReadonlyViewer : public QWidget
{
public:
    ReadonlyViewer();
    // Replaces the shown snapshot. scene/chip/overlay are copied.
    void showFrame(const Fluid::DesignScene &scene, const QString &chip, const StlExport::PreviewOverlay &overlay,
                   const QString &source, qsizetype triangles);
    Viewport *viewport() const { return view; }
    QString sourceName() const { return source; }
    QString infoText() const;
private:
    Viewport *view = nullptr;
    QLabel *title = nullptr, *info = nullptr;
    QPushButton *close = nullptr;
    QString source;
};
