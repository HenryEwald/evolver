#pragma once
// D-259 (CAD import): the Import dialog (mockup tab "1 · Import"). It reads
// the file on a worker thread as soon as it opens, shows a preview and the
// file check list, and on OK hands back the part in SI and the placement
// the ReferenceBody records. STEP and IGES need the CAD import component.
#include "importjob.h"
#include <QDialog>
class QComboBox;
class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QProgressBar;
class QDialogButtonBox;
namespace Cad {
class MeshPreview;
class ImportDialog : public QDialog {
public:
    // designLengthSI: metres per design length unit (for the placement origin).
    ImportDialog(const QString &path, double designLengthSI, QWidget *parent = nullptr);
    ~ImportDialog() override;
    bool ready() const { return loaded.has_value() && faces.has_value(); }   // read and faces recognised
    QString failure() const { return why; }
    RefData data() const;                     // SI, with the chosen units
    Fluid::ReferenceBody body() const;        // name, source, up and origin; id and cache are the caller's
    QString units() const;
    // Text for the dialog's formats line and the file dialog filter.
    static QString formatsLine(bool helper);
    static QString fileFilter(bool helper);
    // The unit whose reading of the box size is most plausible for a part
    // on a lab bench: tiny boxes are metres, the rest millimetres.
    static QString guessUnits(const MeshReport &fileUnits);
    static QStringList checkLines(const MeshReport &);
    // "4 faces recognised: 1 plane, 1 cylinder, ..." for the file check.
    static QString facesLine(const QVector<RefFace> &);
    std::function<void()> settled;            // called once the read finishes or fails (routes)
private:
    void refresh();
    void startFaces();
    QString path;
    double designLengthSI = 1e-3;
    ImportJob job, faceJob;
    std::optional<RefData> loaded;            // file units, unscaled
    std::optional<QVector<RefFace>> faces;    // SI, recognised with facesUnits
    QString facesUnits;
    bool settledOnce = false;
    bool fromHelper = false;                  // STEP or IGES through evolver-cadimport
    QString why;
    QComboBox *unitsBox = nullptr, *upBox = nullptr, *placeBox = nullptr;
    QCheckBox *healBox = nullptr;
    QDoubleSpinBox *accuracyBox = nullptr;
    QLabel *status = nullptr, *bodies = nullptr, *formats = nullptr, *sizeLabel = nullptr;
    QListWidget *checks = nullptr;
    QProgressBar *progressBar = nullptr;
    QDialogButtonBox *buttons = nullptr;
    MeshPreview *preview = nullptr;
};
// True for the extensions the built-in readers handle.
bool isMeshFile(const QString &path);
// True for STEP and IGES (the helper's formats).
bool isCadFile(const QString &path);
}
