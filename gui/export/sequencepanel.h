#pragma once
// SE-FIT E3 (D-EXP-7): the Results dock "Sequence" tab. A folder of saved
// meshes (.fe/.dmp) is listed by the pure Sequence core and every frame is
// read in a disposable sandboxed headless engine (as the D-EXP-3 retained
// mesh), never in the live engine: the live revision, History and document
// are untouched. A frame is drawn through the viewport export-preview path.
// The frame index is an equilibrium index; there is no physical clock.
#include "sequence.h"
#include "stlexport.h"
#include "reviewoverlay.h"
#include "previewoverlay.h"
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <functional>
#include <memory>

class Shell;
class QWidget;
class QTemporaryDir;
class ReadonlyViewer;
namespace Fluid { struct DesignScene; }
namespace Mcp { class HeadlessWorkspace; class Policy; struct CommandOutcome; }

class SequenceController : public QObject
{
    Q_OBJECT
public:
    static SequenceController *of(Shell *shell);
    explicit SequenceController(Shell *shell);
    ~SequenceController() override;

    // Lists the folder and reads its frames one at a time in a separate
    // engine. False (with status()) when the folder does not exist.
    bool openFolder(const QString &directory);
    void setFilter(Sequence::Filter);
    void setOrder(Sequence::Order);
    void setLockCamera(bool on);
    void select(int frame);          // pauses playback
    void step(int delta);
    void play();
    void pause();

    QString folder() const { return dir; }
    Sequence::Filter filter() const { return filt; }
    Sequence::Order order() const { return ord; }
    bool lockCamera() const { return locked; }
    const Sequence::Listing &listing() const { return frames; }
    const Sequence::Playback &playback() const { return pb; }
    bool reading() const { return readIndex >= 0; }
    int readerEngines() const { return readersAlive; }
    QString status() const { return message; }
    // Triangles of a Ready frame's preview, -1 otherwise.
    int frameTriangles(int frame) const;
    // The frame whose geometry the preview shows (the current frame, or the
    // last Ready frame before it while a gap is selected); -1 when none.
    int shownFrame() const;
    // The bounds the preview camera is fitted to: the union of all Ready
    // frames when the camera is locked, else the shown frame's own.
    bool previewBounds(double low[3], double high[3]) const;

    // SE-FIT E5 (D-EXP-8): overlays from the reader engine's own numbers.
    void setCurvatureColour(bool on);
    void setFixedScale(bool on);       // one range over all Ready frames, else per frame
    void setShowCentroid(bool on);
    bool curvatureColour() const { return colourOn; }
    bool fixedScale() const { return fixedOn; }
    bool showCentroid() const { return centroidOn; }
    // Overlay results of a Ready frame; nullptr otherwise.
    const ReviewOverlay::Curvature *curvatureOf(int frame) const;
    const QVector<ReviewOverlay::Centroid> *centroidsOf(int frame) const;
    const ReviewOverlay::MassCenter *massCenterOf(int frame) const;
    QString overlayProblemOf(int frame) const;   // why the overlay read failed ("" when read)
    // The legend range the preview uses for frame (fixed or per frame); false when none.
    bool curvatureRange(int frame, double *low, double *high) const;
    // The panel's text for the shown frame (curvature, centroid, mass center).
    QString curvatureText() const;
    QString centroidText() const;
    QString massCenterText() const;

    std::function<QString()> chooseFolder;   // route hook; empty string on cancel
    int tickMs = 700;                        // one equilibrium per tick

    QWidget *buildView();
    bool previewShown() const { return previewOn; }
    void updatePreview();
    void fitPage();
    // SE-FIT E4 (D-EXP-9): opens (or refreshes) the read-only viewer window with
    // a snapshot of the shown frame's preview; nullptr when no frame is shown.
    ReadonlyViewer *openViewer();
    ReadonlyViewer *viewerWindow() const;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    void changed();

private:
    struct Cached {
        Sequence::State state = Sequence::State::Unread;
        QString problem;
        StlExport::Plan plan;
        double low[3] = {0, 0, 0}, high[3] = {0, 0, 0};
        QString overlayProblem;                       // the overlay read failed (frame still Ready)
        ReviewOverlay::Curvature curvature;
        QVector<double> values;                       // per plan triangle, NaN = no data
        QVector<ReviewOverlay::Centroid> centroids;
        ReviewOverlay::MassCenter mass;
    };
    const Cached *readyCache(int frame) const;
    // The preview of the shown frame (scene, chip, overlay); false when none.
    bool framePreview(Fluid::DesignScene *scene, QString *chip, StlExport::PreviewOverlay *po) const;
    QPointer<QWidget> viewer;   // a ReadonlyViewer (incomplete type here)
    void readOverlay();
    void overlayDone(const QString &path, const Mcp::CommandOutcome &r);
    void relist();
    void readNext();
    void pumpReader();
    void readerState(const QJsonObject &values, const QString &error);
    void readerPage(const QJsonObject &page, const QString &error);
    void finishFrame(const QString &problem);
    void closeReader();
    void stopReading();
    void tick();

    QPointer<Shell> shell;
    QPointer<QWidget> view;
    bool previewOn = false;
    QString dir, message;
    Sequence::Filter filt = Sequence::Filter::FeAndDmp;
    Sequence::Order ord = Sequence::Order::Key;
    bool locked = true;
    bool colourOn = true, fixedOn = true, centroidOn = true;
    ReviewOverlay::FrameRead overlay;   // the frame being read
    QString overlayNote;
    Sequence::Listing frames;
    Sequence::Playback pb;
    QHash<QString, Cached> cache;    // by file name, kept across filter and order changes
    QTimer timer;
    // Reader: one disposable headless engine, replaced after a frame it refused.
    Mcp::HeadlessWorkspace *headless = nullptr;
    std::shared_ptr<Mcp::Policy> policy;
    std::shared_ptr<QTemporaryDir> scratch;
    int readersAlive = 0;
    int readIndex = -1;              // listing index being read
    QString readName, pageType;
    StlExport::Source source;
    qint64 offset = 0;
    quint64 attempt = 0;
    int waits = 0;
};
