#include "scenerenderer.h"
#include "selection.h"
#include "detailregion.h"
#include <cmath>
#include <algorithm>
#include <QHash>
#include <QSet>
#include <QVector3D>

static constexpr int kStride = 10;

bool SceneRenderer::initialize(QString *failure)
{
    initializeOpenGLFunctions();
    // GLSL 1.20: a headlight in eye space, so a facet's published normal is the
    // only shading input. Lines carry shaded = 0 and keep their flat colour.
    const bool legacyReady = !(!legacyProgram.addShaderFromSourceCode(QOpenGLShader::Vertex,
            "attribute vec3 position; attribute vec3 normal; attribute vec3 color;"
            "attribute float shaded; varying vec3 modelPos; varying vec3 rgb; varying float brightness; uniform float pointSize;"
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
            "  brightness = mix(1.0,0.35+0.65*lambert,shaded);"
            "  modelPos = position; rgb = mix(color, color*(0.35+0.65*lambert), shaded);"
            "  gl_PointSize = pointSize;"
            "  gl_Position = projection*eye;}") ||
        !legacyProgram.addShaderFromSourceCode(QOpenGLShader::Fragment,
            "varying vec3 rgb; varying vec3 modelPos; varying float brightness; uniform float opacity; uniform vec4 clipPlane; uniform float clipping;"
            "uniform float tint; uniform vec3 frontTint; uniform vec3 backTint;"
            "uniform vec3 frontLine; uniform float frontAt; uniform vec3 glint;"
            "void main(){if(clipping>0.5 && dot(clipPlane.xyz,modelPos)>clipPlane.w)discard;vec3 base = tint > 0.5 ? (gl_FrontFacing ? frontTint : backTint)*brightness : rgb;"
            // D-316: nothing beyond the front; a soft, lit edge behind it.
            "float ahead=frontAt*1.34-dot(frontLine,vec3(gl_FragCoord.xy,1.0));if(ahead<=0.0)discard;"
            "float solid=min(ahead/0.34,1.0);"
            "gl_FragColor=vec4(mix(glint,base,frontAt<1.0?solid:1.0),opacity*(frontAt<1.0?solid:1.0));}") ||
        !legacyProgram.link());
    const QString legacyLog=legacyProgram.log();
    // VD-5: Studio is optional; the unchanged headlight remains the fallback.
    const bool studioReady = !(!studioProgram.addShaderFromSourceCode(QOpenGLShader::Vertex,
        "attribute vec3 position; attribute vec3 normal; attribute vec3 color; attribute float shaded;"
        "uniform mat4 projection; uniform mat4 modelview; uniform mat4 normals; uniform float pointSize;"
        "uniform float edgePixels; uniform float edgeLeast; varying float fade;"
        "varying vec3 rgb; varying vec3 eyeNormal; varying float lit; varying vec3 modelPos;"
        "void main(){vec4 eye=modelview*vec4(position,1.0);vec3 raw=(normals*vec4(normal,0.0)).xyz;"
        "float len=length(raw);eyeNormal=len>0.0?raw/len:vec3(0.0,0.0,1.0);"
        "rgb=color;lit=shaded;modelPos=position;gl_PointSize=pointSize;gl_Position=projection*eye;"
        // D-300: an edge of a soap film carries twice its facet's area vector
        // as its normal. seen and whole are the facet's size in pixels as
        // projected and face on; whole keeps a coarse film seen edge on.
        "fade=1.0;if(edgePixels>0.0 && len>0.0){float px=edgePixels/gl_Position.w;"
        "float seen=px*sqrt(abs(raw.z));float whole=px*sqrt(len);"
        "fade=max(edgeLeast,max(smoothstep(3.0,9.0,seen),smoothstep(20.0,40.0,whole)));}}") ||
        !studioProgram.addShaderFromSourceCode(QOpenGLShader::Fragment,
        "varying vec3 rgb; varying vec3 eyeNormal; varying float lit; varying vec3 modelPos; varying float fade;"
        "uniform vec3 skyColor; uniform vec3 groundColor; uniform vec3 keyDirection; uniform vec3 fillDirection;"
        "uniform float opacity; uniform vec4 clipPlane; uniform float clipping;"
        "uniform float tint; uniform vec3 frontTint; uniform vec3 backTint;"
        "void main(){if(clipping>0.5 && dot(clipPlane.xyz,modelPos)>clipPlane.w)discard;if(fade<0.01)discard;"
        "vec3 base=tint>0.5?(gl_FrontFacing?frontTint:backTint):rgb;"
        "vec3 n=normalize(eyeNormal)*(gl_FrontFacing?1.0:-1.0);float up=0.5-0.5*n.y;"
        "vec3 ambient=mix(groundColor,skyColor,up);float key=max(dot(n,keyDirection),0.0);"
        "float fill=max(dot(n,fillDirection),0.0);vec3 h=normalize(keyDirection+vec3(0.0,0.0,1.0));"
        "float spec=pow(max(dot(n,h),0.0),32.0)*0.15;"
        "vec3 shadedColor=base*(0.35*ambient+0.65*key+0.195*fill)+vec3(spec);"
        "gl_FragColor=vec4(mix(base,shadedColor,lit),opacity*fade);}") || !studioProgram.link());
    if(!legacyReady && !studioReady) {
        *failure="Both lighting programs failed: "+legacyLog+"; "+studioProgram.log();return false;
    }
    if(!studioReady) studioFailure="Studio lighting unavailable; using Legacy: "+studioProgram.log();
    else if(!legacyReady) studioFailure="Legacy lighting unavailable; using Studio: "+legacyLog;
    // D-313: an entrance is decoration, so without this program a model simply appears.
    revealProgram.addShaderFromSourceCode(QOpenGLShader::Vertex,
        "attribute vec3 position; attribute vec3 normal; uniform mat4 projection; uniform mat4 modelview; uniform mat4 normals;"
        "uniform float part; uniform float edgePixels; varying vec3 eyeNormal; varying float dense;"
        "void main(){vec3 raw=(normals*vec4(normal,0.0)).xyz;float len=length(raw);"
        "eyeNormal=len>0.0?raw/len:vec3(0.0,0.0,1.0);gl_Position=projection*(modelview*vec4(position,1.0));dense=1.0;"
        // Drawn again over itself, a line needs a hair of depth to win.
        "if(part>0.5)gl_Position.z-=0.00002*gl_Position.w;"
        "if(part<1.5 && edgePixels>0.0 && len>0.0){float px=edgePixels/gl_Position.w;"
        "dense=max(0.10,max(smoothstep(3.0,9.0,px*sqrt(abs(raw.z))),smoothstep(20.0,40.0,px*sqrt(len))));}}");
    revealProgram.addShaderFromSourceCode(QOpenGLShader::Fragment,
        "varying vec3 eyeNormal; varying float dense; uniform float part; uniform vec3 line; uniform float wire; uniform float film;"
        "uniform vec3 topColor; uniform vec3 bottomColor; uniform vec3 outline; uniform float windowHeight; uniform float soft;"
        // How much of a place the front has passed; 0 at front=0, 1 at front=1 everywhere. No softness: a plain fade.
        "float passed(float s,float front){if(soft<=0.0)return front;float f=front*(1.0+soft);return 1.0-smoothstep(f-soft,f,s);}"
        "void main(){float s=clamp(dot(line,vec3(gl_FragCoord.xy,1.0)),0.0,1.0);float shown=passed(s,film);"
        "if(part<0.5){vec3 back=mix(bottomColor,topColor,clamp(gl_FragCoord.y/windowHeight,0.0,1.0));"
        "gl_FragColor=vec4(back,1.0-shown);}"
        "else if(part<1.5)gl_FragColor=vec4(outline,dense*passed(s,wire)*(1.0-shown));"
        "else{float d=(s-film*(1.0+soft)+0.55*soft)/(0.42*soft);float band=exp(-d*d)*smoothstep(0.0,0.08,film)*(1.0-smoothstep(0.92,1.0,film));"
        "float thick=1.1*abs(eyeNormal.z)+1.6*s+0.5*eyeNormal.x;"
        "vec3 hue=0.5+0.5*cos(6.28318*(thick+vec3(0.0,0.33,0.67)));"
        "gl_FragColor=vec4(hue,0.38*band*shown);}}");
    revealProgram.link();
    if (!backgroundBuffer.create() || !sceneBuffer.create() || !designBuffer.create() || !hoverBuffer.create()) {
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
    classVertices.clear(); pointVertices.clear(); gridVertices.clear(); classCounts.clear(); gridStep=0;
    sortValid=false;
    sceneTheme=Theme::current();
    const auto &tokens=Theme::tokens(sceneTheme);
    const auto style=RenderRules::rules(presentation.style,settings.hiddenSurface);
    using FacetKey=QPair<quint64,qint32>;
    struct Centre { double p[3]={0,0,0}; int corners=0; };
    QHash<FacetKey,Centre> centres;
    if(presentation.shrink>0) for(const auto &f:scene.facets) {
        auto &c=centres[{f.facetId,f.transformIndex}];
        for(const auto &p:f.point) {for(int k=0;k<3;++k)c.p[k]+=p[k];++c.corners;}
    }
    for(auto &c:centres)for(double &x:c.p)x/=c.corners;
    QSet<FacetKey> vertices;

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
    auto marker=[&](quint64 id,qint32 transform,const double *p) {
        if(!presentation.vertexMarkers || !id || vertices.contains({id,transform}))return;
        vertices.insert({id,transform});
        const float rgb[3]={float(tokens.text.redF()),float(tokens.text.greenF()),float(tokens.text.blueF())};
        push(pointVertices,p,nullptr,rgb,0.f);
    };
    auto wireRange=[&](qint32 type,float rgb[3]) -> QVector<float> * {
        const auto c=RenderRules::edgeClass(type);
        ++classCounts[c];
        if(presentation.edgeClasses && c!=RenderRules::EdgeClass::Regular) {
            const auto color=RenderRules::edgeClassColor(c,tokens);
            rgb[0]=color.redF();rgb[1]=color.greenF();rgb[2]=color.blueF();
            return &classVertices;
        }
        return style.engineEdges || style.allEdges ? &edgeVertices : nullptr;
    };
    for (const auto &source : scene.facets) {
        auto f=source; // Display-only shrink; published snapshot remains immutable.
        if(presentation.shrink>0)for(auto &p:f.point)
            RenderRules::shrinkToward(centres.value({f.facetId,f.transformIndex}).p,presentation.shrink,p);
        if(f.color!=clear && f.color!=unshown)for(int i=0;i<3;++i)marker(f.vertexId[i],f.transformIndex,f.point[i]);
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
        // A merged facet (D-301) carries the normal of the facet it stands for.
        const bool perVertex = havePublished && (settings.interpNormals || scene.simplified);
        for (int i = 0; i < 3; ++i) {
            const int a = (i + 1) % 3, b = (i + 2) % 3;
            flat[i] = (f.point[1][a] - f.point[0][a]) * (f.point[2][b] - f.point[0][b])
                    - (f.point[1][b] - f.point[0][b]) * (f.point[2][a] - f.point[0][a]);
        }
        const double length = std::sqrt(flat[0]*flat[0] + flat[1]*flat[1] + flat[2]*flat[2]);
        const double area[3] = {flat[0], flat[1], flat[2]}; // twice the area vector
        const bool merged = !DetailRegion::real(scene, f);
        if (length > 0) for (int k = 0; k < 3; ++k) flat[k] /= length;
        // Oglz_facet: the interior is painted only while hidden-surface mode
        // is on and the facet is not UNSHOWN; CLEAR is transparent.
        const bool paint = style.fills && f.color != unshown &&
                           f.color != clear;
        if (paint) {
            float rgb[3];
            facetColour(f.color, rgb);
            if(style.fillsAsBackground) {rgb[0]=tokens.viewportBottom.redF();rgb[1]=tokens.viewportBottom.greenF();rgb[2]=tokens.viewportBottom.blueF();}
            for (int i = 0; i < 3; ++i)
                push(facetVertices, f.point[i], perVertex ? f.normal[i] : flat, rgb, style.fillsAsBackground ? 0.f : shaded);
            // The back of a two-sided facet is a second, reversed triangle in
            // its own colour, offset along the reversed normal by `thickness`,
            // exactly as Oglz_facet draws it. A backcolor equal to the front,
            // or CLEAR, means there is no distinct back to draw.
            if (f.backColor != f.color && f.backColor != clear) {
                float back[3];
                facetColour(f.backColor, back);
                if(style.fillsAsBackground)for(int k=0;k<3;++k)back[k]=rgb[k];
                double backnorm[3];
                for (int k = 0; k < 3; ++k) backnorm[k] = -flat[k];
                for (int i = 2; i >= 0; --i) {
                    double x[3], n[3];
                    for (int k = 0; k < 3; ++k)
                        x[k] = f.point[i][k] + settings.thickness * backnorm[k];
                    for (int k = 0; k < 3; ++k)
                        n[k] = perVertex ? -f.normal[i][k] : backnorm[k];
                    push(facetVertices, x, n, back, style.fillsAsBackground ? 0.f : shaded);
                }
            }
        }
        // The soapfilm wireframe travels in the facet record: corner i carries
        // the colour, type and source ID of the facet edge leaving it.
        for (int i = 0; i < 3; ++i) {
            if (f.edgeColor[i] == clear) continue;
            // Oglz_facet: an INVISIBLE_EDGE is drawn only while edgeshow is on
            // and the facet is not UNSHOWN.
            if ((style.engineEdges && !settings.edgesShown) || f.color == unshown)
                if ((f.edgeType[i] & edgeTypeBits) == invisibleEdge) continue;
            float wire[3];
            if (!evolverColor(f.edgeColor[i], wire))
                for (int k = 0; k < 3; ++k) wire[k] = defaultEdge[k];
            auto range=wireRange(f.edgeType[i],wire);
            if(range) {
                // Rims, junctions and boundaries are curves, so they never
                // crowd the picture; every other edge can fade (D-300).
                using namespace EvolverDisplay;
                const bool curve=f.edgeType[i] & (singleEdge|boundaryEdge|bareEdge|tripleEdge);
                // An edge of a merged facet is not an edge of the mesh, so it
                // always fades, as if its facet had next to no size (D-301).
                static constexpr double none[3]={0,0,1e-12};
                const double *size=curve?nullptr:merged?none:area;
                push(*range,f.point[i],size,wire,0.f);
                push(*range,f.point[(i+1)%3],size,wire,0.f);
            }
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
        if (style.engineEdges && !settings.edgesShown && (e.type & edgeTypeBits) == invisibleEdge) continue;
        float rgb[3];
        if (!evolverColor(e.color, rgb))
            for (int k = 0; k < 3; ++k) rgb[k] = defaultEdge[k];
        auto range=wireRange(e.type,rgb);
        if(range)for(int i=0;i<2;++i)push(*range,e.point[i],nullptr,rgb,0.f);
        for(int i=0;i<2;++i)marker(e.vertexId[i],e.transformIndex,e.point[i]);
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
    const auto matches=[&](int type,quint64 id) {
        const auto source=sourceHighlights.constFind(type);
        return id && ((highlight==type && highlightId==id) ||
               (source!=sourceHighlights.cend() && source->contains(unorientedElementId(id))));
    };
    const auto active=[&](int type) { return highlight==type || sourceHighlights.contains(type); };
    if (active(ElementKey::Vertex)) {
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
            if (!matches(ElementKey::Vertex,v)) return;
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
    }
    if (active(ElementKey::Edge)) {
        // An edge reaches the display either as its own primitive (the string
        // model) or as one side of a facet record (the soapfilm wireframe).
        // Both carry the same packed source ID, so both light up.
        for (const auto &e : scene.edges) {
            if (!matches(ElementKey::Edge,e.edgeId)) continue;
            push(highlightVertices, e.point[0], nullptr, selected, 0.f);
            push(highlightVertices, e.point[1], nullptr, selected, 0.f);
        }
        for (const auto &f : scene.facets)
            for (int i = 0; i < 3; ++i) {
                if (!matches(ElementKey::Edge,f.edgeId[i])) continue;
                push(highlightVertices, f.point[i], nullptr, selected, 0.f);
                push(highlightVertices, f.point[(i + 1) % 3], nullptr, selected, 0.f);
            }
    }
    if (active(ElementKey::Facet)) {
        for (const auto &f : scene.facets) {
            if (!matches(ElementKey::Facet,f.facetId)) continue;
            for (int i = 0; i < 3; ++i) {
                push(highlightVertices, f.point[i], nullptr, selected, 0.f);
                push(highlightVertices, f.point[(i + 1) % 3], nullptr, selected, 0.f);
            }
        }
    }
    if(!sourceVertices.isEmpty()) {
        // Deduplicate adjacent primitives while retaining transformed copies.
        QSet<QPair<quint64,int>> seen;
        const auto number=[&](quint64 id,int copy,const double *point) {
            if(seen.size()>=240) return;
            id=unorientedElementId(id);
            const auto found=sourceVertices.constFind(id);
            if(found==sourceVertices.cend() || seen.contains({id,copy})) return;
            seen.insert({id,copy});
            labels_.append({found.value(),{point[0],point[1],point[2]},true});
        };
        for(const auto &edge:scene.edges)
            for(int i=0;i<2;++i) number(edge.vertexId[i],edge.transformIndex,edge.point[i]);
        for(const auto &facet:scene.facets)
            for(int i=0;i<3;++i) number(facet.vertexId[i],facet.transformIndex,facet.point[i]);
    }
    if(presentation.grid && scene.spaceDimension==3) {
        double low[3],high[3];
        if(scene.bounds(low,high)) {
            double extent=0,c[3];for(int k=0;k<3;++k){extent=qMax(extent,high[k]-low[k]);c[k]=(low[k]+high[k])/2;}
            gridStep=RenderRules::gridSpacing(extent);
            if(gridStep>0)for(int axis=0;axis<2;++axis) {
                // Keep loop indices bounded even for a model far from the origin.
                const double first=std::ceil((c[axis]-extent)/gridStep);
                const int count=qMin(64,int(std::ceil(2*extent/gridStep))+1);
                for(int i=0;i<count;++i) {
                    const double tick=first+i;
                    if(tick*gridStep>c[axis]+extent)break;
                    double a[3]={c[0]-extent,c[1]-extent,low[2]},b[3]={c[0]+extent,c[1]+extent,low[2]};
                    a[axis]=b[axis]=tick*gridStep;
                    const auto col=std::fmod(tick,5)==0?tokens.gridMajor:tokens.gridMinor;
                    const float rgb[3]={float(col.redF()),float(col.greenF()),float(col.blueF())};
                    push(gridVertices,a,nullptr,rgb,0);push(gridVertices,b,nullptr,rgb,0);
                }
            }
        }
    }
    facetFloats=int(facetVertices.size()); edgeFloats=int(edgeVertices.size());
    classFloats=int(classVertices.size()); pointFloats=int(pointVertices.size()); gridFloats=int(gridVertices.size());
    highlightFloats=int(highlightVertices.size());
    upload();sceneDirty=false;
}
void SceneRenderer::upload()
{
    if(sceneBuffer.isCreated() && sceneBuffer.bind()) {
        QVector<float> joined=facetVertices;
        joined.append(edgeVertices);joined.append(classVertices);joined.append(pointVertices);joined.append(gridVertices);joined.append(highlightVertices);
        sceneBuffer.allocate(joined.constData(),int(joined.size()*sizeof(float)));sceneBuffer.release();
    }
}
void SceneRenderer::sortFills(const Camera &camera)
{
    const auto view=camera.modelView();
    if(sortValid && view==sortedView)return;
    struct Triangle { int offset; float depth; };
    QVector<Triangle> order;
    for(int i=0;i<facetFloats;i+=3*kStride) {
        QVector3D c;for(int v=0;v<3;++v)c+=QVector3D(facetVertices[i+v*kStride],facetVertices[i+v*kStride+1],facetVertices[i+v*kStride+2])/3;
        order.append({i,(view*QVector4D(c,1)).x()});
    }
    std::stable_sort(order.begin(),order.end(),[](auto a,auto b){return a.depth<b.depth;});
    QVector<float> sorted;sorted.reserve(facetFloats);
    for(auto t:order)for(int i=0;i<3*kStride;++i)sorted.append(facetVertices[t.offset+i]);
    facetVertices=std::move(sorted);upload();sortedView=view;sortValid=true;
}

void SceneRenderer::draw(int offsetFloats, int count, unsigned mode)
{
    if (count <= 0) return;
    const int stride = kStride * int(sizeof(float));
    const int base = offsetFloats * int(sizeof(float));
    const int f = int(sizeof(float));
    drawing->setAttributeBuffer("position", GL_FLOAT, base, 3, stride);
    drawing->setAttributeBuffer("normal", GL_FLOAT, base + 3 * f, 3, stride);
    drawing->setAttributeBuffer("color", GL_FLOAT, base + 6 * f, 3, stride);
    drawing->setAttributeBuffer("shaded", GL_FLOAT, base + 9 * f, 1, stride);
    glDrawArrays(mode, 0, count / kStride);
}

// D-300: edges one pixel apart paint a fine mesh solid black. Studio fades an
// edge with the size of its facet on screen, so zooming in brings the mesh
// back. Legacy lighting keeps every edge, as its picture is frozen (VD-5).
void SceneRenderer::fadeDenseEdges(const Camera &camera,const QMatrix4x4 &projection,double dpr,float least)
{
    if(drawing!=&studioProgram)return;
    GLint view[4]={0,0,0,0};glGetIntegerv(GL_VIEWPORT,view);
    const double perEye=projection.row(1).toVector3D().length()*view[3]/2/qMax(.1,dpr);
    // The normal matrix scales an area vector once; an area grows twice.
    double scale=std::cbrt(std::abs(camera.modelView().determinant()));
    // Past the detailed part of a simplified mesh its edges would end in a
    // rectangle, so none show until the detail covers the view (D-301).
    if(snapshot_ && !DetailRegion::covers(*snapshot_,projection*camera.modelView()))scale*=1e-12;
    drawing->setUniformValue("edgePixels",float(perEye*std::sqrt(scale)));drawing->setUniformValue("edgeLeast",least);
    glEnable(GL_BLEND);blendOver();
}

void SceneRenderer::destroy()
{
    hoverBuffer.destroy();hoverFloats=0;hoverDirty=false;hoverPoints.clear();
    designBuffer.destroy();sceneBuffer.destroy();backgroundBuffer.destroy();studioProgram.removeAllShaders();revealProgram.removeAllShaders();studioFailure.clear();drawing=&legacyProgram;
    legacyProgram.removeAllShaders();
    snapshot_ = nullptr;
    sceneDirty = true;
}

void SceneRenderer::setScene(const Snapshot &scene, const DisplayState &display,
                             const ViewPresentation &p, int type, quint64 id)
{
    snapshot_ = &scene;
    settings = display;presentation=p;
    highlight = type; highlightId = id;
    if (!scene.valid) {
        facetFloats = edgeFloats = classFloats = pointFloats = gridFloats = highlightFloats = 0;classCounts.clear();gridStep=0;
        labels_.clear();
    }
    markDirty();
}

void SceneRenderer::markDirty() { sceneDirty = true; }

void SceneRenderer::begin()
{
    glEnable(GL_DEPTH_TEST);drawing->bind();drawing->setUniformValue("clipping",0.f);
    if(drawing==&studioProgram) {
        drawing->setUniformValue("skyColor",QVector3D(1,1,1));drawing->setUniformValue("groundColor",QVector3D(.45f,.45f,.5f));
        drawing->setUniformValue("keyDirection",QVector3D(-.4f,-.5f,.75f).normalized());
        drawing->setUniformValue("fillDirection",QVector3D(.5f,.3f,.6f).normalized());drawing->setUniformValue("clipping",0.f);
    }
    if(drawing==&legacyProgram){drawing->setUniformValue("frontLine",QVector3D());drawing->setUniformValue("frontAt",2.f);}
    drawing->setUniformValue("opacity",1.f);drawing->setUniformValue("tint",0.f);drawing->setUniformValue("pointSize",1.f);
    if(drawing==&studioProgram)drawing->setUniformValue("edgePixels",0.f);
    for(const char *name:{"position","normal","color","shaded"})drawing->enableAttributeArray(name);
}
void SceneRenderer::end()
{
    for(const char *name:{"position","normal","color","shaded"})drawing->disableAttributeArray(name);
    drawing->release();
}
void SceneRenderer::background()
{
    const auto &t=Theme::tokens(Theme::current());
    QVector<float> quad;
    for(auto p:{QPointF(-1,-1),QPointF(1,-1),QPointF(1,1),QPointF(-1,-1),QPointF(1,1),QPointF(-1,1)}) {
        const auto c=p.y()>0?t.viewportTop:t.viewportBottom;
        quad<<float(p.x())<<float(p.y())<<0.f<<0.f<<0.f<<0.f<<float(c.redF())<<float(c.greenF())<<float(c.blueF())<<0.f;
    }
    drawing=legacyProgram.isLinked()?&legacyProgram:&studioProgram;begin();glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);
    backgroundBuffer.bind();backgroundBuffer.allocate(quad.constData(),int(quad.size()*sizeof(float)));
    drawing->setUniformValue("projection",QMatrix4x4());drawing->setUniformValue("modelview",QMatrix4x4());drawing->setUniformValue("normals",QMatrix4x4());
    draw(0,int(quad.size()),GL_TRIANGLES);backgroundBuffer.release();
    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);end();
}
void SceneRenderer::paint(const Camera &camera,const QMatrix4x4 &projection,const ViewPresentation &p,bool dragging,double dpr)
{
    if(!legacyProgram.isLinked() && !studioProgram.isLinked())return;
    if(!(presentation==p) || sceneTheme!=Theme::current()) {presentation=p;markDirty();}
    if(sceneDirty)rebuild();
    if(p.gradientBackground && p.lighting==ViewPresentation::Lighting::Studio)background();
    if(p.xray && !dragging)sortFills(camera);
    drawing=(p.lighting==ViewPresentation::Lighting::Studio || !legacyProgram.isLinked()) && studioProgram.isLinked()?&studioProgram:&legacyProgram;
    begin();
    const auto &t=Theme::tokens(Theme::current());
    auto color=[](QColor c){return QVector3D(c.redF(),c.greenF(),c.blueF());};
    drawing->setUniformValue("projection",projection);drawing->setUniformValue("modelview",camera.modelView());
    drawing->setUniformValue("normals",camera.axisRotation()*camera.modelView());
    drawing->setUniformValue("frontTint",color(t.frontTint));drawing->setUniformValue("backTint",color(t.backTint));
    drawing->setUniformValue("pointSize",float(5*dpr));
    if(drawing==&studioProgram) {
        drawing->setUniformValue("skyColor",QVector3D(1,1,1));drawing->setUniformValue("groundColor",QVector3D(.45f,.45f,.5f));
        drawing->setUniformValue("keyDirection",QVector3D(-.4f,-.5f,.75f).normalized());
        drawing->setUniformValue("fillDirection",QVector3D(.5f,.3f,.6f).normalized());drawing->setUniformValue("clipping",0.f);
    }
    paintedClipping=clipping;
    drawing->setUniformValue("clipping",clipping?1.f:0.f);
    drawing->setUniformValue("clipPlane",QVector4D(clipPlane.normal[0],clipPlane.normal[1],clipPlane.normal[2],clipPlane.offset));
    float uniform=0;glGetUniformfv(drawing->programId(),drawing->uniformLocation("clipping"),&uniform);paintedClipping=uniform>0.5f;
    if(settings.backcull)glEnable(GL_CULL_FACE);else glDisable(GL_CULL_FACE);
    if(sceneBuffer.bind()) {
        const bool backgroundFill=RenderRules::rules(p.style,settings.hiddenSurface).fillsAsBackground;
        const bool transparent=p.xray && !backgroundFill;
        auto fills=[&] {
            drawing->setUniformValue("tint",p.orientationTint && !backgroundFill?1.f:0.f);
            glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(1.f,1.f);
            draw(0,facetFloats,GL_TRIANGLES);glDisable(GL_POLYGON_OFFSET_FILL);
            drawing->setUniformValue("tint",0.f);
        };
        if(!transparent)fills();
        glDisable(GL_CULL_FACE);
        // Without a lit surface below, the edges are the picture and stay visible.
        const auto style=RenderRules::rules(p.style,settings.hiddenSurface);
        fadeDenseEdges(camera,projection,dpr,style.fills && !transparent && !backgroundFill?0.f:.2f);
        draw(facetFloats,edgeFloats,GL_LINES);
        if(drawing==&studioProgram){drawing->setUniformValue("edgePixels",0.f);glDisable(GL_BLEND);}
        float range[2];glGetFloatv(GL_ALIASED_LINE_WIDTH_RANGE,range);glLineWidth(qBound(range[0],2.f,range[1]));
        draw(facetFloats+edgeFloats,classFloats,GL_LINES);glLineWidth(1.f);
        const int pointOffset=facetFloats+edgeFloats+classFloats;
        glEnable(0x8642);draw(pointOffset,pointFloats,GL_POINTS);glDisable(0x8642);
        draw(pointOffset+pointFloats,gridFloats,GL_LINES);
        if(transparent) {
            if(settings.backcull)glEnable(GL_CULL_FACE);
            glEnable(GL_BLEND);blendOver();glDepthMask(GL_FALSE);
            drawing->setUniformValue("opacity",.3f);fills();drawing->setUniformValue("opacity",1.f);
            glDepthMask(GL_TRUE);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);
        }
        if(highlightFloats>0) {
            glDisable(GL_DEPTH_TEST);glLineWidth(qBound(range[0],3.f,range[1]));
            draw(pointOffset+pointFloats+gridFloats,highlightFloats,GL_LINES);
            glLineWidth(1.f);glEnable(GL_DEPTH_TEST);
        }
        sceneBuffer.release();
    }
    // VP6 hover pre-highlight: the hovered element's published primitives in
    // the hover token, thinner than the selection and drawn over it.
    if(hoverDirty && hoverBuffer.isCreated() && hoverBuffer.bind()) {
        QVector<float> joined;joined.reserve(int(hoverPoints.size()/3*kStride));
        const auto c=Theme::tokens(Theme::current()).hover;
        for(int i=0;i+2<hoverPoints.size();i+=3)
            joined << float(hoverPoints[i]) << float(hoverPoints[i+1]) << float(hoverPoints[i+2])
                   << 0.f << 0.f << 1.f << float(c.redF()) << float(c.greenF()) << float(c.blueF()) << 0.f;
        hoverBuffer.allocate(joined.constData(),int(joined.size()*sizeof(float)));hoverBuffer.release();
        hoverFloats=int(joined.size());hoverDirty=false;
    }
    if(hoverFloats>0 && hoverBuffer.bind()) {
        float range[2];glGetFloatv(GL_ALIASED_LINE_WIDTH_RANGE,range);
        glDisable(GL_DEPTH_TEST);glLineWidth(qBound(range[0],2.f,range[1]));
        draw(0,hoverFloats,GL_LINES);
        glLineWidth(1.f);glEnable(GL_DEPTH_TEST);hoverBuffer.release();
    }
    glDisable(GL_CULL_FACE);end();drawing=&legacyProgram;
}
void SceneRenderer::paintReveal(const Reveal &r,const Camera &camera,const QMatrix4x4 &projection,double dpr)
{
    if(!revealProgram.isLinked())return;
    const auto color=[](const QColor &c){return QVector3D(c.redF(),c.greenF(),c.blueF());};
    drawing=&revealProgram;begin();
    drawing->setUniformValue("line",r.line);drawing->setUniformValue("soft",r.sweep?.34f:0.f);
    drawing->setUniformValue("wire",float(r.wire));drawing->setUniformValue("film",float(r.film));
    drawing->setUniformValue("topColor",color(r.top));drawing->setUniformValue("bottomColor",color(r.bottom));
    drawing->setUniformValue("outline",color(r.outline));drawing->setUniformValue("windowHeight",float(r.pixels.height()));
    glDisable(GL_CULL_FACE);glEnable(GL_BLEND);blendOver();glDepthMask(GL_FALSE);
    // 1. The background comes back over everything the front has not passed.
    const QMatrix4x4 identity;
    QVector<float> quad;
    for(auto p:{QPointF(-1,-1),QPointF(1,-1),QPointF(1,1),QPointF(-1,-1),QPointF(1,1),QPointF(-1,1)})
        quad<<float(p.x())<<float(p.y())<<0.f<<0.f<<0.f<<0.f<<0.f<<0.f<<0.f<<0.f;
    glDisable(GL_DEPTH_TEST);
    for(const char *name:{"projection","modelview","normals"})drawing->setUniformValue(name,identity);
    drawing->setUniformValue("part",0.f);
    if(backgroundBuffer.bind()) {
        backgroundBuffer.allocate(quad.constData(),int(quad.size()*sizeof(float)));
        draw(0,int(quad.size()),GL_TRIANGLES);backgroundBuffer.release();
    }
    glEnable(GL_DEPTH_TEST);
    if(r.sweep && sceneBuffer.bind()) {
        drawing->setUniformValue("projection",projection);drawing->setUniformValue("modelview",camera.modelView());
        drawing->setUniformValue("normals",camera.axisRotation()*camera.modelView());
        // 2. The glint, on the surface only (the scene's fills lie a step behind).
        glDepthFunc(GL_LEQUAL);
        glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE,GL_ZERO,GL_ONE);
        drawing->setUniformValue("part",2.f);draw(0,facetFloats,GL_TRIANGLES);
        // 3. The outline ahead of it, hidden where the finished surface hides it.
        blendOver();
        GLint view[4]={0,0,0,0};glGetIntegerv(GL_VIEWPORT,view);
        const double perEye=projection.row(1).toVector3D().length()*view[3]/2/qMax(.1,dpr);
        drawing->setUniformValue("edgePixels",float(perEye*std::sqrt(std::cbrt(std::abs(camera.modelView().determinant())))));
        drawing->setUniformValue("part",1.f);draw(facetFloats,edgeFloats+classFloats,GL_LINES);
        glDepthFunc(GL_LESS);sceneBuffer.release();
    }
    glDepthMask(GL_TRUE);glDisable(GL_BLEND);end();drawing=&legacyProgram;
}
// Keeps the framebuffer opaque. With one factor for colour and alpha, each
// translucent layer lowers the alpha, and the window behind shows through (FIX-183).
void SceneRenderer::blendOver()
{
    glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
}
void SceneRenderer::paintFixture(QOpenGLBuffer &buffer, const QMatrix4x4 &projection)
{
    drawing=legacyProgram.isLinked()?&legacyProgram:&studioProgram;
    if (!drawing->isLinked()) return;
    begin();
    if (buffer.bind()) {
        drawing->setUniformValue("projection", projection);
        const QMatrix4x4 identity;
        drawing->setUniformValue("modelview", identity);
        drawing->setUniformValue("normals", identity);
        draw(0, 12 * kStride, GL_TRIANGLES);
        buffer.release();
    }
    end();
}

void SceneRenderer::paintDesign(const Fluid::DesignScene &scene,const Camera &camera,const QMatrix4x4 &projection,const SectionPlane *sectionClip,bool offsetFill,double dpr)
{
    drawing=legacyProgram.isLinked()?&legacyProgram:&studioProgram;
    if(!drawing->isLinked()) return;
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
    lines(scene.lines,tokens.border);lines(scene.pinnedLines,tokens.accent);lines(scene.meshLines,tokens.mutedText);lines(scene.contactLines,tokens.edgeConstraint);lines(scene.windowLines,tokens.edgeConstraint);
    begin();drawing->setUniformValue("projection",projection);drawing->setUniformValue("modelview",camera.modelView());
    drawing->setUniformValue("normals",camera.axisRotation()*camera.modelView());glDisable(GL_CULL_FACE);
    if(sectionClip) {
        drawing->setUniformValue("clipping",1.f);
        drawing->setUniformValue("clipPlane",QVector4D(sectionClip->normal[0],sectionClip->normal[1],sectionClip->normal[2],sectionClip->offset));
    }
    if(designBuffer.bind()) {
        designBuffer.allocate(vertices.constData(),int(vertices.size()*sizeof(float)));
        // Thin sampled triangles can have enormous depth slopes near a
        // silhouette. Constraint overlays write no depth and need no bias;
        // applying the model's slope bias clips them into broken patches.
        if(offsetFill){glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(1,1);}
        else glDisable(GL_POLYGON_OFFSET_FILL);
        glEnable(GL_BLEND);blendOver();
        const bool arriving=drawing==&legacyProgram && designFront.film<1;
        const auto front=[&](float at) {
            if(!arriving)return;
            const auto &c=designFront.glint;
            drawing->setUniformValue("frontLine",designFront.line);drawing->setUniformValue("frontAt",at);
            drawing->setUniformValue("glint",QVector3D(c.redF(),c.greenF(),c.blueF()));
        };
        front(designFront.film);
        for(int i=0;i<ordered.size();) {
            int end=i+1;const float alpha=ordered[i]->rgba[3];while(end<ordered.size()&&ordered[end]->rgba[3]==alpha)++end;
            glDepthMask(alpha==1?GL_TRUE:GL_FALSE);drawing->setUniformValue("opacity",alpha);draw(i*30,(end-i)*30,GL_TRIANGLES);i=end;
        }
        glDepthMask(GL_TRUE);if(!arriving)glDisable(GL_BLEND);glDisable(GL_POLYGON_OFFSET_FILL);drawing->setUniformValue("opacity",1.f);
        front(designFront.wire);
        int offset=int(ordered.size())*30;
        for(auto list:{&scene.lines,&scene.pinnedLines,&scene.meshLines,&scene.contactLines,&scene.windowLines}) {
            glLineWidth(list==&scene.pinnedLines?3.f:list==&scene.windowLines?float(2*dpr):1.f);draw(offset,int(list->size())*20,GL_LINES);offset+=int(list->size())*20;
        }
        glLineWidth(1);glDisable(GL_BLEND);designBuffer.release();
    }
    end();
}

void SceneRenderer::paintGuides(const QVector<float> &vertices,unsigned mode,float opacity,const Camera &camera,const QMatrix4x4 &projection,const SectionPlane *clip)
{
    if(vertices.isEmpty())
        return;
    drawing=legacyProgram.isLinked()?&legacyProgram:&studioProgram;
    if(!drawing->isLinked())
        return;
    const bool translucent=opacity<1;
    begin();
    drawing->setUniformValue("projection",projection);
    drawing->setUniformValue("modelview",camera.modelView());
    drawing->setUniformValue("normals",QMatrix4x4());
    drawing->setUniformValue("opacity",opacity);
    if(clip){drawing->setUniformValue("clipping",1.f);drawing->setUniformValue("clipPlane",QVector4D(clip->normal[0],clip->normal[1],clip->normal[2],clip->offset));}
    glDisable(GL_CULL_FACE);
    if(translucent) {
        glEnable(GL_BLEND);
        blendOver();
        glDepthMask(GL_FALSE);
    }
    if(designBuffer.bind()) {
        designBuffer.allocate(vertices.constData(),int(vertices.size()*sizeof(float)));
        draw(0,int(vertices.size()),mode);
        designBuffer.release();
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    drawing->setUniformValue("opacity",1.f);
    end();
}

// VD-6 transparent presentation quad, never an engine primitive.
void SceneRenderer::paintSection(const SectionPlane &p,const double low[3],const double high[3],const Camera &camera,const QMatrix4x4 &projection)
{
    QVector3D n(p.normal[0],p.normal[1],p.normal[2]);if(n.lengthSquared()<1e-20)return;
    QVector3D centre((low[0]+high[0])/2,(low[1]+high[1])/2,(low[2]+high[2])/2);
    centre+=n*float((p.offset-QVector3D::dotProduct(n,centre))/n.lengthSquared());
    n.normalize();const auto u=QVector3D::crossProduct(n,std::fabs(n.z())<.9?QVector3D(0,0,1):QVector3D(0,1,0)).normalized();
    const auto v=QVector3D::crossProduct(n,u);double extent=0;
    for(int k=0;k<3;++k)extent+=std::pow(high[k]-low[k],2);
    const float radius=float(std::sqrt(extent)*.55);
    const QVector3D corners[]={centre-u*radius-v*radius,centre+u*radius-v*radius,centre+u*radius+v*radius,centre-u*radius+v*radius};
    QVector<float> vertices;
    for(int i:{0,1,2,0,2,3})vertices<<corners[i].x()<<corners[i].y()<<corners[i].z()<<0.f<<0.f<<0.f<<.2f<<.7f<<1.f<<0.f;
    drawing=legacyProgram.isLinked()?&legacyProgram:&studioProgram;begin();
    drawing->setUniformValue("projection",projection);drawing->setUniformValue("modelview",camera.modelView());drawing->setUniformValue("normals",QMatrix4x4());
    drawing->setUniformValue("opacity",.16f);glDisable(GL_CULL_FACE);glEnable(GL_BLEND);blendOver();glDepthMask(GL_FALSE);
    designBuffer.bind();designBuffer.allocate(vertices.constData(),int(vertices.size()*sizeof(float)));draw(0,vertices.size(),GL_TRIANGLES);designBuffer.release();
    glDepthMask(GL_TRUE);glDisable(GL_BLEND);end();
}
