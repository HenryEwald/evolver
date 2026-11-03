#pragma once
#include "fluid/sketchsolver.h"
#include "fluid/sketchcontroller.h"
#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QStringList>
#include <QVector3D>
#include <QMargins>
#include <functional>
#include "camera.h"
#include "snapshot.h"
#include "scenerenderer.h"
#include "navigationcontroller.h"
#include "viewcube.h"
#include "sectiontool.h"
#include "fluid/gizmo.h"
#include "fluid/commandhandles.h"
#include "fluid/designsection.h"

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
    bool liveFrame = false;   // D-204: the snapshot is a provisional frame of a running command
    QString emptyModelNote;   // why the loaded model has no geometry, shown with an empty snapshot
    int frames = 0;
    int grantedSamples = -1;
    ViewPresentation presentation;
    class ViewportHud *hud=nullptr;
    void setPresentation(const ViewPresentation &);
    QMatrix4x4 projectionMatrix() const;
    CameraMode cameraMode=CameraMode::Engine;
    void setCameraMode(CameraMode);
    void setGhostScene(const Fluid::DesignScene &scene) {ghostGeometry=scene;update();}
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

    // The camera being drawn, the last one the engine published, and the last
    // one this client sent. The three differ because assigning view_matrix[][]
    // writes through the engine's global array and triggers no redisplay, so a
    // committed camera is confirmed by the next snapshot the engine publishes
    // for any reason, not by one the commit itself causes.
    Camera camera, published, committed;
    bool previewing = false;        // a local camera not yet committed
    int commits = 0;                // committed camera changes, for evidence

    // Frame the whole snapshot, by the engine's own resize() rule.
    bool fit();
    // Design only: frame within the rectangle left clear by local overlays.
    bool fit(const QMargins &insets);
    // Commit the local camera to the engine as view_matrix assignments.
    // Returns false when there is nothing to commit or the boundary refused.
    bool commitCamera();
    // Set by the shell: submits an engine command, false if not at a boundary.
    std::function<bool(const QString &)> submitCommand;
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
    // frame, and never while a button is held or dragging, in Author or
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
    int highlightType() const { return highlight; }

    // V04 author overlay. It is deliberately separate from `scene`: these are
    // author IDs and editable coordinates, never engine primitives or IDs.
    struct AuthorFacetOverlay {
        QVector<int> vertices;
        QVector3D centroid,normal;
        bool valid=true,hasNormal=false,selected=false;
    };
    void setAuthorOverlay(const QVector<QVector3D> &points,
                          const QVector<QPair<int,int>> &edges,
                          const QVector<int> &selectedVertices,
                          const QVector<int> &selectedEdges,
                          const QVector<AuthorFacetOverlay> &facets={});
    void clearAuthorOverlay();
    // V08-03 periodic author overlay.  Points from `firstCopy` on are
    // translated copies of author vertices (the wrapped head of an edge that
    // crosses a cell face), drawn hollow with `copyLabels` such as "4 +a1";
    // `cell` is the closed outline of the period cell.  -1: not periodic.
    void setAuthorPeriodic(int firstCopy,const QVector<QString> &copyLabels,const QVector<QVector3D> &cell);
    int authorCopyStart() const { return authorFirstCopy; }
    const QVector<QString> &authorCopyText() const { return authorCopyLabels; }
    const QVector<QVector3D> &authorOverlayPoints() const { return authorPoints; }
    const QVector<QPair<int,int>> &authorOverlayEdges() const { return authorEdges; }
    QPointF authorCoordinate(const QPoint &pixel) const;
    std::function<void(const QPointF &)> authorClicked;
    bool authorMode=false;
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
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void leaveEvent(QEvent *) override;

private:
    void updateSketchScale();
    bool sectionPending=false, sectionCommitted=false;
    bool sectionClearDefault=false;      // plane 1 still holds the engine's seeded {1,0,0,0}; zero it with the first commit
    int lastOwnedPlane=0; QJsonArray lastOwnedRow; // the plane this tool last committed, reused on re-enable
    void notifySection();
    double sectionLow[3]={0,0,0},sectionHigh[3]={0,0,0};
    double sectionDragOffset=0;
    QPointF sectionDragFrom;
    void sectionAnchor(double out[3]) const;
    void paintSection(QPainter &);
    void cancelSection();
    // Navigation adapter only; these are GUI-owned triangles, never published values.
    Snapshot localNavigation;
    Fluid::DesignScene designGeometry,ghostGeometry;
    Fluid::DesignSection designSection;
    Camera engineCamera, localCamera;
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
    int highlight = -1;
    quint64 highlightId = 0;
    QPoint pressed;
    bool dragged = false;
    quint64 modelGeneration = 0;
    Camera loadedCamera;
    QVector<QVector3D> authorPoints;
    QVector<QPair<int,int>> authorEdges;
    QVector<AuthorFacetOverlay> authorFacets;
    QVector<int> authorSelectedVertices,authorSelectedEdges;
    int authorFirstCopy=-1;
    QVector<QString> authorCopyLabels;
    QVector<QVector3D> authorCell;
    QPointF authorPixel(const QVector3D &) const;
    QPoint hoverPixel;
    bool hoverRequested=false;
    class QTimer *hoverTip=nullptr;
    void updateHover();
    QVector<double> elementSegments(int type,quint64 id) const;
};
