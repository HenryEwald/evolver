#include "readonlyviewer.h"
#include "../viewport.h"
#include "../theme.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QVBoxLayout>

ReadonlyViewer::ReadonlyViewer() : QWidget(nullptr, Qt::Window)
{
    // D-EXP-9: parentless so the second viewport's action names never sit
    // under the main window; closing it must not keep or quit the application.
    setObjectName("readonlyViewer");
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_QuitOnClose, false);
    resize(900, 640);
    auto *outer = new QVBoxLayout(this);
    title = new QLabel;
    title->setObjectName("readonlyViewer_title");
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    outer->addWidget(title);
    view = new Viewport;
    view->setObjectName("readonlyViewer_viewport");
    view->setCameraMode(CameraMode::Local);
    view->setToolTip("Drag to rotate, wheel to zoom. Nothing here changes the model or the live session.");
    outer->addWidget(view, 1);
    auto *row = new QHBoxLayout;
    info = new QLabel;
    info->setObjectName("readonlyViewer_info");
    info->setWordWrap(true);
    info->setTextInteractionFlags(Qt::TextSelectableByMouse);
    close = new QPushButton("Close");
    close->setObjectName("readonlyViewer_close");
    close->setToolTip("Close this viewer. The sequence and the live session are unchanged.");
    row->addWidget(info, 1);
    row->addWidget(close, 0, Qt::AlignBottom);
    outer->addLayout(row);
    connect(close, &QPushButton::clicked, this, &QWidget::close);
}

void ReadonlyViewer::showFrame(const Fluid::DesignScene &scene, const QString &chip,
                               const StlExport::PreviewOverlay &overlay, const QString &name, qsizetype triangles)
{
    source = name;
    setWindowTitle("Read-only viewer - " + name);
    title->setText("Read-only viewer / " + name);
    info->setText(QString("%1 · %2 triangles\nRead-only: no edits, scripts, autosave or study launch. "
                          "The frame was read by a separate sandboxed engine.")
                      .arg(name, QLocale(QLocale::English, QLocale::UnitedStates).toString(qint64(triangles))));
    info->setStyleSheet(QString("color: %1;").arg(Theme::tokens(Theme::current()).mutedText.name()));
    // The design scene gives Local navigation something to orbit; the export
    // preview (drawn instead of it) is the frame itself.
    view->setDesignScene(scene);
    view->setExportPreview(scene, chip);
    view->setExportPreviewOverlay(overlay);
}

QString ReadonlyViewer::infoText() const { return info->text(); }
