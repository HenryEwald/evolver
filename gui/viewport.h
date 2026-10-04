#pragma once
#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QStringList>
#include <QVector3D>
#include <functional>
#include "camera.h"
#include "snapshot.h"

// The engine's own display settings, as published in the state snapshot's
// `display` block (phase 17, D-055). The viewport reads them; it never assumes
// one. `known` stays false until the engine has published a block, and until
// then the widget draws exactly the way phase 09 did.
struct DisplayState
{
    bool known = false;
    bool facetColors = true;     // facet_colors: off paints every facet white
    bool shading = true;         // shading: orientation-dependent brightness
    bool backcull = false;       // backcull: drop back-facing triangles
    bool interpNormals = false;  // interp_normals: use the published normals
    bool hiddenSurface = true;   // web.hide_flag: paint facet interiors at all
    bool edgesShown = true;      // edgeshow_flag: draw INVISIBLE_EDGE segments
    bool thicken = false;        // thicken
    double thickness = 0.0;      // thickness, the back-face offset
    QString labels = "unset";    // labelflag: unset / none / id / original
    // How this engine packs an element ID, so a label shows the index the
    // interpreter itself prints rather than a guess (capabilities).
    int idOffsetBits = 0, idValidBit = 0;
    struct Text { int id; QString text; double x,y; };
    QVector<Text> texts;         // engine display_text entries, window units
    bool textsTruncated = false;
};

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
    int frames = 0;

    // Adopt one complete published snapshot, including the camera the engine
    // published with it. A local preview in progress is not overwritten.
    void setSnapshot(const Snapshot &snapshot);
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
    int paintedTriangles() const { return facetFloats/(3*kVertexFloats); }
    int paintedSegments() const { return edgeFloats/(2*kVertexFloats); }
    int paintedLabels() const { return int(labels.size()); }
    QStringList labelTexts() const;
    static constexpr int kVertexFloats = 10;
    void clearSnapshot(const QString &why);
    bool hasSnapshot() const { return scene.valid; }
    const Snapshot &snapshot() const { return scene; }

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
    // Commit the local camera to the engine as view_matrix assignments.
    // Returns false when there is nothing to commit or the boundary refused.
    bool commitCamera();
    // Set by the shell: submits an engine command, false if not at a boundary.
    std::function<bool(const QString &)> submitCommand;
    // Set by the shell: called whenever the drawn camera changes.
    std::function<void()> cameraChanged;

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
    };
    Pick pickAt(const QPoint &pixel) const;
    // Model display space to this widget's pixels, through exactly the
    // matrices paintGL draws with. False when the point is not in view.
    bool projectPoint(const double point[3], QPointF *pixel,
                      double *depth = nullptr) const;
    // Set by the shell: called with each completed pick, including a miss.
    std::function<void(const Pick &)> picked;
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
    void initializeGL() override;
    void paintGL() override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;

private:
    QOpenGLShaderProgram program;
    QOpenGLBuffer fixtureBuffer, sceneBuffer;
    QPoint last;
    float yaw = 25, pitch = 20;     // provisional fixture only
    Snapshot scene;
    DisplayState settings;
    QVector<float> facetVertices, edgeVertices, highlightVertices;
    bool sceneDirty = false;
    int facetFloats = 0, edgeFloats = 0, highlightFloats = 0;
    // One label the engine's label flags asked for: its text and the model
    // display-space point it is drawn at. Built with the scene, painted with
    // the camera, so a label lands where its primitive landed.
    struct Label { QString text; double point[3]; };
    QVector<Label> labels;
    QString elementIndexText(quint64 packedId) const;
    int highlight = -1;
    quint64 highlightId = 0;
    QPoint pressed;
    bool dragged = false;
    QVector<QVector3D> authorPoints;
    QVector<QPair<int,int>> authorEdges;
    QVector<AuthorFacetOverlay> authorFacets;
    QVector<int> authorSelectedVertices,authorSelectedEdges;
    int authorFirstCopy=-1;
    QVector<QString> authorCopyLabels;
    QVector<QVector3D> authorCell;
    QPointF authorPixel(const QVector3D &) const;
    void rebuild();
    void draw(int offsetFloats, int count, unsigned mode);
};
