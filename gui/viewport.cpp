#include "viewport.h"
#include "selection.h"
#include <QMatrix4x4>
#include <QVector4D>
#include <QVector2D>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QFont>
#include <cmath>

// One vertex is position(3), normal(3), colour(3), shaded(1).
static constexpr int kStride = Viewport::kVertexFloats;

Viewport::Viewport(QWidget *parent) : QOpenGLWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName("Model viewport");
    setMinimumSize(240, 180);
}

Viewport::~Viewport()
{
    if (context()) {
        makeCurrent();
        fixtureBuffer.destroy();
        sceneBuffer.destroy();
        program.removeAllShaders();
        doneCurrent();
    }
}

void Viewport::initializeGL()
{
    initializeOpenGLFunctions();
    renderer = QString::fromLatin1(reinterpret_cast<const char *>(glGetString(GL_RENDERER)));
    version = QString::fromLatin1(reinterpret_cast<const char *>(glGetString(GL_VERSION)));
    // A fixed tetrahedron tests GPU drawing only; it is never engine geometry
    // and it is drawn only while no engine snapshot has been published.
    const float vertices[] = {
        0,1,0, 0,0,1, .25f,.75f,.95f, 0,  -1,-1,1, 0,0,1, .25f,.75f,.95f, 0,
        1,-1,1, 0,0,1, .25f,.75f,.95f, 0,
        0,1,0, 0,0,1, .95f,.65f,.25f, 0,  1,-1,1, 0,0,1, .95f,.65f,.25f, 0,
        0,-1,-1, 0,0,1, .95f,.65f,.25f, 0,
        0,1,0, 0,0,1, .5f,.85f,.5f, 0,  0,-1,-1, 0,0,1, .5f,.85f,.5f, 0,
        -1,-1,1, 0,0,1, .5f,.85f,.5f, 0,
        -1,-1,1, 0,0,1, .7f,.5f,.9f, 0,  0,-1,-1, 0,0,1, .7f,.5f,.9f, 0,
        1,-1,1, 0,0,1, .7f,.5f,.9f, 0
    };
    // GLSL 1.20: a headlight in eye space, so a facet's published normal is the
    // only shading input. Lines carry shaded = 0 and keep their flat colour.
    if (!program.addShaderFromSourceCode(QOpenGLShader::Vertex,
            "attribute vec3 position; attribute vec3 normal; attribute vec3 color;"
            "attribute float shaded; varying vec3 rgb;"
            "uniform mat4 projection; uniform mat4 modelview; uniform mat4 normals;"
            "void main(){"
            "  vec4 eye = modelview*vec4(position,1.0);"
            // The legacy axis rotation lives in the projection, so a normal has
            // to go through it as well or the light faces the wrong model axis.
            "  vec3 raw = (normals*vec4(normal,0.0)).xyz;"
            "  float len = length(raw);"
            // A line carries no normal; normalising a zero vector would make
            // every lit colour NaN, so an unusable normal faces the viewer.
            "  vec3 n = (len > 0.0) ? raw/len : vec3(0.0,0.0,1.0);"
            "  float lambert = abs(n.z);"
            "  rgb = mix(color, color*(0.35+0.65*lambert), shaded);"
            "  gl_Position = projection*eye;}") ||
        !program.addShaderFromSourceCode(QOpenGLShader::Fragment,
            "varying vec3 rgb; void main(){gl_FragColor=vec4(rgb,1.0);}") ||
        !program.link()) {
        failure = "Shader program failed: " + program.log();
        return;
    }
    if (!fixtureBuffer.create() || !fixtureBuffer.bind()) {
        failure = "Cannot create GPU vertex buffer";
        return;
    }
    fixtureBuffer.allocate(vertices, sizeof(vertices));
    fixtureBuffer.release();
    if (!sceneBuffer.create()) {
        failure = "Cannot create GPU geometry buffer";
        return;
    }
    glEnable(GL_DEPTH_TEST);
}

void Viewport::setSnapshot(const Snapshot &next)
{
    scene = next;
    sceneDirty = true;
    if (!scene.valid) {
        notice = "Snapshot rejected: " + scene.error;
        update();
        return;
    }
    // The engine published a camera with the snapshot. Adopt it unless a local
    // preview is in progress, so a drag is never yanked by an arriving frame.
    QString camerastate;
    if (scene.viewDimension > 0) {
        Camera arrived;
        arrived.dimension = scene.viewDimension;
        arrived.view = scene.view;
        published = arrived;
        if (!previewing) camera = arrived;
    } else {
        camerastate = "\nThe engine published no view matrix; using a local camera";
        if (camera.isEmpty()) camera.setIdentity(qMax(2, int(scene.spaceDimension) + 1));
    }
    notice = QString("%1 facets, %2 edges").arg(scene.facets.size()).arg(scene.edges.size());
    notice += camerastate;
    if (scene.truncated) notice += " (snapshot truncated at the protocol ceiling)";
    if (scene.dropped) notice += QString(" (%1 primitive(s) dropped as non-finite)").arg(scene.dropped);
    update();
    if (cameraChanged) cameraChanged();
}

void Viewport::clearSnapshot(const QString &why)
{
    scene = Snapshot();
    facetVertices.clear(); edgeVertices.clear(); highlightVertices.clear();
    labels.clear();
    facetFloats = edgeFloats = highlightFloats = 0;
    sceneDirty = true;
    previewing = false;
    notice = why;
    committed = Camera();
    update();
}

void Viewport::setDisplay(const DisplayState &next)
{
    // Only a rebuild-worthy change costs a rebuild; the id-packing fields
    // change nothing until a label is drawn, so they are folded in too.
    settings = next;
    sceneDirty = true;
    update();
}

QStringList Viewport::unsupportedDisplayFeatures()
{
    // Engine display state this renderer reads but deliberately does not
    // reproduce, named in the engine's own spellings. Each is a real setting
    // the engine keeps; what is missing is this backend's ability to honour
    // it, and the display panel says so rather than drawing an approximation.
    return {
        "labelflag original (the `original` attribute is not carried on a "
        "display primitive; element-id labels are)",
        "colormap (the engine's colormap file is a backend resource, not "
        "published state)",
        "rgb_colors alpha (the published colour is an index or an RGBA "
        "packing; this renderer paints opaque)",
        "visibility_test (a PostScript depth-sort option, not a screen one)",
        "gridflag, crossingflag, ps_colorflag, ps_labelflag (PostScript "
        "writer options; export is phase 19)",
        "thicken (the back face is offset by `thickness`; solid thickening "
        "of the whole surface is not drawn)",
        "facetshow_flag (a glutgraph per-thread backend flag; the engine has "
        "no such state to publish)"
    };
}

// The user-facing index the interpreter itself prints for a packed ID:
// (id & OFFSETMASK) + 1, with the engine's own offset width and valid bit
// (storage.h ELNAME). Empty when the engine has not published the packing or
// the ID is not a valid one.
QString Viewport::elementIndexText(quint64 packedId) const
{
    if (settings.idOffsetBits <= 0 || settings.idOffsetBits >= 63) return QString();
    if (settings.idValidBit <= 0 || settings.idValidBit >= 64) return QString();
    if (!packedId) return QString();
    if (!((packedId >> settings.idValidBit) & 1ULL)) return QString();
    const quint64 mask = (1ULL << settings.idOffsetBits) - 1;
    QString text = QString::number((packedId & mask) + 1);
    // psgraph.c truncates a label to five characters; so does this one, for
    // the same reason and with the same result.
    return text.left(5);
}

QStringList Viewport::labelTexts() const
{
    QStringList texts;
    for (const auto &entry : labels) texts << entry.text;
    return texts;
}

void Viewport::setHighlight(int type, quint64 id)
{
    if (highlight == type && highlightId == id) return;
    highlight = type; highlightId = id;
    sceneDirty = true;
    update();
}

void Viewport::rebuild()
{
    facetVertices.clear();
    edgeVertices.clear();
    highlightVertices.clear();
    auto push = [](QVector<float> &into, const double *p, const double *n,
                   const float rgb[3], float shaded) {
        for (int k = 0; k < 3; ++k) into.append(float(p[k]));
        for (int k = 0; k < 3; ++k) into.append(n ? float(n[k]) : 0.f);
        for (int k = 0; k < 3; ++k) into.append(rgb[k]);
        into.append(shaded);
    };
    labels.clear();
    const float defaultFacet[3] = {0.55f, 0.72f, 0.92f};
    const float defaultEdge[3] = {0.10f, 0.12f, 0.16f};
    const float white[3] = {1.f, 1.f, 1.f};
    using namespace EvolverDisplay;
    const bool wantLabels = settings.labels == "id";
    const float shaded = settings.shading ? 1.f : 0.f;
    auto label = [&](const QString &text, const double *at) {
        if (text.isEmpty()) return;
        Label entry; entry.text = text;
        for (int k = 0; k < 3; ++k) entry.point[k] = at[k];
        labels.append(entry);
    };
    // A facet colour that is not one of the 16 named indices. CLEAR and
    // UNSHOWN are engine words with their own meaning and are handled by the
    // caller; anything else is an RGBA packing this renderer has no word for,
    // so it falls back to a neutral fill rather than inventing a colour.
    auto facetColour = [&](qint32 index, float rgb[3]) {
        if (!settings.facetColors) {          // facet_colors off: glutgraph
            for (int k = 0; k < 3; ++k) rgb[k] = white[k];   // paints WHITE
            return;
        }
        if (!evolverColor(index, rgb))
            for (int k = 0; k < 3; ++k) rgb[k] = defaultFacet[k];
    };
    for (const auto &f : scene.facets) {
        // graphgen only fills in normals when the `normals` toggle is on or a
        // facet's two sides differ, so most captures carry none. The legacy
        // screen backend computes the flat triangle normal itself in exactly
        // this form (src/glutgraph.c Oglz_facet); this is shading only, and it
        // derives nothing the snapshot is authoritative about.
        double flat[3] = {0, 0, 0};
        bool havePublished = false;
        for (int i = 0; i < 3 && !havePublished; ++i)
            for (int k = 0; k < 3; ++k)
                if (f.normal[i][k] != 0.0) { havePublished = true; break; }
        // glutgraph uses the published per-vertex normals only while
        // interp_normals is on; otherwise every corner takes the facet normal.
        const bool perVertex = havePublished && settings.interpNormals;
        for (int i = 0; i < 3; ++i) {
            const int a = (i + 1) % 3, b = (i + 2) % 3;
            flat[i] = (f.point[1][a] - f.point[0][a]) * (f.point[2][b] - f.point[0][b])
                    - (f.point[1][b] - f.point[0][b]) * (f.point[2][a] - f.point[0][a]);
        }
        const double length = std::sqrt(flat[0]*flat[0] + flat[1]*flat[1] + flat[2]*flat[2]);
        if (length > 0) for (int k = 0; k < 3; ++k) flat[k] /= length;
        // Oglz_facet: the interior is painted only while hidden-surface mode
        // is on and the facet is not UNSHOWN; CLEAR is transparent.
        const bool paint = settings.hiddenSurface && f.color != unshown &&
                           f.color != clear;
        if (paint) {
            float rgb[3];
            facetColour(f.color, rgb);
            for (int i = 0; i < 3; ++i)
                push(facetVertices, f.point[i], perVertex ? f.normal[i] : flat, rgb, shaded);
            // The back of a two-sided facet is a second, reversed triangle in
            // its own colour, offset along the reversed normal by `thickness`,
            // exactly as Oglz_facet draws it. A backcolor equal to the front,
            // or CLEAR, means there is no distinct back to draw.
            if (f.backColor != f.color && f.backColor != clear) {
                float back[3];
                facetColour(f.backColor, back);
                double backnorm[3];
                for (int k = 0; k < 3; ++k) backnorm[k] = -flat[k];
                for (int i = 2; i >= 0; --i) {
                    double x[3], n[3];
                    for (int k = 0; k < 3; ++k)
                        x[k] = f.point[i][k] + settings.thickness * backnorm[k];
                    for (int k = 0; k < 3; ++k)
                        n[k] = perVertex ? -f.normal[i][k] : backnorm[k];
                    push(facetVertices, x, n, back, shaded);
                }
            }
        }
        // The soapfilm wireframe travels in the facet record: corner i carries
        // the colour, type and source ID of the facet edge leaving it.
        for (int i = 0; i < 3; ++i) {
            if (f.edgeColor[i] == clear) continue;
            // Oglz_facet: an INVISIBLE_EDGE is drawn only while edgeshow is on
            // and the facet is not UNSHOWN.
            if (!settings.edgesShown || f.color == unshown)
                if ((f.edgeType[i] & edgeTypeBits) == invisibleEdge) continue;
            float wire[3];
            if (!evolverColor(f.edgeColor[i], wire))
                for (int k = 0; k < 3; ++k) wire[k] = defaultEdge[k];
            push(edgeVertices, f.point[i], nullptr, wire, 0.f);
            push(edgeVertices, f.point[(i + 1) % 3], nullptr, wire, 0.f);
            if (wantLabels && (f.flags & labelEdge)) {
                // psgraph.c places an edge label two fifths along it, from the
                // tail, and swaps the ends for a reversed segment.
                const bool reversed = (f.edgeType[i] & labelReversed) != 0;
                const double *a = f.point[reversed ? (i + 1) % 3 : i];
                const double *b = f.point[reversed ? i : (i + 1) % 3];
                double at[3];
                for (int k = 0; k < 3; ++k) at[k] = (2 * a[k] + 3 * b[k]) / 5;
                label(elementIndexText(f.edgeId[i]), at);
            }
        }
        if (wantLabels) {
            if (f.flags & (labelTail | labelHead))
                for (int i = 0; i < 3; ++i)
                    label(elementIndexText(f.vertexId[i]), f.point[i]);
            // psgraph.c labels a facet at its centroid, and only when it is
            // painted at all.
            if ((f.flags & labelFacet) && f.color != clear && f.color != unshown) {
                double at[3];
                for (int k = 0; k < 3; ++k)
                    at[k] = (f.point[0][k] + f.point[1][k] + f.point[2][k]) / 3;
                label(elementIndexText(f.facetId), at);
            }
        }
    }
    for (const auto &e : scene.edges) {
        if (e.color == clear) continue;
        if (!settings.edgesShown && (e.type & edgeTypeBits) == invisibleEdge) continue;
        float rgb[3];
        if (!evolverColor(e.color, rgb))
            for (int k = 0; k < 3; ++k) rgb[k] = defaultEdge[k];
        push(edgeVertices, e.point[0], nullptr, rgb, 0.f);
        push(edgeVertices, e.point[1], nullptr, rgb, 0.f);
        if (wantLabels) {
            if (e.flags & labelTail) label(elementIndexText(e.vertexId[0]), e.point[0]);
            if (e.flags & labelHead) label(elementIndexText(e.vertexId[1]), e.point[1]);
            if (e.flags & labelEdge) {
                const bool reversed = (e.type & labelReversed) != 0;
                const double *a = reversed ? e.point[1] : e.point[0];
                const double *b = reversed ? e.point[0] : e.point[1];
                double at[3];
                for (int k = 0; k < 3; ++k) at[k] = (2 * a[k] + 3 * b[k]) / 5;
                label(elementIndexText(e.edgeId), at);
            }
        }
    }
    // The selected element is drawn a second time, in one bright colour, from
    // the same published primitives. It is a marker over the picture, never a
    // change to what the engine published: every transformed copy of the same
    // source element lights up, because they are that element.
    const float selected[3] = {1.0f, 0.85f, 0.10f};
    if (highlight == ElementKey::Vertex) {
        // A three-axis cross, not a wide point: GL point size is outside the
        // function set this widget is written against.
        double low[3], high[3], span = 1;
        if (scene.bounds(low, high)) {
            span = 0;
            for (int k = 0; k < 3; ++k) span = qMax(span, high[k] - low[k]);
            if (span <= 0) span = 1;
        }
        const double arm = span * 0.02;
        auto point = [&](const double *p, quint64 v) {
            if (v != highlightId) return;
            for (int axis = 0; axis < 3; ++axis) {
                double a[3], b[3];
                for (int k = 0; k < 3; ++k) a[k] = b[k] = p[k];
                a[axis] -= arm; b[axis] += arm;
                push(highlightVertices, a, nullptr, selected, 0.f);
                push(highlightVertices, b, nullptr, selected, 0.f);
            }
        };
        for (const auto &f : scene.facets)
            for (int i = 0; i < 3; ++i) point(f.point[i], f.vertexId[i]);
        for (const auto &e : scene.edges)
            for (int i = 0; i < 2; ++i) point(e.point[i], e.vertexId[i]);
    } else if (highlight == ElementKey::Edge) {
        // An edge reaches the display either as its own primitive (the string
        // model) or as one side of a facet record (the soapfilm wireframe).
        // Both carry the same packed source ID, so both light up.
        for (const auto &e : scene.edges) {
            if (e.edgeId != highlightId) continue;
            push(highlightVertices, e.point[0], nullptr, selected, 0.f);
            push(highlightVertices, e.point[1], nullptr, selected, 0.f);
        }
        for (const auto &f : scene.facets)
            for (int i = 0; i < 3; ++i) {
                if (f.edgeId[i] != highlightId) continue;
                push(highlightVertices, f.point[i], nullptr, selected, 0.f);
                push(highlightVertices, f.point[(i + 1) % 3], nullptr, selected, 0.f);
            }
    } else if (highlight == ElementKey::Facet) {
        for (const auto &f : scene.facets) {
            if (f.facetId != highlightId) continue;
            for (int i = 0; i < 3; ++i) {
                push(highlightVertices, f.point[i], nullptr, selected, 0.f);
                push(highlightVertices, f.point[(i + 1) % 3], nullptr, selected, 0.f);
            }
        }
    }
    facetFloats = int(facetVertices.size());
    edgeFloats = int(edgeVertices.size());
    highlightFloats = int(highlightVertices.size());
    if (sceneBuffer.isCreated() && sceneBuffer.bind()) {
        QVector<float> joined = facetVertices;
        joined.append(edgeVertices);
        joined.append(highlightVertices);
        sceneBuffer.allocate(joined.constData(), int(joined.size() * sizeof(float)));
        sceneBuffer.release();
    }
    sceneDirty = false;
}

void Viewport::draw(int offsetFloats, int count, unsigned mode)
{
    if (count <= 0) return;
    const int stride = kStride * int(sizeof(float));
    const int base = offsetFloats * int(sizeof(float));
    const int f = int(sizeof(float));
    program.setAttributeBuffer("position", GL_FLOAT, base, 3, stride);
    program.setAttributeBuffer("normal", GL_FLOAT, base + 3 * f, 3, stride);
    program.setAttributeBuffer("color", GL_FLOAT, base + 6 * f, 3, stride);
    program.setAttributeBuffer("shaded", GL_FLOAT, base + 9 * f, 1, stride);
    glDrawArrays(mode, 0, count / kStride);
}

void Viewport::paintGL()
{
    glClearColor(.08f, .10f, .14f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    const bool live = scene.valid && !camera.isEmpty();
    if (failure.isEmpty() && program.isLinked()) {
        if (sceneDirty) rebuild();
        // QPainter changes GL state; re-establish it for every scene frame.
        glEnable(GL_DEPTH_TEST);
        program.bind();
        program.enableAttributeArray("position");
        program.enableAttributeArray("normal");
        program.enableAttributeArray("color");
        program.enableAttributeArray("shaded");
        if (live) {
            const double aspect = double(qMax(1, height())) / qMax(1, width());
            program.setUniformValue("projection", camera.projection(aspect));
            program.setUniformValue("modelview", camera.modelView());
            program.setUniformValue("normals", camera.axisRotation() * camera.modelView());
            // backcull: the engine drops back-facing triangles itself
            // (glutgraph.c enables GL_CULL_FACE for exactly this flag).
            if (settings.backcull) glEnable(GL_CULL_FACE);
            else glDisable(GL_CULL_FACE);
            if (sceneBuffer.bind()) {
                // The wireframe lies exactly on the facet boundaries, so push
                // the fill back a fraction rather than let it fight the lines.
                glEnable(GL_POLYGON_OFFSET_FILL);
                glPolygonOffset(1.f, 1.f);
                draw(0, facetFloats, GL_TRIANGLES);
                glDisable(GL_POLYGON_OFFSET_FILL);
                draw(facetFloats, edgeFloats, GL_LINES);
                if (highlightFloats > 0) {
                    // The marker has to be visible on a facet it lies exactly
                    // on, so it is drawn last and unoccluded.
                    glDisable(GL_DEPTH_TEST);
                    glLineWidth(3.f);
                    draw(facetFloats + edgeFloats, highlightFloats, GL_LINES);
                    glLineWidth(1.f);
                    glEnable(GL_DEPTH_TEST);
                }
                sceneBuffer.release();
            }
            glDisable(GL_CULL_FACE);
        } else if (fixtureBuffer.bind()) {
            QMatrix4x4 matrix;
            matrix.perspective(40, float(width()) / qMax(1, height()), .1f, 100);
            matrix.translate(0, 0, -6);
            matrix.rotate(pitch, 1, 0, 0);
            matrix.rotate(yaw, 0, 1, 0);
            program.setUniformValue("projection", matrix);
            QMatrix4x4 identity;
            program.setUniformValue("modelview", identity);
            program.setUniformValue("normals", identity);
            draw(0, 12 * kStride, GL_TRIANGLES);
            fixtureBuffer.release();
        }
        program.disableAttributeArray("position");
        program.disableAttributeArray("normal");
        program.disableAttributeArray("color");
        program.disableAttributeArray("shaded");
        program.release();
        if (glGetError() != GL_NO_ERROR) failure = "OpenGL drawing error";
        ++frames;
    }
    QPainter painter(this);
    if (authorMode) {
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(),QColor(20,24,32));
        painter.setPen(QPen(QColor(55,62,72),1));
        const QPointF origin=authorPixel(QVector3D());
        painter.drawLine(QPointF(0,origin.y()),QPointF(width(),origin.y()));
        painter.drawLine(QPointF(origin.x(),0),QPointF(origin.x(),height()));
        if(authorCell.size()>=2) {
            QPolygonF cell;
            for(const auto &corner:authorCell) cell<<authorPixel(corner);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(QColor(150,120,230),1.5,Qt::DashLine));
            painter.drawPolygon(cell);
        }
        for(const auto &facet:authorFacets) {
            QPolygonF polygon;
            for(const auto vertex:facet.vertices)
                if(vertex>=0 && vertex<authorPoints.size()) polygon<<authorPixel(authorPoints[vertex]);
            if(polygon.size()<3) continue;
            const QColor color=!facet.valid?QColor(245,75,75,105):
                (facet.selected?QColor(255,190,70,95):QColor(70,155,220,65));
            painter.setBrush(color); painter.setPen(QPen(color.lighter(140),2));
            painter.drawPolygon(polygon);
            if(facet.hasNormal) {
                const QPointF from=authorPixel(facet.centroid);
                const QPointF to=authorPixel(facet.centroid+facet.normal*0.28f);
                painter.setPen(QPen(facet.valid?QColor(120,255,160):QColor(255,90,90),3));
                painter.drawLine(from,to);
                const QVector2D direction(to-from);
                if(direction.lengthSquared()>1) {
                    const auto unit=direction.normalized();
                    const QPointF side(-unit.y()*5,unit.x()*5);
                    painter.drawLine(to,to-QPointF(unit.x()*10,unit.y()*10)+side);
                    painter.drawLine(to,to-QPointF(unit.x()*10,unit.y()*10)-side);
                }
            }
        }
        for(int i=0;i<authorEdges.size();++i) {
            const auto edge=authorEdges[i];
            if(edge.first<0 || edge.second<0 || edge.first>=authorPoints.size() ||
                    edge.second>=authorPoints.size()) continue;
            painter.setPen(QPen(authorSelectedEdges.contains(i)?QColor(255,190,70):
                                QColor(120,190,245),authorSelectedEdges.contains(i)?4:2));
            painter.drawLine(authorPixel(authorPoints[edge.first]),authorPixel(authorPoints[edge.second]));
        }
        for(int i=0;i<authorPoints.size();++i) {
            const QPointF at=authorPixel(authorPoints[i]);
            if(authorFirstCopy>=0 && i>=authorFirstCopy) {
                // A period copy of a vertex: hollow, labelled by its crossing.
                painter.setBrush(Qt::NoBrush);
                painter.setPen(QPen(QColor(190,160,255),1.5)); painter.drawEllipse(at,5,5);
                painter.drawText(at+QPointF(7,-5),authorCopyLabels.value(i-authorFirstCopy));
                continue;
            }
            painter.setBrush(authorSelectedVertices.contains(i)?QColor(255,190,70):Qt::white);
            painter.setPen(Qt::NoPen); painter.drawEllipse(at,5,5);
            painter.setPen(QColor(210,215,225)); painter.drawText(at+QPointF(7,-5),QString::number(i+1));
        }
    }
    // Labels are drawn through exactly the matrices the scene was drawn with,
    // so a label sits on its own primitive; a point the camera does not show
    // gets no label rather than a clamped one.
    if (!authorMode && live && !labels.isEmpty()) {
        painter.setPen(QColor(255, 235, 140));
        QFont small = painter.font();
        small.setPointSizeF(qMax(7.0, small.pointSizeF() - 1));
        painter.setFont(small);
        for (const auto &entry : labels) {
            QPointF at;
            if (!projectPoint(entry.point, &at)) continue;
            painter.drawText(at + QPointF(3, -3), entry.text);
        }
        painter.setPen(Qt::white);
        painter.setFont(QFont());
    }
    painter.setPen(Qt::white);
    QString text;
    if (!authorMode && live) {
        QFont font("Helvetica"); font.setPixelSize(18);
        painter.setFont(font); painter.setPen(Qt::black);
        for (const auto &entry : settings.texts) {
            if (!std::isfinite(entry.x) || !std::isfinite(entry.y)) continue;
            double y=entry.y;
            for (const auto &line : entry.text.split('\n')) {
                // Legacy bitmap text uses a baseline in lower-left window
                // units; every newline lowers that baseline by 18 pixels.
                if(entry.x>=0 && entry.x<=1 && y>=0 && y<=1)
                    painter.drawText(QPointF(entry.x*width(),(1-y)*height()),line);
                y-=18.0/height();
            }
        }
        painter.setFont(QFont()); painter.setPen(Qt::white);
    }
    if (!failure.isEmpty())
        text = "Viewport unavailable — " + failure +
               "\nThe console and the engine are unaffected.";
    else if (authorMode)
        text = "AUTHOR WORKPLANE (X/Y) - click Place vertex or use the exact coordinate table";
    else if (live)
        text = notice + (previewing ? "\nCamera preview — release to commit to the engine" : "");
    else
        text = "PROVISIONAL GPU FIXTURE — drag to rotate\n" + notice;
    painter.drawText(rect().adjusted(16, 16, -16, -16),
                     Qt::AlignTop | Qt::TextWordWrap, text);
}

bool Viewport::fit()
{
    double low[3], high[3];
    if (!scene.valid || camera.isEmpty() || !scene.bounds(low, high)) return false;
    camera.fit(low, high);
    previewing = true;
    update();
    if (cameraChanged) cameraChanged();
    return commitCamera();
}

bool Viewport::commitCamera()
{
    if (camera.isEmpty()) return false;
    // Nothing to say if the engine already holds this camera, either because
    // it published it or because this client already sent it.
    // The engine holds whichever is newer: a camera this client committed, or
    // the one it last published. Assigning view_matrix[][] causes no redisplay,
    // so after a commit the published matrix is stale and comparing against it
    // alone would call a genuine change "already held" (found by the phase-19
    // gate, restoring a camera the engine had been moved away from).
    const Camera &held = (!committed.isEmpty() && committed.differsFrom(published, 0))
                         ? committed : published;
    const bool known = !camera.differsFrom(held, 0);
    if (known) { previewing = false; return false; }
    if (!submitCommand || !submitCommand(camera.commands())) return false;
    // A refused boundary leaves previewing set, so it stays visible. Assigning
    // view_matrix[][] does not itself make the engine redisplay, so the next
    // snapshot published for any other reason is what confirms this camera.
    committed = camera;
    previewing = false;
    ++commits;
    return true;
}

void Viewport::orbit(double horizontalPixels, double verticalPixels)
{
    if (camera.isEmpty()) return;
    const double degrees = 3.14159265358979323846 / 180 * degreesPerPixel;
    camera.spin(horizontalPixels * degrees);
    camera.tip(-verticalPixels * degrees);
    previewing = true;
    update();
    if (cameraChanged) cameraChanged();
}

void Viewport::pan(double horizontalPixels, double verticalPixels)
{
    if (camera.isEmpty()) return;
    // The engine's arrow keys translate axis 1 across and axis 2 up for a
    // three-dimensional model, and axes 0 and 1 for a plane model.
    const bool plane = camera.dimension <= 3;
    camera.translate(plane ? 0 : 1, horizontalPixels * panPerPixel);
    camera.translate(plane ? 1 : 2, -verticalPixels * panPerPixel);
    previewing = true;
    update();
    if (cameraChanged) cameraChanged();
}

void Viewport::zoomBy(double factor)
{
    if (camera.isEmpty() || factor <= 0) return;
    camera.zoom(factor);
    previewing = true;
    update();
    if (cameraChanged) cameraChanged();
}

bool Viewport::projectPoint(const double point[3], QPointF *pixel, double *depth) const
{
    if (camera.isEmpty()) return false;
    const double aspect = double(qMax(1, height())) / qMax(1, width());
    const QMatrix4x4 clip = camera.projection(aspect) * camera.modelView();
    const QVector4D v = clip * QVector4D(float(point[0]), float(point[1]),
                                         float(point[2]), 1.f);
    if (v.w() == 0.f) return false;
    const double z = v.z() / v.w();
    if (pixel) *pixel = QPointF((v.x() / v.w() + 1) * 0.5 * qMax(1, width()),
                                (1 - v.y() / v.w()) * 0.5 * qMax(1, height()));
    if (depth) *depth = z;
    return z >= -1.0 && z <= 1.0;
}

Viewport::Pick Viewport::pickAt(const QPoint &pixel) const
{
    Pick best;
    if (!scene.valid || camera.isEmpty()) return best;
    // A point behind the near plane is not pickable.
    auto project = [&](const double *p, double out[3]) {
        QPointF at; double z = 0;
        const bool visible = projectPoint(p, &at, &z);
        out[0] = at.x(); out[1] = at.y(); out[2] = z;
        return visible;
    };
    const double x = pixel.x(), y = pixel.y();
    auto consider = [&](int type, quint64 id, int transform, double distance,
                        double depth) {
        if (distance > (type == ElementKey::Vertex ? vertexPickPixels
                                                   : edgePickPixels) &&
            type != ElementKey::Facet) return;
        // Tiers: a vertex beats an edge, an edge beats a facet. Inside one
        // tier the nearer primitive wins, and at equal depth the closer one.
        if (best.hit) {
            if (best.type > type) { /* keep the finer tier */ }
            else if (best.type < type) return;
            else if (depth > best.depth ||
                     (depth == best.depth && distance >= best.distancePixels)) return;
        }
        best.hit = true; best.type = type; best.id = id;
        best.transformIndex = transform; best.synthetic = id == 0;
        best.distancePixels = distance; best.depth = depth;
    };
    auto segment = [&](const double a[3], const double b[3], double *depth) {
        const double dx = b[0] - a[0], dy = b[1] - a[1];
        const double len2 = dx * dx + dy * dy;
        double t = len2 > 0 ? ((x - a[0]) * dx + (y - a[1]) * dy) / len2 : 0;
        t = qBound(0.0, t, 1.0);
        const double px = a[0] + t * dx - x, py = a[1] + t * dy - y;
        *depth = a[2] + t * (b[2] - a[2]);
        return std::sqrt(px * px + py * py);
    };
    for (const auto &e : scene.edges) {
        double p[2][3];
        if (!project(e.point[0], p[0]) || !project(e.point[1], p[1])) continue;
        for (int i = 0; i < 2; ++i) {
            const double d = std::hypot(p[i][0] - x, p[i][1] - y);
            if (e.vertexId[i]) consider(ElementKey::Vertex, e.vertexId[i],
                                        e.transformIndex, d, p[i][2]);
        }
        double depth = 0;
        const double d = segment(p[0], p[1], &depth);
        if (e.edgeId) consider(ElementKey::Edge, e.edgeId, e.transformIndex, d, depth);
    }
    for (const auto &f : scene.facets) {
        double p[3][3];
        bool visible = true;
        for (int i = 0; i < 3 && visible; ++i) visible = project(f.point[i], p[i]);
        if (!visible) continue;
        for (int i = 0; i < 3; ++i) {
            const double d = std::hypot(p[i][0] - x, p[i][1] - y);
            if (f.vertexId[i]) consider(ElementKey::Vertex, f.vertexId[i],
                                        f.transformIndex, d, p[i][2]);
            double depth = 0;
            const double edge = segment(p[i], p[(i + 1) % 3], &depth);
            // A facet's corner segment is the wireframe of a real edge
            // element: the encoding carries that edge's packed source ID
            // (D-056), so it picks as that edge, exactly as the legacy screen
            // backend picks it (glutgraph.c Oglz_facet). It also still makes
            // the facet easier to hit at its own boundary.
            if (f.edgeId[i]) consider(ElementKey::Edge, f.edgeId[i],
                                      f.transformIndex, edge, depth);
            if (edge <= edgePickPixels)
                consider(ElementKey::Facet, f.facetId, f.transformIndex, edge, depth);
        }
        // Barycentric containment in pixel space, then the depth at that point.
        const double x1 = p[0][0], y1 = p[0][1], x2 = p[1][0], y2 = p[1][1];
        const double x3 = p[2][0], y3 = p[2][1];
        const double area = (y2 - y3) * (x1 - x3) + (x3 - x2) * (y1 - y3);
        if (area == 0) continue;
        const double a = ((y2 - y3) * (x - x3) + (x3 - x2) * (y - y3)) / area;
        const double b = ((y3 - y1) * (x - x3) + (x1 - x3) * (y - y3)) / area;
        const double c = 1 - a - b;
        if (a < 0 || b < 0 || c < 0) continue;
        const double depth = a * p[0][2] + b * p[1][2] + c * p[2][2];
        consider(ElementKey::Facet, f.facetId, f.transformIndex, 0, depth);
    }
    return best;
}

void Viewport::mousePressEvent(QMouseEvent *event)
{
    setFocus();
    last = event->position().toPoint();
    pressed = last;
    dragged = false;
}

void Viewport::mouseMoveEvent(QMouseEvent *event)
{
    const QPoint now = event->position().toPoint();
    const QPoint delta = now - last;
    if (delta.isNull()) return;
    last = now;
    if (!(event->buttons() & (Qt::LeftButton | Qt::MiddleButton))) return;
    if ((now - pressed).manhattanLength() > 3) dragged = true;
    if(authorMode) return;
    if (!scene.valid || camera.isEmpty()) {      // provisional fixture only
        if (event->buttons() & Qt::LeftButton) {
            yaw += delta.x(); pitch += delta.y(); update();
        }
        return;
    }
    const bool panning = (event->buttons() & Qt::MiddleButton) ||
                         (event->modifiers() & Qt::ShiftModifier);
    if (panning) pan(delta.x(), delta.y());
    else orbit(delta.x(), delta.y());
}

void Viewport::mouseReleaseEvent(QMouseEvent *event)
{
    // Dragging stays local and responsive; the engine sees one command at the
    // end of the gesture, at a valid boundary.
    if(authorMode) {
        if(!dragged && event->button()==Qt::LeftButton && authorClicked)
            authorClicked(authorCoordinate(event->position().toPoint()));
        dragged=false; return;
    }
    if (previewing) commitCamera();
    // A click that did not drag is a pick. Navigation and selection therefore
    // share one button without either stealing the other's gesture.
    if (!dragged && event->button() == Qt::LeftButton && picked)
        picked(pickAt(event->position().toPoint()));
    dragged = false;
}

QPointF Viewport::authorPixel(const QVector3D &point) const
{
    const double scale=qMax(40.0,qMin(width(),height())/4.0);
    return QPointF(width()/2.0+point.x()*scale,height()/2.0-point.y()*scale);
}

QPointF Viewport::authorCoordinate(const QPoint &pixel) const
{
    const double scale=qMax(40.0,qMin(width(),height())/4.0);
    return QPointF((pixel.x()-width()/2.0)/scale,(height()/2.0-pixel.y())/scale);
}

void Viewport::setAuthorOverlay(const QVector<QVector3D> &points,
    const QVector<QPair<int,int>> &edges,const QVector<int> &vertices,
    const QVector<int> &selectedEdges,const QVector<AuthorFacetOverlay> &facets)
{
    authorPoints=points; authorEdges=edges;
    authorFacets=facets;
    authorSelectedVertices=vertices; authorSelectedEdges=selectedEdges;
    update();
}

void Viewport::setAuthorPeriodic(int firstCopy,const QVector<QString> &copyLabels,const QVector<QVector3D> &cell)
{
    authorFirstCopy=firstCopy; authorCopyLabels=copyLabels; authorCell=cell;
    update();
}

void Viewport::clearAuthorOverlay()
{
    authorFirstCopy=-1; authorCopyLabels.clear(); authorCell.clear();
    authorPoints.clear(); authorEdges.clear();
    authorFacets.clear();
    authorSelectedVertices.clear(); authorSelectedEdges.clear(); update();
}

void Viewport::wheelEvent(QWheelEvent *event)
{
    const double notches = event->angleDelta().y() / 120.0;
    if (notches == 0.0 || !scene.valid) { QOpenGLWidget::wheelEvent(event); return; }
    zoomBy(std::pow(zoomPerNotch, notches));
    commitCamera();
    event->accept();
}

void Viewport::keyPressEvent(QKeyEvent *event)
{
    if (!scene.valid || camera.isEmpty()) { QOpenGLWidget::keyPressEvent(event); return; }
    const double step = 6.0 / degreesPerPixel;       // one engine graphics step
    switch (event->key()) {
    case Qt::Key_Left:  orbit(-step, 0); break;
    case Qt::Key_Right: orbit(step, 0); break;
    case Qt::Key_Up:    orbit(0, -step); break;
    case Qt::Key_Down:  orbit(0, step); break;
    case Qt::Key_Plus: case Qt::Key_Equal: zoomBy(zoomPerNotch); break;
    case Qt::Key_Minus: zoomBy(1 / zoomPerNotch); break;
    case Qt::Key_F: fit(); return;
    default: QOpenGLWidget::keyPressEvent(event); return;
    }
    commitCamera();
    event->accept();
}
