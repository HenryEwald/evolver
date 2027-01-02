#pragma once
#include "fluid/sketchsolver.h"
#include "fluid/sketchcontroller.h"
#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QStringList>
#include <QVector3D>
#include <QElapsedTimer>
#include <QPixmap>
#include <QMargins>
#include <functional>
#include "camera.h"
#include "snapshot.h"
#include "scenerenderer.h"
#include "navigationcontroller.h"
#include "viewcube.h"
#include "entrance.h"
#include "sectiontool.h"
#include "fluid/gizmo.h"
#include "fluid/commandhandles.h"
#include "fluid/designsection.h"
#include "export/previewoverlay.h"

// The engine's own display settings, as published in the state snapshot's
enum class CameraMode { Engine, Local };
// `display` block (phase 17, D-055). The viewport reads them; it never assumes
// one. `known` stays false until the engine has published a block, and until
// then the widget draws exactly the way phase 09 did.
// The integrated viewport (phase 09). It renders the engine's own complete
// geometry snapshots and shares the engine's camera; it never re-derives a
// coordinate and never repeats a transformation the manifest says graphgen
// already applied. Until a snapshot arrives it keeps the phase-03 provisional
// GPU fixture, which is labelled as such and is never engine geometry.
class Viewport : public QOpenGLWidget, protected QOpenGLFunctions
{
public:
    explicit Viewport(QWidget *parent = nullptr);
    ~Viewport() override;

    QString renderer, version, failure;
    QString notice = "No engine connected";
    bool drawsFixture=true;   // false: an empty view shows only its notice (the Editor preview)
    bool liveFrame = false;   // D-204: the snapshot is a provisional frame of a running command
    // T4 (FIX-091): why the shown picture no longer matches the model; empty
    // while it does. Viewing and navigation go on; picks are refused.
    QString historical;
    void setHistorical(const QString &why) { if (historical != why) { historical = why; update(); } }
    QString emptyModelNote;   // why the loaded model has no geometry, shown with an empty snapshot
    int frames = 0;
    int grantedSamples = -1;
    ViewPresentation presentation;
    class ViewportHud *hud=nullptr;
    void setPresentation(const ViewPresentation &);
    QMatrix4x4 projectionMatrix() const;
    // D-313 (viewportarrival.cpp): a new model is drawn in, the one before it
    // fades, and the picture glides when a panel beside it opens. Only the
    // Evolve view asks for it; the Editor's preview changes on every key.
    void startArrivals();
    QString modelSource;               // what the next snapshot shows; the shell sets it
    // D-316: another design document is drawn in, once a page change over the
    // view has ended. An edit of the same design never moves.
    void presentDesign();
    void arriveAfter(QWidget *page);  // an entrance waits until this page change has ended
    void knowSource(const QString &source);   // a model seen before only crossfades
    // The scene, and the cube over it, as separate pictures (reshape.cpp).
    QImage sceneWithoutCube();
    QPixmap cubePicture(QRectF *area) const;
    const Entrance::Frame &arrivalFrame() const { return shown; }
    bool cubePictureMissing() const { QRectF area; return cubePicture(&area).isNull(); }
    void holdArrival(bool);            // nothing moves while the panels arrive
    bool arrivalHolding() const { return arrivalHeld; }
    bool arriving() const;
    bool arrivalPainted() const { return arrivalDrawn; }   // a frame of the newest model was drawn
    bool presentsModel() const;        // a model, or the picture of the one just closed
    void finishArrival();
    void expectReframe();
    double barDrop() const; QPoint barShift() const;   // the control bar on its way            // 1: the control bar is below the view, 0: in place
    QMatrix4x4 restingProjection() const;   // without the picture's own movement
    CameraMode cameraMode=CameraMode::Engine;
    void setCameraMode(CameraMode);
    void setGhostScene(const Fluid::DesignScene &scene) {ghostGeometry=scene;update();}
    // SE-FIT Screen 12 (D-EXP-5): the STL export plan, drawn instead of the live
    // surface while the Export STL tab shows it; an empty scene restores the surface.
    void setExportPreview(const Fluid::DesignScene &scene,const QString &chip,const QStringList &copyNames={}) {exportPreview=scene;exportPreviewChip=chip;exportPreviewCopyNames=copyNames;exportPreviewOverlay={};update();}
    // SE-FIT E5 (D-EXP-8): legend and markers over the export preview; set after setExportPreview, which clears it.
    void setExportPreviewOverlay(const StlExport::PreviewOverlay &o) {exportPreviewOverlay=o;update();}
    const StlExport::PreviewOverlay &exportPreviewOverlayState() const {return exportPreviewOverlay;}
    bool showingExportPreview() const {return !exportPreview.triangles.isEmpty();}
    const Fluid::DesignScene &exportPreviewScene() const {return exportPreview;}
    const QString &exportPreviewChipText() const {return exportPreviewChip;}
    // D-EXP-6: what the last painted frame labelled, for the route.
    QStringList exportPreviewLabelTexts; QVector<QRectF> exportPreviewLabelBoxes; QRect exportPreviewChipBox;
    QRectF exportPreviewLegendBox;   // D-EXP-8: the overlay plate of the last painted frame
    int ghostTriangles() const {return int(ghostGeometry.triangles.size());}
    void setDesignScene(const Fluid::DesignScene &);
    const Fluid::DesignScene &designScene() const {return designGeometry;}
    // Local Design section plane: drawn by discarding fragments, never sent to the engine or saved.
    void setDesignSection(const Fluid::DesignSection &section){designSection=section;update();}
    const Fluid::DesignSection &designSectionState() const {return designSection;}
    // Called after setDesignScene so the section panel can re-read the bounds.
    std::function<void()> designSceneChanged;
    Fluid::Id designSelected;
    Fluid::Vec3 designAnchor;
    bool designRotate=false;
    bool designGizmoEnabled = false;
    std::function<void(const Fluid::DesignPick &)> designPicked;
    std::function<bool()> designPickFacesOnly;
    std::function<bool(int)> designDragStarted;
    std::function<void(int,double,double,bool)> designDragged;
    std::function<void(QPainter &)> designOverlay;   // display-only Design drawing above the scene
    QVector<std::array<float, 6>> designAxisHighlights;
    QVector<Fluid::CommandHandle> commandHandles;
    // Task 37: anchor markers (design coordinates), the hover pick that moves
    // them and the Design keys a panel claims before navigation.
    QVector<Fluid::Vec3> designMarkers;
    std::function<void(const Fluid::DesignPick &)> designHoverPicked;
    std::function<bool(int key, Qt::KeyboardModifiers)> designKey;
    std::function<bool(int)> commandHandleStarted;
    std::function<void(double)> commandHandleDragged;
    QPointF commandHandlePixel(int index) const;
    QPointF designAxisPixel(int axis) const;
    // Display-only Design guides (Task 23a). The ground grid on z = 0 follows
    // presentation.grid, which is on by default in Design; the origin axes
    // always show. Create Sketch offers the three origin planes for picking.
    bool designPlanePick = false;
    bool designFacePickOnly = false;
    int designPlaneHover = -1;          // Fluid::OriginPlane under the cursor, -1 none
    void setDesignPlanePick(bool);
    std::function<void(int plane)> designPlanePicked;
    std::function<void(const Fluid::DesignPick &)> designSketchFacePicked;
    std::function<void()> designPlanePickCancelled;
    double designGridStep() const;
    double designGridHalfSize() const;
    double designPlaneHalfSize() const;
    double designPositiveAxisLength() const;
    QPolygonF designOriginArrow(int axis) const;
    std::function<void(qsizetype)> designTriangleCountChanged;
    int designGridLines() const { return designGridLineCount; }
    bool designAxesDrawn() const { return designAxesPainted; }
    std::function<void(bool on)> designPlanePickChanged;
    // The colour every viewport frame clears to; the Design guides are chosen
    // against it in every theme.
    static constexpr float designClear[3] = {.08f, .10f, .14f};
    struct DesignGuideColours { QColor background, minor, major, axis[3], plane[3], origin; };
    static DesignGuideColours designGuideColours();

    // Adopt one complete published snapshot, including the camera the engine
    // published with it. A local preview in progress is not overwritten.
    void setSnapshot(const Snapshot &snapshot, quint64 generation = 0);
    // Adopt the engine's published display settings. Nothing is inferred: a
    // setting the engine has not published keeps its previous value, and the
    // block as a whole is marked unknown until one arrives.
    void setDisplay(const DisplayState &);
    const DisplayState &display() const { return settings; }
    // What this renderer cannot honour, in the engine's own spellings, so an
    // unsupported capability is visible rather than silently approximated.
    static QStringList unsupportedDisplayFeatures();
    // What the last rebuild actually emitted, for acceptance evidence: the
    // triangles painted (a two-sided facet contributes two), the wireframe
    // segments, and the labels the engine's label flags asked for.
    int paintedTriangles() const { return sceneRenderer.paintedTriangles(); }
    int paintedSegments() const { return sceneRenderer.paintedSegments(); }
    const SceneRenderer &renderEvidence() const { return sceneRenderer; }
    QString presentationNotice() const;
    int paintedLabels() const { return int(sceneRenderer.labels().size()); }
    QStringList labelTexts() const;
    static constexpr int kVertexFloats = 10;
    void clearSnapshot(const QString &why);
    bool hasSnapshot() const { return activeScene().valid; }
    const Snapshot &snapshot() const { return activeScene(); }
    quint64 shownGeneration() const { return modelGeneration; }

    // The camera being drawn, the last one the engine published, and the last
    // one this client synced to the engine. Navigation is the viewer's own: it
    // never sends a command or changes engine state. The engine's view_matrix
    // is brought up to date only in front of a command that reads it
    // (cameraSync), and a published camera replaces the drawn one only when
    // the engine's own view moved.
    Camera camera, published, committed;
    bool deferredEngineView=false; // engine camera moved during an unsettled preview
    bool previewing = false;        // a gesture in progress, not yet settled
    int commits = 0;                // settled camera changes, for evidence

    // Frame the whole snapshot, by the engine's own resize() rule.
    bool fit();
    // Design only: frame within the rectangle left clear by local overlays.
    bool fit(const QMargins &insets);
    // Settle the drawn camera at the end of a gesture. Nothing is sent to the
    // engine. Returns false when the camera did not change.
    bool commitCamera();
    // Adopt a camera the engine published. The drawn camera follows only when
    // the engine's view moved (or `force`, for a new model). Returns true when
    // the drawn camera changed.
    bool adoptEngineCamera(const Camera &arrived, bool force = false);
    // The view_matrix assignments that give the engine the drawn camera, or
    // empty when it already holds it. The shell sends them, unechoed, in front
    // of a command that reads the engine's view.
    QString cameraSync() const;
    // Set by the shell: called whenever the drawn camera changes.
    std::function<void()> cameraChanged;
    std::function<void(const QString &)> navigationStatus;
    NavigationController navigation;
    QList<QAction *> navigationActions;
    void sceneCentre(double out[3]) const;
    void standardView(const double direction[3]);
    void homeView();
    void restoreView(const NamedView &);
    void zoomToSelection();
    ViewCube::Hit cubeHit(const QPointF &) const;
    void activateCube(const ViewCube::Hit &);

    // VD-6: fragment-only preview, replaced by the next committed engine display.
    bool sectionEnabled=false, sectionClipping=false, sectionDragging=false;
    SectionPlane sectionCurrent;
    std::function<QString()> sectionRefusal;
    std::function<bool(const QString &)> submitSection;
    std::function<void()> sectionChanged;
    bool setSection(bool enabled);
    void sectionChoice(int choice); // 0..2 axes, 3 align to view, 4 flip
    void syncSection(const QJsonArray &,bool clipView);
    QPointF sectionHandlePixel() const;
    bool commitSection();
    // Section panel API: local preview only, or preview plus one engine commit.
    class EngineSectionPanel *sectionPanel=nullptr;
    bool sectionEditing=false;   // a panel slider is held; engine echoes must not move it
    SectionPlane sectionPlaneState() const {return sectionCurrent;}
    void sectionExtent(double low[3],double high[3]) const {for(int k=0;k<3;++k){low[k]=sectionLow[k];high[k]=sectionHigh[k];}}
    void sectionAnchorPoint(double out[3]) const {sectionAnchor(out);}
    void previewSectionPlane(const SectionPlane &);
    bool applySectionPlane(const SectionPlane &);
    QList<int> sectionForeignPlanes() const;
    bool clearForeignSectionPlanes();

    // ---- phase 12: picking -----------------------------------------------
    // One pick answers with the packed, oriented source element ID the engine
    // put on the primitive, and the `view_transforms[]` copy index that
    // produced it. Nothing here re-derives a coordinate or repeats a
    // transformation graphgen already applied: the test is done with exactly
    // the matrices this widget draws with, so what is clicked is what is seen.
    struct Pick {
        bool hit = false;
        int type = -1;              // ElementKey::Vertex / Edge / Facet
        quint64 id = 0;             // packed oriented source element ID
        int transformIndex = -1;    // -1 is the untransformed primitive
        bool synthetic = false;     // the primitive carried NULLID
        double distancePixels = 0;
        double depth = 0;
        double point[3] = {0,0,0};
    };
    Pick pickAt(const QPoint &pixel) const;
    // Model display space to this widget's pixels, through exactly the
    // matrices paintGL draws with. False when the point is not in view.
    bool projectPoint(const double point[3], QPointF *pixel,
                      double *depth = nullptr) const;
    // Set by the shell: called with each completed pick, including a miss.
    std::function<void(const Pick &)> picked;

    // ---- VP6: hover pre-highlight and context menus ----------------------
    // Hover runs exactly the pickAt a click runs, at most once per painted
    // frame, and never while a button is held or dragging, in
    // Design mode, or without a snapshot. It is a local marker: nothing is
    // sent, and the selection is unchanged.
    Pick hover;
    QVector<double> hoverMilliseconds;   // each hover pickAt, for evidence
    bool hoverActive() const;
    // "edge 7 - boundary - copy 2": type, the index the interpreter prints,
    // the edge class and the view_transforms[] copy.
    QString hoverText(const Pick &) const;
    void clearHover();
    // Set by the shell: a right click without a drag at `pixel`.
    std::function<void(const QPoint &pixel,const QPoint &global)> contextRequested;
    void requestContextMenu(const QPoint &pixel,const QPoint &global);
    // Set by the shell: the local presentation (Home, saved views) changed.
    std::function<void()> presentationChanged;
    // The element drawn as selected. Type is an ElementKey type, or -1 for
    // nothing; the ID is the packed one the engine published.
    void setHighlight(int type, quint64 id);
    void setSourceOverlay(const SceneRenderer::HighlightIds &,const QHash<quint64,QString> &);
    int paintedHighlightSegments() const { return sceneRenderer.paintedHighlightSegments(); }
    int highlightType() const { return highlight; }

    // Owned by Shell; the viewport only routes input and draws its current view.
    Fluid::SketchController *sketchController = nullptr;
    std::function<void()> sketchChanged;
    std::function<void(QPoint globalPos)> sketchContextMenu;
    std::function<bool()> sketchFocusInput;
    // R4 Project: with the Project tool active a click picks a design face.
    std::function<void(const Fluid::DesignPick &)> sketchFacePicked;
    bool sketchShowGrid = true;
    bool sketchShowProfile = true;
    bool sketchShowPoints = true;
    bool sketchShowDimensions = true;
    bool sketchShowConstraints = true;
    double sketchPixelsPerUnit() const;
    Fluid::PlaneFrame sketchFrame;
    double sketchUnit=0.001;
    QString sketchUnitLabel;                // design length unit shown in the cursor readout
    QPointF sketchPixel(QPointF) const;
    QPointF sketchCoordinate(QPointF) const;
    void paintSketch(QPainter &);
    QRect paintLegend(QPainter &,const QVector<QPair<QColor,QString>> &rows,const QRect &notice);

    static constexpr double vertexPickPixels = 9.0;
    static constexpr double edgePickPixels = 6.0;

    // Pointer navigation, also reachable from the keyboard and the View menu.
    void orbit(double horizontalPixels, double verticalPixels);
    void pan(double horizontalPixels, double verticalPixels);
    void zoomBy(double factor);

    // Pointer navigation uses the engine's own units: one graphics-command
    // step ('r', 'u', 'z') is this many pixels or one wheel notch.
    static constexpr double degreesPerPixel = 0.5;
    static constexpr double panPerPixel = 0.004;
    static constexpr double zoomPerNotch = 1.2;

protected:
    bool event(QEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void initializeGL() override;
    void paintGL() override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void hideEvent(QHideEvent *) override;
    void leaveEvent(QEvent *) override;

private:
    bool designArrives=false,cubeApart=false;
    bool arrivals=false,arrivalHeld=false,arrivalDrawn=false,cubeStays=false,barStays=false,outgoingCube=false,reframeExpected=false;
    FrameClock arrival,departure;
    QElapsedTimer arrivalTime;
    Entrance::Frame shown;
    QString shownSource;
    QPixmap outgoing;
    QPointF outgoingCentre,reframeCentre,reframeStart,reframeCorner,reframeStartCorner;
    double reframe=0,reframeSpan=1,reframeStartSpan=1;
    CameraParts outgoingTurn;
    class QTimer *departureHold=nullptr;
    bool canAnimate() const;
    bool canArrive() const;
    void beginDeparture();
    void endDeparture();
    void beginArrival();
    QVector3D arrivalFront() const;    // the front's line over the model on screen
    void stepArrival();
    void reframeAfterResize();
    QMatrix4x4 arrivalTransform() const;
    void paintArrival();
    void paintDeparture(QPainter &);
    void paintArrivingCube(QPainter &,const CameraParts &,const ViewCube::Layout &,bool axes);
    void updateSketchScale();
    bool sectionPending=false, sectionCommitted=false;
    bool sectionClearDefault=false;      // plane 1 still holds the engine's seeded {1,0,0,0}; zero it with the first commit
    int lastOwnedPlane=0; QJsonArray lastOwnedRow; // the plane this tool last committed, reused on re-enable
    void notifySection();
    double sectionLow[3]={0,0,0},sectionHigh[3]={0,0,0};
    double sectionDragOffset=0;
    QPointF sectionDragFrom;
    // CAD-style gizmo: curved arrows rotate the plane about its in-plane axes.
    bool sectionQueued=false;            // a refused commit waits for READY_MAIN, then applies
    int sectionRotating=0;               // 0 none, 1 about u (arc toward v), 2 about -v (arc toward u)
    SectionPlane sectionDragStart;       // plane at press; Esc restores it
    double sectionRotateAxis[3]={0,0,0},sectionRotatePivot[3]={0,0,0};
    QPointF sectionRotateTangent;        // arc tangent at the grab point, pixels per radian
    QString sectionReadout;              // live angle or distance beside the cursor
    QPointF sectionReadoutAt;
    QVector<QPointF> sectionArcPixels(int which,double from=-35,double to=35) const;
    int sectionArcHit(QPointF at) const;  // 1 or 2 for an arc within reach, else 0
    void retryQueuedSection();
    void endSectionDrag(bool commit);
    void sectionAnchor(double out[3]) const;
    void paintSection(QPainter &);
    void cancelSection();
    // Navigation adapter only; these are GUI-owned triangles, never published values.
    Snapshot localNavigation;
    Fluid::DesignScene designGeometry,ghostGeometry;
    Fluid::DesignScene exportPreview; QString exportPreviewChip; QStringList exportPreviewCopyNames;   // D-EXP-5, D-EXP-6
    StlExport::PreviewOverlay exportPreviewOverlay;                  // D-EXP-8
    void paintExportPreviewChip(QPainter &);                         // gui/export/stlpreview.cpp
    Camera exportPreviewCamera() const;                              // D-EXP-6, paint-time fit in Design
    Fluid::DesignSection designSection;
    Camera engineCamera, localCamera;
    Camera settled;   // the camera the last commitCamera settled, for its change test
    ViewPresentation enginePresentation, localPresentation;
    int designDragAxis=-1;
    Fluid::Vec3 designDragAnchor;
    QPointF designDragFrom;
    void paintDesignGizmo(QPainter &);
    void paintDesignSketches(QPainter &);
    void paintCommandHandles(QPainter &);
    int commandHandleAt(QPointF) const;
    bool pressCommandHandle(QPointF);
    void moveCommandHandle(QPointF);
    bool commandHandleDragging = false;
    // An export preview replaces the design on screen, so the hidden design takes no pointer or sketch key.
    bool designCovered() const {return cameraMode==CameraMode::Local && showingExportPreview();}
    bool coveredPress = false;   // the held press began over a preview
    Fluid::CommandHandle commandHandleStart;
    QPointF commandHandleFrom, commandHandleLast;
    double commandHandleAngle = 0;
    QPointF commandHandleAnchor(const Fluid::CommandHandle &) const;
    QPointF commandHandleEnd(const Fluid::CommandHandle &) const;
    double commandHandleScale(const Fluid::CommandHandle &) const;
    double commandHandleTurn(const Fluid::CommandHandle &, QPointF, QPointF) const;
    int designGridLineCount = 0;
    bool designAxesPainted = false;
    void paintDesignGuideLines();
    void paintDesignPlanes();
    void paintDesignOrigin(QPainter &);
    int designPlaneAt(const QPointF &pixel, double *depth = nullptr) const;
    const Snapshot &activeScene() const {return cameraMode==CameraMode::Local?localNavigation:scene;}
    SceneRenderer sceneRenderer;
    QOpenGLBuffer fixtureBuffer;
    QPoint last;
    float yaw = 25, pitch = 20;     // provisional fixture only
    Snapshot scene;
    DisplayState settings;
    bool sceneDirty = false;
    SceneRenderer::HighlightIds sourceHighlights;
    QHash<quint64,QString> sourceVertexNumbers;
    int highlight = -1;
    quint64 highlightId = 0;
    QPoint pressed;
    bool dragged = false;
    quint64 modelGeneration = 0;
    Camera loadedCamera;
    QPoint hoverPixel;
    bool hoverRequested=false;
    class QTimer *hoverTip=nullptr;
    void updateHover();
    // Pointer shape for the surface under the cursor or the gesture in progress.
    void updatePointer(const QPointF &pixel);
    int designGizmoAxisAt(const QPointF &pixel) const;
    QVector<double> elementSegments(int type,quint64 id) const;
};
