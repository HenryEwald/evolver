#include "scenerenderer.h"
#include "selection.h"
#include <cmath>
#include <algorithm>

static constexpr int kStride = 10;

bool SceneRenderer::initialize(QString *failure)
{
    initializeOpenGLFunctions();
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
            "varying vec3 rgb; uniform float opacity; void main(){gl_FragColor=vec4(rgb,opacity);}") ||
        !program.link()) {
        *failure = "Shader program failed: " + program.log();
        return false;
    }
    if (!sceneBuffer.create()) {
        *failure = "Cannot create GPU geometry buffer";
        return false;
    }
    glEnable(GL_DEPTH_TEST);
    return true;
}


// Packed indices use the engine's published offset width and valid bit (storage.h ELNAME).
QString SceneRenderer::elementIndexText(quint64 packedId) const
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

void SceneRenderer::rebuild()
{
    if (!snapshot_) return;
    const Snapshot &scene = *snapshot_;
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
    labels_.clear();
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
        labels_.append(entry);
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
            // psgraph.c labels_ a facet at its centroid, and only when it is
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

void SceneRenderer::draw(int offsetFloats, int count, unsigned mode)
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

void SceneRenderer::destroy()
{
    sceneBuffer.destroy();
    program.removeAllShaders();
    snapshot_ = nullptr;
    sceneDirty = true;
}

void SceneRenderer::setScene(const Snapshot &scene, const DisplayState &display,
                             const ViewPresentation &, int type, quint64 id)
{
    snapshot_ = &scene;
    settings = display;
    highlight = type; highlightId = id;
    if (!scene.valid) {
        facetFloats = edgeFloats = highlightFloats = 0;
        labels_.clear();
    }
    markDirty();
}

void SceneRenderer::markDirty() { sceneDirty = true; }

void SceneRenderer::begin()
{
    glEnable(GL_DEPTH_TEST);
    program.bind();
    program.setUniformValue("opacity",1.f);
    for (const char *name : {"position", "normal", "color", "shaded"}) program.enableAttributeArray(name);
}

void SceneRenderer::end()
{
    for (const char *name : {"position", "normal", "color", "shaded"}) program.disableAttributeArray(name);
    program.release();
}

void SceneRenderer::paint(const Camera &camera, const QMatrix4x4 &projection, const ViewPresentation &)
{
    if (!program.isLinked()) return;
    if (sceneDirty) rebuild();
    begin();
    program.setUniformValue("projection", projection);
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
    end();
}
void SceneRenderer::paintFixture(QOpenGLBuffer &buffer, const QMatrix4x4 &projection)
{
    if (!program.isLinked()) return;
    begin();
    if (buffer.bind()) {
        program.setUniformValue("projection", projection);
        const QMatrix4x4 identity;
        program.setUniformValue("modelview", identity);
        program.setUniformValue("normals", identity);
        draw(0, 12 * kStride, GL_TRIANGLES);
        buffer.release();
    }
    end();
}

void SceneRenderer::paintDesign(const Fluid::DesignScene &scene,const Camera &camera,const QMatrix4x4 &projection)
{
    if(!program.isLinked()) return;
    QVector<const Fluid::DesignTriangle *> ordered;
    for(const auto &t:scene.triangles)ordered<<&t;
    for(const auto &t:scene.meshTriangles)ordered<<&t;
    const auto clip=projection*camera.modelView();
    auto depth=[&](const Fluid::DesignTriangle *t){QVector3D c;for(auto &p:t->p)c+=QVector3D(p[0],p[1],p[2])/3;auto v=clip*QVector4D(c,1);return v.z()/v.w();};
    std::stable_sort(ordered.begin(),ordered.end(),[&](auto a,auto b){
        if((a->rgba[3]==1)!=(b->rgba[3]==1))return a->rgba[3]==1;
        return depth(a)>depth(b);
    });
    QVector<float> vertices;
    for(auto t:ordered)for(auto &p:t->p){for(float v:p)vertices<<v;for(float v:t->n)vertices<<v;for(int k=0;k<3;++k)vertices<<t->rgba[k];vertices<<1.f;}
    const auto &tokens=Theme::tokens(Theme::current());
    auto lines=[&](const auto &list,QColor color){for(auto &l:list)for(int i=0;i<2;++i){for(int k=0;k<3;++k)vertices<<l[i*3+k];vertices<<0.f<<0.f<<0.f<<float(color.redF())<<float(color.greenF())<<float(color.blueF())<<0.f;}};
    lines(scene.lines,tokens.border);lines(scene.pinnedLines,tokens.accent);lines(scene.meshLines,tokens.mutedText);lines(scene.contactLines,tokens.edgeConstraint);
    begin();program.setUniformValue("projection",projection);program.setUniformValue("modelview",camera.modelView());
    program.setUniformValue("normals",camera.axisRotation()*camera.modelView());glDisable(GL_CULL_FACE);
    if(sceneBuffer.bind()) {
        sceneBuffer.allocate(vertices.constData(),int(vertices.size()*sizeof(float)));
        glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(1,1);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        for(int i=0;i<ordered.size();) {
            int end=i+1;const float alpha=ordered[i]->rgba[3];while(end<ordered.size()&&ordered[end]->rgba[3]==alpha)++end;
            glDepthMask(alpha==1?GL_TRUE:GL_FALSE);program.setUniformValue("opacity",alpha);draw(i*30,(end-i)*30,GL_TRIANGLES);i=end;
        }
        glDepthMask(GL_TRUE);glDisable(GL_BLEND);glDisable(GL_POLYGON_OFFSET_FILL);program.setUniformValue("opacity",1.f);
        int offset=int(ordered.size())*30;
        for(auto list:{&scene.lines,&scene.pinnedLines,&scene.meshLines,&scene.contactLines}) {
            glLineWidth(list==&scene.pinnedLines?3.f:1.f);draw(offset,int(list->size())*20,GL_LINES);offset+=int(list->size())*20;
        }
        glLineWidth(1);sceneBuffer.release();
    }
    end();markDirty();
}
