#pragma once
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QStringList>
#include "camera.h"
#include "snapshot.h"
#include "presentation.h"
#include "renderrules.h"
#include <QMap>
#include <QSet>
#include "fluid/designscene.h"
#include "sectiontool.h"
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
    struct Text { int id; QString text; double x,y,size; };  // size: window units, NaN if unknown
    QVector<Text> texts;         // engine display_text entries, window units
    bool textsTruncated = false;
};

// GPU ownership is separate from input and overlays (VD-1). Snapshot storage
// stays in Viewport; setScene borrows it until the next setScene or destroy.
class SceneRenderer : protected QOpenGLFunctions {
public:
    struct Label { QString text; double point[3]; bool source=false; };
    using HighlightIds = QHash<int,QSet<quint64>>;
    void setSourceOverlay(const HighlightIds &ids,const QHash<quint64,QString> &vertices)
    { sourceHighlights=ids; sourceVertices=vertices; markDirty(); }
    int paintedHighlightSegments() const { return highlightFloats/(2*kVertexFloats); }
    bool initialize(QString *failure);
    void destroy();
    void setScene(const Snapshot &, const DisplayState &, const ViewPresentation &, int highlightType, quint64 highlightId);
    void markDirty();
    void paint(const Camera &, const QMatrix4x4 &projection, const ViewPresentation &, bool dragging = false, double dpr = 1);
    // `clip`, when given, discards fragments with n.p > offset (the Design section plane).
    // D-316: how far a design being drawn in has come. Its lines run ahead of
    // its surfaces; `line` is the front's own axis over the picture.
    struct DesignFront { QVector3D line; float wire=2, film=2; QColor glint; };
    DesignFront designFront;
    void paintDesign(const Fluid::DesignScene &,const Camera &,const QMatrix4x4 &,const SectionPlane *clip=nullptr,bool offsetFill=true,double dpr=1);
    // Display-only Design guides (grid, axes, origin planes): unlit vertices of
    // kVertexFloats each, drawn as GL_LINES or GL_TRIANGLES. Translucent fills
    // (opacity below 1) blend without writing depth.
    void paintGuides(const QVector<float> &vertices,unsigned mode,float opacity,const Camera &,const QMatrix4x4 &,const SectionPlane *clip=nullptr);
    void setSectionPreview(bool enabled,const SectionPlane &p) { clipping=enabled;clipPlane=p; }
    // VP6 hover: segment end points (pairs, model display space) of the hovered
    // element, taken from the published primitives. Empty clears the hover.
    void setHover(const QVector<double> &segments) { hoverPoints=segments;hoverDirty=true;if(segments.isEmpty())hoverFloats=0; }
    int hoverSegments() const { return hoverFloats/(2*kVertexFloats); }
    // The index the interpreter itself prints for a packed ID, or empty.
    QString elementIndexText(quint64) const;
    bool previewClipping() const {return paintedClipping;}
    // D-313: covers the finished picture with the background again, except
    // below a front that rises over the model. The outline runs ahead of the
    // front and a thin-film glint rides on it. Nothing in the scene changes, so
    // the last frame of an entrance is the ordinary picture.
    struct Reveal {
        double wire=1,film=1;
        bool sweep=true;                 // false: one plain fade
        QVector3D line;                  // a*x+b*y+c is 0 at the model's foot, 1 at its top (GL pixels)
        QColor top,bottom,outline;
        QSize pixels;
    };
    void paintReveal(const Reveal &,const Camera &,const QMatrix4x4 &projection,double dpr);
    void background();
    void paintSection(const SectionPlane &,const double low[3],const double high[3],const Camera &,const QMatrix4x4 &);
    int paintedTriangles() const { return facetFloats / (3 * kVertexFloats); }
    int paintedSegments() const { return (edgeFloats + classFloats) / (2 * kVertexFloats); }
    QString studioFailure;
    double gridStep = 0;
    QMap<RenderRules::EdgeClass, int> classCounts;
    int paintedPoints() const { return pointFloats / kVertexFloats; }
    int gridSegments() const { return gridFloats / (2*kVertexFloats); }
    const QVector<float> &fillVertices() const { return facetVertices; }
    const QVector<Label> &labels() const { return labels_; }
    // The provisional fixture shares the shader, never the engine scene.
    void paintFixture(QOpenGLBuffer &, const QMatrix4x4 &);
private:
    void blendOver();
    bool clipping=false,paintedClipping=false;
    SectionPlane clipPlane;
    static constexpr int kVertexFloats = 10;
    QOpenGLShaderProgram legacyProgram, studioProgram, revealProgram;
    QOpenGLShaderProgram *drawing = &legacyProgram;
    QOpenGLBuffer backgroundBuffer,designBuffer,hoverBuffer;
    QVector<double> hoverPoints;
    int hoverFloats=0;
    bool hoverDirty=false;
    ViewPresentation presentation;
    Theme::Scheme sceneTheme = Theme::Scheme::Dark;
    QVector<float> classVertices, pointVertices, gridVertices;
    int classFloats = 0, pointFloats = 0, gridFloats = 0;
    QMatrix4x4 sortedView;
    bool sortValid = false;
    void upload();
    void sortFills(const Camera &);
    QOpenGLBuffer sceneBuffer;
    const Snapshot *snapshot_ = nullptr;
    DisplayState settings;
    QVector<float> facetVertices, edgeVertices, highlightVertices;
    QVector<Label> labels_;
    HighlightIds sourceHighlights;
    QHash<quint64,QString> sourceVertices;
    int facetFloats = 0, edgeFloats = 0, highlightFloats = 0;
    int highlight = -1;
    quint64 highlightId = 0;
    bool sceneDirty = true;
    void rebuild();
    void draw(int offsetFloats, int count, unsigned mode);
    void fadeDenseEdges(const Camera &,const QMatrix4x4 &projection,double dpr,float least);
    void begin();
    void end();
};
