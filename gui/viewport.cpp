#include "fluid/accelerationpanel.h"
#include "viewport.h"
#include "fluid/limitsearchpanel.h"
#include "appsettings.h"
#include <algorithm>
#include "constraintview.h"
#include "viewporthud.h"
#include "motion.h"
#include "enginesectionpanel.h"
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
#include <QAction>
#include <QApplication>
#include <QSettings>
#include <QJsonDocument>
#include "fluid/vecmath.h"
#include "fluid/originplanes.h"
#include "fluid/sketchsnap.h"
#include <QElapsedTimer>
#include <QMenu>
#include <QTimer>
#include <QToolTip>
#include <QScopeGuard>

namespace {
double designTurn(const Viewport &v,Fluid::Vec3 anchor,int axis,QPointF from,QPointF to)
{
    double p[]={anchor.x,anchor.y,anchor.z};QPointF centre;v.projectPoint(p,&centre);
    const auto a=from-centre,b=to-centre;
    if(std::hypot(a.x(),a.y())<1||std::hypot(b.x(),b.y())<1)return 0;
    double angle=std::atan2(b.y(),b.x())-std::atan2(a.y(),a.x());
    while(angle>M_PI)angle-=2*M_PI;
    while(angle<-M_PI)angle+=2*M_PI;
    const auto normal=(v.camera.axisRotation()*v.camera.modelView())*QVector4D(axis==0?1.f:0,axis==1?1.f:0,axis==2?1.f:0,0);
    return angle*180/M_PI*(normal.z()>=0?-1:1);
}
}


Viewport::Viewport(QWidget *parent) : QOpenGLWidget(parent), navigation(*this)
{
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName("Model viewport");
    // QA-023: 150 px lets Design with the Console dock fit 911x512 (1366x768 at 150%).
    setMinimumSize(240, 150);
    setMouseTracking(true);
    bool verifying=false;for(const auto &arg:QCoreApplication::arguments())if(arg.startsWith("--verify"))verifying=true;
    setProperty("verification",verifying);
    // D-275 Task 10: the remembered style, lighting and flags come from the
    // Shell's SettingsStore (viewport/default*), not from this widget.
    const QStringList names={"Front","Right","Top","Back","Left","Bottom","Isometric","Home","Perspective (display only)","Zoom to selection"};
    const QStringList keys={"1","3","7","Ctrl+1","Ctrl+3","Ctrl+7","0","H","P","Z"};
    const QStringList ids={"front","right","top","back","left","bottom","isometric","home","perspective","selection"};
    for(int i=0;i<keys.size();++i) {
        auto action=new QAction(names[i],this);action->setShortcut(QKeySequence(keys[i]));
        action->setObjectName("viewport."+ids[i]);
        action->setShortcutContext(Qt::WidgetShortcut);addAction(action);navigationActions<<action;
        connect(action,&QAction::triggered,this,[this,i] {
            const int codes[]={Qt::Key_1,Qt::Key_3,Qt::Key_7,Qt::Key_1,Qt::Key_3,Qt::Key_7,Qt::Key_0,Qt::Key_H,Qt::Key_P,Qt::Key_Z};
            QKeyEvent event(QEvent::KeyPress,codes[i],i>=3&&i<=5?Qt::ControlModifier:Qt::NoModifier);keyPressEvent(&event);
        });
    }
    hoverTip=new QTimer(this);hoverTip->setSingleShot(true);hoverTip->setInterval(400);
    connect(hoverTip,&QTimer::timeout,this,[this] {
        if(!hover.hit || !hoverActive())return;
        const auto text=hoverText(hover);
        setProperty("hoverTip",text);
        QToolTip::showText(mapToGlobal(hoverPixel),text,this);
    });
    for(bool left:{true,false}) {
        auto action=new QAction(left?"Roll left 90 degrees":"Roll right 90 degrees",this);
        action->setObjectName(left?"viewport.roll_left":"viewport.roll_right");addAction(action);
        connect(action,&QAction::triggered,this,[this,left]{activateCube({left?ViewCube::HitKind::RollLeft:ViewCube::HitKind::RollRight,{0,0,0}});});
    }
}

void Viewport::resizeEvent(QResizeEvent *event)
{
    QOpenGLWidget::resizeEvent(event);
    reframeAfterResize();
    updateSketchScale();
    if(hud)hud->reposition();
    if(sectionPanel && sectionPanel->isVisible())sectionPanel->reposition();
}

Viewport::~Viewport()
{
    if (context()) {
        makeCurrent();
        fixtureBuffer.destroy();
        sceneRenderer.destroy();
        doneCurrent();
    }
}

void Viewport::initializeGL()
{
    initializeOpenGLFunctions();
    grantedSamples = qMax(0, format().samples());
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
    if (!fixtureBuffer.create() || !fixtureBuffer.bind()) {
        failure = "Cannot create GPU vertex buffer";
        return;
    }
    fixtureBuffer.allocate(vertices, sizeof(vertices));
    fixtureBuffer.release();
    if (!sceneRenderer.initialize(&failure)) return;
    glEnable(GL_DEPTH_TEST);
}

void Viewport::setSnapshot(const Snapshot &next, quint64 generation)
{
    const bool newModel=generation!=modelGeneration;
    historical.clear();
    if(cameraMode==CameraMode::Local) {
        scene=next; modelGeneration=generation; sceneDirty=true;
        if(next.viewDimension>0) {
            Camera arrived;arrived.dimension=next.viewDimension;arrived.view=next.view;
            if(arrived.degenerate())arrived.setIdentity(next.viewDimension);
            // The Explore camera parked here is the viewer's; only an engine
            // view change or a new model replaces it.
            const bool moved=newModel||engineCamera.isEmpty()||published.isEmpty()||
                (arrived.differsFrom(published,0)&&arrived.differsFrom(committed,0));
            published=arrived;
            if(moved){committed=Camera();engineCamera=arrived;}
        }
        return;
    }
    if (newModel && next.valid && modelSource!=shownSource) beginDeparture();
    if (newModel) { cancelSection(); navigation.cancelAnimation(); previewing=false; committed=Camera(); loadedCamera=Camera(); }
    modelGeneration=generation;
    if(sectionPending && next.valid) {sectionPending=false;sectionClipping=sectionQueued;notifySection();}
    scene = next;
    sceneDirty = true;
    // VP6: a hover names primitives of the old snapshot; pick again in the new one.
    clearHover();
    if(underMouse()) hoverRequested=true;
    if (!scene.valid) {
        notice = "Snapshot rejected: " + scene.error;
        update();
        return;
    }
    // The engine published a camera with the snapshot. It replaces the drawn
    // camera only when the engine's own view moved, so neither a drag nor a
    // camera the viewer navigated to is yanked by an arriving frame.
    QString camerastate;
    if (scene.viewDimension > 0) {
        Camera arrived;
        arrived.dimension = scene.viewDimension;
        arrived.view = scene.view;
        // An empty model's collapsed view would shrink the view cube and the
        // triad to a point; frame it with the identity instead.
        if (arrived.degenerate()) {
            arrived.setIdentity(scene.viewDimension);
            camerastate = "\nThe model has no geometry; using the identity view";
        }
        adoptEngineCamera(arrived, newModel);
        if (loadedCamera.isEmpty()) loadedCamera=arrived;
    } else {
        camerastate = "\nThe engine published no view matrix; using a local camera";
        if (camera.isEmpty()) camera.setIdentity(qMax(2, int(scene.spaceDimension) + 1));
    }
    notice = camerastate;
    if (scene.facets.isEmpty() && scene.edges.isEmpty() && !emptyModelNote.isEmpty()) notice += "\n" + emptyModelNote;
    if (scene.truncated)
        notice += QString("\nIncomplete picture: the mesh is over the display limit, so only %L1 facets are drawn. "
                          "The engine still holds the whole surface.").arg(scene.facets.size());
    else if (scene.simplified) {
        const bool lines=scene.facets.isEmpty();
        const QString many=lines?"edges":"facets";
        notice += scene.regionExact
            ? QString("\nEvery %1 is drawn where you are looking. The rest is simplified.").arg(lines?"edge":"facet")
            : QString("\nSimplified picture: %L1 %3 stand for %L2. Zoom in to see the real %3.")
                .arg(lines?scene.edges.size():scene.facets.size())
                .arg(lines?scene.sourceEdges:scene.sourceFacets).arg(many);
    }
    if (scene.dropped) notice += QString(" (%1 primitive(s) dropped as non-finite)").arg(scene.dropped);
    notice = notice.trimmed();
    if (newModel) beginArrival();
    updateSketchScale();
    update();
    if (cameraChanged) cameraChanged();
    notifySection();
}

void Viewport::clearSnapshot(const QString &why)
{
    liveFrame=false;
    historical.clear();
    if(cameraMode==CameraMode::Local) {scene=Snapshot();engineCamera=Camera();notice=why;return;}
    beginDeparture();
    cancelSection();
    clearHover();
    navigation.cancelAnimation();
    loadedCamera=Camera();
    setProperty("navigationNote",QString());
    scene = Snapshot();
    sceneRenderer.setScene(scene, settings, presentation, highlight, highlightId);
    sceneDirty = true;
    previewing = false;
    notice = why;
    // The next engine camera is adopted whatever it is.
    published = committed = settled = Camera();
    if(cameraChanged)cameraChanged();
    update();
}

void Viewport::setDisplay(const DisplayState &next)
{
    // Only a rebuild-worthy change costs a rebuild; the id-packing fields
    // change nothing until a label is drawn, so they are folded in too.
    const bool same=settings.known==next.known && settings.facetColors==next.facetColors &&
        settings.shading==next.shading && settings.backcull==next.backcull &&
        settings.interpNormals==next.interpNormals && settings.hiddenSurface==next.hiddenSurface &&
        settings.edgesShown==next.edgesShown && settings.thicken==next.thicken &&
        settings.thickness==next.thickness && settings.labels==next.labels &&
        settings.idOffsetBits==next.idOffsetBits && settings.idValidBit==next.idValidBit &&
        settings.textsTruncated==next.textsTruncated && settings.texts.size()==next.texts.size();
    bool sameText=same;
    if(same) for(int i=0;i<settings.texts.size();++i) {
        const auto &a=settings.texts[i],&b=next.texts[i];
        if(a.id!=b.id || a.text!=b.text || a.x!=b.x || a.y!=b.y ||
           (a.size!=b.size && !(std::isnan(a.size) && std::isnan(b.size)))) { sameText=false; break; }
    }
    settings = next;
    if(sameText) return;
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

QStringList Viewport::labelTexts() const
{
    QStringList texts;
    for (const auto &entry : sceneRenderer.labels()) texts << entry.text;
    return texts;
}

void Viewport::setHighlight(int type, quint64 id)
{
    if (highlight == type && highlightId == id) return;
    highlight = type; highlightId = id;
    sceneDirty = true;
    update();
}

void Viewport::setSourceOverlay(const SceneRenderer::HighlightIds &ids,const QHash<quint64,QString> &vertices)
{
    if(sourceHighlights==ids && sourceVertexNumbers==vertices) return;
    sourceHighlights=ids;
    sourceVertexNumbers=vertices;
    sceneRenderer.setSourceOverlay(ids,vertices);
    update();
}

static bool lightLimitPreview(const Viewport &view)
{
    return view.cameraMode==CameraMode::Local && Theme::current()==Theme::Scheme::Light
        && !view.property("limitPreview").toMap().isEmpty();
}

static Viewport::DesignGuideColours activeGuideColours(const Viewport &view)
{
    if(!lightLimitPreview(view))
        return Viewport::designGuideColours();
    const auto &t=Theme::tokens(Theme::Scheme::Light);
    return {t.viewportTop,t.gridMinor,t.gridMajor,{t.axisX,t.axisY,t.axisZ},
            {t.axisZ,t.axisY,t.axisX},t.text};
}

// The drawing-test solid is for the routes that check the GPU. A person who
// waits for a model sees the empty view, never a shape that is not theirs.
static bool fixtureShown()
{
    return Motion::verificationLocked() && Motion::mode()==Motion::Mode::Off;
}

void Viewport::paintGL()
{
    stepArrival();
    if(lightLimitPreview(*this)) {
        const auto &background=Theme::tokens(Theme::Scheme::Light).viewportTop;
        glClearColor(background.redF(),background.greenF(),background.blueF(),1);
    }
    else glClearColor(designClear[0], designClear[1], designClear[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    const bool live = activeScene().valid && !camera.isEmpty();
    if(hoverRequested) {hoverRequested=false;updateHover();}
    if (failure.isEmpty()) {
        if (sceneDirty) {
            sceneRenderer.setScene(scene, settings, presentation, highlight, highlightId);
            sceneDirty = false;
        }
        if(cameraMode==CameraMode::Local && !exportPreview.triangles.isEmpty()) sceneRenderer.paintDesign(exportPreview,exportPreviewCamera(),projectionMatrix());
        else if(cameraMode==CameraMode::Local) {
            paintDesignGuideLines();
            const auto clip=Fluid::sectionPlane(designSection);
            paintArrival();
            sceneRenderer.paintDesign(designGeometry,camera,projectionMatrix(),designSection.on?&clip:nullptr,true,devicePixelRatioF());
            sceneRenderer.designFront={};
            if(designSection.on)sceneRenderer.paintSection(clip,designGeometry.low,designGeometry.high,camera,projectionMatrix());
            paintDesignPlanes();
        }
        else if (live && !exportPreview.triangles.isEmpty()) sceneRenderer.paintDesign(exportPreview,camera,projectionMatrix());
        else if (live) {
            sceneRenderer.setSectionPreview(sectionClipping,sectionCurrent);
            sceneRenderer.paint(camera, projectionMatrix(), presentation, navigation.isDragging() || navigation.animating(), devicePixelRatioF());
            paintConstraintView(*this,sceneRenderer,scene,camera,projectionMatrix(),sectionClipping?&sectionCurrent:nullptr);
            if(!ghostGeometry.triangles.isEmpty())sceneRenderer.paintDesign(ghostGeometry,camera,projectionMatrix());
            paintArrival();
            arrivalDrawn=true;
            if(sectionEnabled)sceneRenderer.paintSection(sectionCurrent,sectionLow,sectionHigh,camera,projectionMatrix());
        }
        else if(!drawsFixture || !fixtureShown()) {
            if(presentation.gradientBackground && presentation.lighting==ViewPresentation::Lighting::Studio)sceneRenderer.background();
        }
        else {
            QMatrix4x4 matrix;
            matrix.perspective(40, float(width()) / qMax(1, height()), .1f, 100);
            matrix.translate(0, 0, -6);
            matrix.rotate(pitch, 1, 0, 0);
            matrix.rotate(yaw, 0, 1, 0);
            sceneRenderer.paintFixture(fixtureBuffer, matrix);
        }
        if (glGetError() != GL_NO_ERROR) failure = "OpenGL drawing error";
        ++frames;
    }
    QPainter painter(this);
    painter.setOpacity(shown.notes);
    Fluid::paintField(this,painter);
    painter.setOpacity(1);
    if(cameraMode==CameraMode::Local&&exportPreview.triangles.isEmpty()){paintDesignOrigin(painter);painter.setOpacity(shown.notes);paintDesignSketches(painter);if(designOverlay)designOverlay(painter);painter.setOpacity(1);paintDesignGizmo(painter);paintSketch(painter);paintCommandHandles(painter);}
    else if(!exportPreview.triangles.isEmpty())paintExportPreviewChip(painter);
    else if(sectionEnabled)paintSection(painter);
    if(cameraMode==CameraMode::Local&&exportPreview.triangles.isEmpty()&&property("limitPreview").isValid())paintLimitPreview(*this,painter);
    if (cameraMode == CameraMode::Local && exportPreview.triangles.isEmpty() && !designAxisHighlights.isEmpty()) {
        painter.save();
        painter.setPen(QPen(Theme::tokens(Theme::current()).selection, 3));
        for (const auto &line : designAxisHighlights) {
            const double a[3] = {line[0], line[1], line[2]};
            const double b[3] = {line[3], line[4], line[5]};
            QPointF from;
            QPointF to;
            if (projectPoint(a, &from) && projectPoint(b, &to))
                painter.drawLine(from, to);
        }
        painter.restore();
    }
    setProperty("cubePainted",false);setProperty("triadPainted",false);setProperty("planarTriad",false);
    QVector<QPair<QColor,QString>> legendRows;
    if(live) {
        const auto parts=camera.decompose();const auto &tokens=Theme::tokens(Theme::current());
        // In 3-D the X/Y/Z triad rides on the view cube's origin corner; it
        // stands alone only when the cube is hidden or the model is planar.
        const bool cubeAxes=presentation.showCube && presentation.showTriad && activeScene().spaceDimension==3;
        if(presentation.showCube && !cubeApart && activeScene().spaceDimension>=3) {
            const auto layout=ViewCube::layout(rect());
            painter.save();
            if(activeScene().spaceDimension>3)painter.setOpacity(0.4);
            paintArrivingCube(painter,parts,layout,cubeAxes);
            painter.restore();setProperty("cubePainted",true);
            if(cubeAxes)setProperty("triadPainted",true);
        }
        painter.setOpacity(shown.notes);
        if(presentation.showTriad && activeScene().spaceDimension<=3 && !cubeAxes) {
            ViewCube::paintTriad(painter,parts.rotation,rect(),tokens,activeScene().spaceDimension==2);
            setProperty("triadPainted",true);setProperty("planarTriad",activeScene().spaceDimension==2);
        }
        navigation.paint(painter);
        const auto legend=[&](const QColor &color,const QString &name) { legendRows.append({color,name}); };
        if(presentation.edgeClasses)for(auto i=sceneRenderer.classCounts.cbegin();i!=sceneRenderer.classCounts.cend();++i)
            legend(RenderRules::edgeClassColor(i.key(),tokens),RenderRules::edgeClassName(i.key()));
        if(presentation.orientationTint) {legend(tokens.frontTint,"front orientation");legend(tokens.backTint,"back orientation");}
        if(presentation.perspective) {
            painter.setPen(tokens.text);painter.drawText(rect().adjusted(16,16,-16,-16),Qt::AlignBottom|Qt::AlignRight,"Perspective - display only");
        }
    }
    QString text;
    if (!failure.isEmpty())
        text = "Viewport unavailable — " + failure +
               "\nThe console and the engine are unaffected.";
    else if (cameraMode == CameraMode::Local)
        text.clear();
    else if (live)
        text = (notice + (liveFrame ? "\nLive frame — published while the command runs" : "") +
                (historical.isEmpty() ? QString() : "\nEarlier picture — " + historical)).trimmed();
    else if (drawsFixture && fixtureShown())
        text = "PROVISIONAL GPU FIXTURE — drag to rotate\n" + notice;
    else if (outgoing.isNull() && !arrivalHeld)
        text = notice;
    // Reserve the same padded area for source labels and the final overlay.
    const int margin = live && presentation.showCube ? 148 : 16;
    const QRect area = rect().adjusted(16,16,-margin,-16);
    const int flags = Qt::AlignTop | Qt::TextWordWrap;
    const QRect backing = text.isEmpty() || area.isEmpty() ? QRect() :
        painter.boundingRect(area,flags,text).intersected(area).adjusted(-6,-4,6,4);
    const QRect legendBox = paintLegend(painter,legendRows,backing);
    // Labels are drawn through exactly the matrices the scene was drawn with,
    // so a label sits on its own primitive; a point the camera does not show
    // gets no label rather than a clamped one.
    if (live && !sceneRenderer.labels().isEmpty()) {
        painter.setPen(QColor(255, 235, 140));
        QFont small = painter.font();
        QVector<QRectF> occupied{backing,legendBox};
        struct ProjectedLabel { QString text; QPointF point; double depth; };
        QVector<ProjectedLabel> sourceLabels;
        small.setPointSizeF(qMax(7.0, small.pointSizeF() - 1));
        painter.setFont(small);
        for (const auto &entry : sceneRenderer.labels()) {
            QPointF at;
            double depth=0;
            if(sectionClipping && !Section::kept(sectionCurrent,entry.point))continue;
            if (!projectPoint(entry.point, &at, &depth)) continue;
            if(entry.source) sourceLabels.append({entry.text,at,depth});
            else painter.drawText(at + QPointF(3, -3), entry.text);
        }
        // Prefer the nearer vertex when two source numbers compete for space.
        std::stable_sort(sourceLabels.begin(),sourceLabels.end(),
            [](const ProjectedLabel &a,const ProjectedLabel &b) { return a.depth<b.depth; });
        const int labelHeight=painter.fontMetrics().height()+2;
        for(const auto &entry:sourceLabels) {
            QRectF box(entry.point+QPointF(5,4),
                QSizeF(painter.fontMetrics().horizontalAdvance(entry.text)+8,labelHeight));
            if(!rect().contains(box.toAlignedRect())) box.moveBottom(entry.point.y()-4);
            if(!rect().contains(box.toAlignedRect()) ||
               std::any_of(occupied.cbegin(),occupied.cend(),[&](const QRectF &other) { return other.intersects(box); }))
                continue;
            occupied.append(box);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(24,29,38,220));
            painter.drawRoundedRect(box,3,3);
            painter.setPen(QColor(255,235,140));
            painter.drawText(box,Qt::AlignCenter,entry.text);
        }
        painter.setPen(Qt::white);
        painter.setFont(QFont());
    }
    painter.setPen(Qt::white);
    if (live) {
        QFont font("Helvetica");
        painter.setPen(Qt::black);
        for (const auto &entry : settings.texts) {
            if (!std::isfinite(entry.x) || !std::isfinite(entry.y)) continue;
            // 2.70 publishes the font height in window units and lowers each
            // further line by 1.3 heights (glutgraph.c); without it, use the
            // legacy 18-pixel bitmap font and line step.
            const bool sized=std::isfinite(entry.size) && entry.size>0;
            const int pixels=sized ? qRound(qBound(4.0,entry.size*height(),512.0)) : 18;
            font.setPixelSize(pixels); painter.setFont(font);
            const double step=sized ? 1.3*entry.size : 18.0/height();
            double y=entry.y;
            for (const auto &line : entry.text.split('\n')) {
                // Baseline in lower-left window units.
                if(entry.x>=0 && entry.x<=1 && y>=0 && y<=1)
                    painter.drawText(QPointF(entry.x*width(),(1-y)*height()),line);
                y-=step;
            }
        }
        painter.setFont(QFont()); painter.setPen(Qt::white);
    }
    if (!backing.isEmpty()) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(24,29,38,230));
        painter.drawRoundedRect(backing,4,4);
        painter.setPen(Qt::white);
        painter.drawText(area,flags,text);
    }
    painter.setOpacity(1);
    paintDeparture(painter);
}

void Viewport::hideEvent(QHideEvent *event)
{
    finishArrival();
    QOpenGLWidget::hideEvent(event);
}

// D-310: the colour legend is a card at the top left, under the source notice
// when there is one, so no viewport toolbar can cover its names.
QRect Viewport::paintLegend(QPainter &painter,const QVector<QPair<QColor,QString>> &rows,const QRect &notice)
{
    QRect box;
    if(!rows.isEmpty()) {
        const auto &tokens=Theme::tokens(Theme::current());
        // Design's own panels float over the view; its fit insets name them.
        const auto insets=cameraMode==CameraMode::Local?property("designFitInsets").toRect():QRect();
        const QFontMetrics metrics=painter.fontMetrics();
        constexpr int pad=10,swatch=16,gap=8;
        const int line=metrics.height()+4;
        int wide=0;
        for(const auto &row:rows) wide=qMax(wide,metrics.horizontalAdvance(row.second));
        box=QRect(notice.isEmpty()?16+qMax(0,insets.x()):notice.left(),
                  notice.isEmpty()?16+qMax(0,insets.y()):notice.bottom()+9,
                  2*pad+swatch+gap+wide,2*pad-6+line*int(rows.size()));
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing);
        QColor fill=tokens.panel;
        fill.setAlpha(235);
        painter.setPen(QPen(tokens.border,1));
        painter.setBrush(fill);
        painter.drawRoundedRect(QRectF(box).adjusted(0.5,0.5,-0.5,-0.5),6,6);
        int y=box.top()+pad-3;
        for(const auto &row:rows) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(row.first);
            painter.drawRoundedRect(QRectF(box.left()+pad,y+line/2.0-4,swatch,8),2,2);
            painter.setPen(tokens.text);
            painter.drawText(QRect(box.left()+pad+swatch+gap,y,wide+2,line),Qt::AlignLeft|Qt::AlignVCenter,row.second);
            y+=line;
        }
        painter.restore();
    }
    if(property("legendRect").toRect()!=box) setProperty("legendRect",box);
    return box;
}

bool Viewport::fit()
{
    if (cameraMode == CameraMode::Local) {
        const auto encoded=property("designFitInsets").toRect();
        return fit(QMargins(encoded.x(),encoded.y(),encoded.width(),encoded.height()));
    }
    double low[3], high[3];
    if (!activeScene().valid || camera.isEmpty() || !activeScene().bounds(low, high)) return false;
    camera.fit(low, high);
    previewing = true;
    updateSketchScale();
    update();
    if (cameraChanged) cameraChanged();
    return commitCamera();
}

bool Viewport::fit(const QMargins &insets)
{
    if (cameraMode != CameraMode::Local) return false;
    const QRect available = rect().marginsRemoved(insets);
    if (available.width() <= 0 || available.height() <= 0) return false;
    double low[3], high[3];
    if (!activeScene().valid || camera.isEmpty() || !activeScene().bounds(low, high)) return false;
    // Critique F4: Camera::fit is grapher.c's resize and resets the view to the
    // identity (face-on, the ground grid edge-on). Design keeps its own
    // orientation (isometric at first) and refits only scale and centre.
    const CameraParts before = camera.dimension == 4 ? camera.decompose() : CameraParts();
    camera.fit(low, high);
    if (camera.dimension == 4 && before.similarity) {
        CameraParts parts = camera.decompose();
        double mid[3];
        for (int i = 0; i < 3; ++i) mid[i] = (low[i] + high[i]) / 2;
        // Scale by the box as seen in this orientation (an isometric cube is
        // wider than its side), so the whole model fits with a margin.
        double extent = 0;
        for (int corner = 0; corner < 8; ++corner)
            for (int i = 0; i < 2; ++i) {
                double r = 0;
                for (int j = 0; j < 3; ++j)
                    r += before.rotation[i][j] * (((corner >> j) & 1 ? high[j] : low[j]) - mid[j]);
                extent = qMax(extent, std::abs(r));
            }
        if (extent > 0) parts.scale = 0.85 / extent;
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) parts.rotation[i][j] = before.rotation[i][j];
            double r = 0;
            for (int j = 0; j < 3; ++j) r += before.rotation[i][j] * mid[j];
            parts.translation[i] = -parts.scale * r;
        }
        camera.compose(parts);
    }
    if (!insets.isNull()) {
        camera.zoom(qMin(double(available.width()) / qMax(1, width()),
                         double(available.height()) / qMax(1, height())));
        double target[3], centre[3], shift[3];
        camera.viewPointAtPixel(available.x() + available.width() / 2.0,
                               available.y() + available.height() / 2.0, width(), height(), target);
        camera.viewPointAtPixel(width() / 2.0, height() / 2.0, width(), height(), centre);
        for (int i = 0; i < 3; ++i)
            shift[i] = target[i] - centre[i];
        camera.apply(Camera::translationMatrix(camera.dimension, shift));
    }
    previewing = true;
    updateSketchScale();
    update();
    if (cameraChanged) cameraChanged();
    commitCamera();
    return true;
}

bool Viewport::commitCamera()
{
    updateSketchScale();
    // MD-7: every navigation path ends here; Design must never submit a command.
    if(cameraMode==CameraMode::Local) {previewing=false;return false;}
    if (camera.isEmpty()) return false;
    // Navigation never reaches the engine: moving the camera changes no
    // engine state and writes nothing to the console or History. The engine
    // is given this camera only in front of a command that reads its view
    // (cameraSync).
    const bool changed = camera.differsFrom(settled.isEmpty() ? published : settled, 0);
    settled = camera;
    deferredEngineView=false;
    previewing = false;
    if (changed) ++commits;
    if(cameraChanged)cameraChanged();
    return changed;
}

bool Viewport::adoptEngineCamera(const Camera &arrived, bool force)
{
    // The engine's view moved on its own (a typed view command, show_trans, a
    // loaded view) when the arrival is neither what it last published nor the
    // camera this client synced into it.
    const bool moved = force || published.isEmpty() ||
        (arrived.differsFrom(published, 0) && arrived.differsFrom(committed, 0));
    published = arrived;
    if (!moved && !deferredEngineView) return false;
    committed = Camera();
    // A cancelled preview must still adopt the publication on release.
    // An explicit local commit supersedes it instead.
    deferredEngineView=previewing;
    if (previewing) return false;
    const bool changed = camera.differsFrom(arrived, 0);
    camera = arrived;
    settled = arrived;
    return changed;
}

QString Viewport::cameraSync() const
{
    if (cameraMode != CameraMode::Engine || camera.isEmpty()) return QString();
    const Camera &held = committed.isEmpty() ? published : committed;
    if (held.dimension != camera.dimension || !camera.differsFrom(held, 0)) return QString();
    return camera.commands();
}

void Viewport::setCameraMode(CameraMode mode)
{
    if(mode==cameraMode) return;
    finishArrival();
    if(designDragAxis>=0){const int axis=designDragAxis;designDragAxis=-1;if(designDragged)designDragged(axis,0,0,true);}
    cancelSection();
    navigation.cancelAnimation();
    if(mode==CameraMode::Local) {
        engineCamera=camera;camera=localCamera;if(camera.isEmpty())camera.setIdentity(4);
        enginePresentation=presentation;
        if(localCamera.isEmpty()) {
            localPresentation=presentation;
            localPresentation.home.reset();
            localPresentation.views.clear();
            // Task 23a: the Design ground grid is on by default, and the first
            // Design camera is isometric so the grid on z = 0 is not edge-on.
            localPresentation.grid=true;
            const double origin[3]={0,0,0};
            const double isometric[3]={1,1,1};
            camera.compose(Navigation::standardTarget(camera,origin,isometric,nullptr));
        }
        presentation=localPresentation;
        loadedCamera=camera;
    } else {localCamera=camera;localPresentation=presentation;presentation=enginePresentation;camera=engineCamera;loadedCamera=published;}
    cameraMode=mode;previewing=false;deferredEngineView=false;
    // Section planes are refused in the Design view, so the control follows the mode.
    notifySection();
    navigationActions[8]->setChecked(presentation.perspective);
    sceneDirty=true;
    updateSketchScale();
    update();
    // D-275 Task 10: the swapped presentation reaches the settings store.
    if(presentationChanged)presentationChanged();
    if(cameraChanged)cameraChanged();
    if(mode==CameraMode::Local && designArrives) presentDesign();
}

void Viewport::setDesignScene(const Fluid::DesignScene &geometry)
{
    designGeometry=geometry;
    if(designSceneChanged)designSceneChanged();
    localNavigation=Snapshot();localNavigation.valid=true;localNavigation.spaceDimension=3;
    if (designTriangleCountChanged)
        designTriangleCountChanged(geometry.triangles.size());
    for(const auto &t:geometry.triangles){Snapshot::Facet f{};for(int i=0;i<3;++i)for(int k=0;k<3;++k)f.point[i][k]=t.p[i][k];localNavigation.facets<<f;}
    for(const auto &edge:geometry.pickEdges){const auto &l=edge.p;Snapshot::Edge e{};for(int i=0;i<2;++i)for(int k=0;k<3;++k)e.point[i][k]=l[i*3+k];localNavigation.edges<<e;}
    update();
}

void Viewport::orbit(double horizontalPixels, double verticalPixels)
{
    if (camera.isEmpty()) return;
    const double degrees = 3.14159265358979323846 / 180 * degreesPerPixel;
    camera.spin(horizontalPixels * degrees);
    camera.tip(-verticalPixels * degrees);
    previewing = true;
    updateSketchScale();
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
    updateSketchScale();
    update();
    if (cameraChanged) cameraChanged();
}

void Viewport::zoomBy(double factor)
{
    if (camera.isEmpty() || factor <= 0) return;
    camera.zoom(factor);
    previewing = true;
    updateSketchScale();
    update();
    if (cameraChanged) cameraChanged();
}

bool Viewport::projectPoint(const double point[3], QPointF *pixel, double *depth) const
{
    if (camera.isEmpty()) return false;
    const QMatrix4x4 clip = projectionMatrix() * camera.modelView();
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
    if (!activeScene().valid || camera.isEmpty()) return best;
    // VP6: hover runs this on every painted frame, so the matrices are formed
    // once per call. Every point goes through exactly projectPoint's float
    // arithmetic, so the answers are the ones a per-point projection gives.
    const QMatrix4x4 clip = projectionMatrix() * camera.modelView();
    const QMatrix4x4 unclip = clip.inverted();
    const double pixelWidth = qMax(1, width()), pixelHeight = qMax(1, height());
    // A point behind the near plane is not pickable.
    auto project = [&](const double *p, double out[3]) {
        const QVector4D v = clip * QVector4D(float(p[0]), float(p[1]), float(p[2]), 1.f);
        if (v.w() == 0.f) { out[0] = out[1] = out[2] = 0; return false; }
        const double z = v.z() / v.w();
        out[0] = (v.x() / v.w() + 1) * 0.5 * pixelWidth;
        out[1] = (1 - v.y() / v.w()) * 0.5 * pixelHeight;
        out[2] = z;
        return z >= -1.0 && z <= 1.0;
    };
    const double x = pixel.x(), y = pixel.y();
    double candidate[3]={0,0,0};
    auto unproject = [&](double px,double py,double depth) {
        QVector4D q=unclip*QVector4D(2*px/width()-1,1-2*py/height(),depth,1);
        for(int k=0;k<3;++k)candidate[k]=q[k]/q.w();
    };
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
        for(int k=0;k<3;++k)best.point[k]=candidate[k];
    };
    auto segment = [&](const double a[3], const double b[3], double *depth) {
        const double dx = b[0] - a[0], dy = b[1] - a[1];
        const double len2 = dx * dx + dy * dy;
        double t = len2 > 0 ? ((x - a[0]) * dx + (y - a[1]) * dy) / len2 : 0;
        t = qBound(0.0, t, 1.0);
        const double px = a[0] + t * dx - x, py = a[1] + t * dy - y;
        *depth = a[2] + t * (b[2] - a[2]);
        unproject(px+x,py+y,*depth);
        return std::sqrt(px * px + py * py);
    };
    for (const auto &e : activeScene().edges) {
        double p[2][3];
        if (!project(e.point[0], p[0]) || !project(e.point[1], p[1])) continue;
        for (int i = 0; i < 2; ++i) {
            const double d = std::hypot(p[i][0] - x, p[i][1] - y);
            for(int k=0;k<3;++k)candidate[k]=e.point[i][k];
            if (e.vertexId[i]) consider(ElementKey::Vertex, e.vertexId[i],
                                        e.transformIndex, d, p[i][2]);
        }
        double depth = 0;
        const double d = segment(p[0], p[1], &depth);
        if (e.edgeId) consider(ElementKey::Edge, e.edgeId, e.transformIndex, d, depth);
    }
    for (const auto &f : activeScene().facets) {
        double p[3][3];
        bool visible = true;
        for (int i = 0; i < 3 && visible; ++i) visible = project(f.point[i], p[i]);
        if (!visible) continue;
        for (int i = 0; i < 3; ++i) {
            const double d = std::hypot(p[i][0] - x, p[i][1] - y);
            for(int k=0;k<3;++k)candidate[k]=f.point[i][k];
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
        unproject(x,y,depth);
        consider(ElementKey::Facet, f.facetId, f.transformIndex, 0, depth);
    }
    return best;
}

bool Viewport::hoverActive() const
{
    return activeScene().valid && !camera.isEmpty() && cameraMode==CameraMode::Engine &&
           !sketchController && !navigation.isDragging() && !sectionDragging &&
           designDragAxis<0 && QGuiApplication::mouseButtons()==Qt::NoButton;
}

void Viewport::clearHover()
{
    hoverRequested=false;if(hoverTip)hoverTip->stop();
    if(!hover.hit)return;
    hover=Pick();sceneRenderer.setHover({});setProperty("hoverTip",QString());
    QToolTip::hideText();update();
}

// Once per painted frame: the same pickAt a click runs, at the last pointer
// position. The hovered element's primitives are found only when it changes.
void Viewport::updateHover()
{
    if(!hoverActive()) {clearHover();return;}
    QElapsedTimer clock;clock.start();
    auto p=pickAt(hoverPixel);
    hoverMilliseconds << clock.nsecsElapsed()/1e6;
    if(hoverMilliseconds.size()>4096)hoverMilliseconds.remove(0,2048);
    if(!p.hit || p.synthetic) {clearHover();updatePointer(hoverPixel);return;}
    const bool same=hover.hit && hover.type==p.type && hover.id==p.id;
    hover=p;
    if(same)return;
    updatePointer(hoverPixel);
    setProperty("hoverTip",QString());QToolTip::hideText();
    sceneRenderer.setHover(elementSegments(p.type,p.id));
}

// Segment end points of every published primitive of one element, every copy
// included, exactly as the selection highlight finds them.
QVector<double> Viewport::elementSegments(int type,quint64 id) const
{
    QVector<double> out;
    auto add=[&](const double *a,const double *b){for(int k=0;k<3;++k)out<<a[k];for(int k=0;k<3;++k)out<<b[k];};
    const auto &shown=activeScene();
    if(type==ElementKey::Vertex) {
        double low[3],high[3],span=1;
        if(shown.bounds(low,high)){span=0;for(int k=0;k<3;++k)span=qMax(span,high[k]-low[k]);if(span<=0)span=1;}
        const double arm=span*0.015;
        auto cross=[&](const double *p){for(int axis=0;axis<3;++axis){double a[3],b[3];for(int k=0;k<3;++k)a[k]=b[k]=p[k];a[axis]-=arm;b[axis]+=arm;add(a,b);}};
        for(const auto &e:shown.edges)for(int i=0;i<2;++i)if(e.vertexId[i]==id)cross(e.point[i]);
        for(const auto &f:shown.facets)for(int i=0;i<3;++i)if(f.vertexId[i]==id)cross(f.point[i]);
    } else if(type==ElementKey::Edge) {
        for(const auto &e:shown.edges)if(e.edgeId==id)add(e.point[0],e.point[1]);
        for(const auto &f:shown.facets)for(int i=0;i<3;++i)if(f.edgeId[i]==id)add(f.point[i],f.point[(i+1)%3]);
    } else if(type==ElementKey::Facet) {
        for(const auto &f:shown.facets)if(f.facetId==id)for(int i=0;i<3;++i)add(f.point[i],f.point[(i+1)%3]);
    }
    return out;
}

QString Viewport::hoverText(const Pick &p) const
{
    if(!p.hit)return {};
    const auto index=sceneRenderer.elementIndexText(p.id);
    QStringList parts{elementTypeWord(p.type)+" "+(index.isEmpty()?"id "+QString::number(p.id):index)};
    if(p.type==ElementKey::Edge) {
        qint32 edgeType=-1;
        for(const auto &e:activeScene().edges)if(e.edgeId==p.id){edgeType=e.type;break;}
        if(edgeType<0)for(const auto &f:activeScene().facets){for(int i=0;i<3;++i)if(f.edgeId[i]==p.id){edgeType=f.edgeType[i];break;}if(edgeType>=0)break;}
        if(edgeType>=0)parts << RenderRules::edgeClassName(RenderRules::edgeClass(edgeType)).toLower();
    }
    if(p.transformIndex>=0)parts << "copy "+QString::number(p.transformIndex);
    return parts.join(" - ");
}

void Viewport::requestContextMenu(const QPoint &pixel,const QPoint &global)
{
    clearHover();
    if(contextRequested) {contextRequested(pixel,global);return;}
    QMenu menu(this);menu.addAction("Zoom to selection",this,[this]{zoomToSelection();});
    menu.addAction("Home",this,[this]{homeView();});menu.exec(global);
}

void Viewport::leaveEvent(QEvent *event)
{
    clearHover();
    QOpenGLWidget::leaveEvent(event);
}

// Pointer feedback: a closed hand while a handle or the camera is held, an
// open hand over a draggable handle, a pointing hand over anything a click
// acts on (view cube, origin plane, hovered element), a cross while sketching.
// A press that has not yet travelled keeps the shape it had.
void Viewport::updatePointer(const QPointF &at)
{
    using G=Navigation::Gesture;
    Qt::CursorShape shape=Qt::ArrowCursor;
    const G gesture=navigation.dragGesture();
    if(commandHandleDragging || sectionDragging || designDragAxis>=0 || gesture==G::Orbit)shape=Qt::ClosedHandCursor;
    else if(gesture==G::Pan)shape=Qt::SizeAllCursor;
    else if(gesture==G::Zoom)shape=Qt::SizeVerCursor;
    else if(gesture==G::BoxZoom || (sketchController && !designCovered()))shape=Qt::CrossCursor;
    else if(QGuiApplication::mouseButtons()!=Qt::NoButton)return;
    else if(cameraMode==CameraMode::Local && !designPlanePick && commandHandleAt(at)>=0)shape=Qt::OpenHandCursor;
    else if(sectionEnabled && (QLineF(at,sectionHandlePixel()).length()<=12 || sectionArcHit(at)))shape=Qt::OpenHandCursor;
    else if(designGizmoAxisAt(at)>=0)shape=Qt::OpenHandCursor;
    else if(cubeHit(at).kind!=ViewCube::HitKind::None)shape=Qt::PointingHandCursor;
    else if(designPlanePick && designPlaneHover>=0)shape=Qt::PointingHandCursor;
    else if(hover.hit && hoverActive())shape=Qt::PointingHandCursor;
    if(cursor().shape()!=shape)setCursor(shape);
    setProperty("pointerShape",int(shape));
}

// The translate arrow or rotate ring of the design gizmo within 8 px, else -1.
int Viewport::designGizmoAxisAt(const QPointF &pixel) const
{
    if(cameraMode!=CameraMode::Local || designCovered() || designPlanePick || !commandHandles.isEmpty() || !designGizmoEnabled || designSelected.isEmpty())return -1;
    double p[3]={designAnchor.x,designAnchor.y,designAnchor.z};QPointF centre;projectPoint(p,&centre);
    double closest=8;int axis=-1;
    for(int k=0;k<3;++k) {
        const auto end=designAxisPixel(k),delta=end-centre;const double length=QPointF::dotProduct(delta,delta);
        if(length>=100) {
            const double t=QPointF::dotProduct(pixel-centre,delta)/length;
            const double distance=std::hypot((pixel-centre-delta*qBound(0.0,t,1.0)).x(),(pixel-centre-delta*qBound(0.0,t,1.0)).y());
            if(t>0.2&&t<1.1&&distance<closest){closest=distance;axis=k;}
        }
        if(designRotate) {
            double extent=0;for(int i=0;i<3;++i)extent=qMax(extent,designGeometry.high[i]-designGeometry.low[i]);
            const double radius=qMax(extent*0.2,0.0002);QPointF previous;
            for(int i=0;i<=64;++i) {
                double q[3]={p[0],p[1],p[2]};q[(k+1)%3]+=radius*std::cos(i*2*M_PI/64);q[(k+2)%3]+=radius*std::sin(i*2*M_PI/64);
                QPointF current;projectPoint(q,&current);
                if(i>0){const auto segment=current-previous;const double len=QPointF::dotProduct(segment,segment);
                    if(len>1e-10){auto offset=pixel-previous;offset-=segment*qBound(0.0,QPointF::dotProduct(offset,segment)/len,1.0);
                        const double distance=std::hypot(offset.x(),offset.y());if(distance<closest){closest=distance;axis=k;}}}
                previous=current;
            }
        }
    }
    return axis;
}

void Viewport::mousePressEvent(QMouseEvent *event)
{
    const auto pointer=qScopeGuard([this,event]{updatePointer(event->position());});
    const bool covered = coveredPress = designCovered();
    if (cameraMode == CameraMode::Local && !sketchController && !designPlanePick &&
        event->button() == Qt::LeftButton && event->modifiers() == Qt::NoModifier &&
        pressCommandHandle(event->position()))
        return;
    updateSketchScale();
    clearHover();
    setFocus();
    pressed=last=event->position().toPoint();
    dragged=false;
    const bool sketchOrbit=sketchController && event->button()==Qt::LeftButton && event->modifiers()==Qt::AltModifier;
    setProperty("sketchOrbit", sketchOrbit);
    if (sketchController && !covered && event->button() == Qt::LeftButton && !sketchOrbit) {
        setProperty("sketchDragDeferred", false);
        setProperty("sketchMoveMilliseconds", 0.0);
        const QPointF p = sketchCoordinate(event->position());
        if (std::isfinite(p.x()) && std::isfinite(p.y())) {
            sketchController->press(p, event->modifiers());
            if (sketchChanged)
                sketchChanged();
        }
        update();
        return;
    }
    if(sectionEnabled && event->button()==Qt::LeftButton && (event->modifiers()&~Qt::ShiftModifier)==Qt::NoModifier) {
        const bool linear=QLineF(event->position(),sectionHandlePixel()).length()<=12;
        const int arc=linear?0:sectionArcHit(event->position());
        if(linear || arc) {
            const QString reason=sectionRefusal?sectionRefusal():"Section plane requires READY_MAIN";
            if(!reason.isEmpty()){if(navigationStatus)navigationStatus(reason);return;}
            sectionDragStart=sectionCurrent;sectionDragFrom=event->position();sectionReadout.clear();
            if(linear){sectionDragging=true;sectionDragOffset=sectionCurrent.offset;}
            else {
                // Rotation axis and the arc's screen tangent at the grab point are fixed for the whole drag.
                double u[3],v[3];Section::basis(sectionCurrent,u,v);sectionAnchor(sectionRotatePivot);
                for(int k=0;k<3;++k)sectionRotateAxis[k]=arc==1?u[k]:-v[k];
                const auto samples=sectionArcPixels(arc,-35,35);int best=0;
                for(int i=1;i<samples.size();++i)if(QLineF(samples[i],event->position()).length()<QLineF(samples[best],event->position()).length())best=i;
                const double t=(-35+70.*best/(samples.size()-1))*3.14159265358979323846/180,e=0.02;
                const auto ahead=sectionArcPixels(arc,(t+e)*180/3.14159265358979323846,(t+e)*180/3.14159265358979323846);
                const auto behind=sectionArcPixels(arc,(t-e)*180/3.14159265358979323846,(t-e)*180/3.14159265358979323846);
                sectionRotateTangent=ahead.isEmpty()||behind.isEmpty()?QPointF():(ahead[0]-behind[0])/(2*e);
                sectionRotating=arc;sectionDragging=true;
            }
            sectionClipping=true;notifySection();
            update();return;
        }
    }
    if(cameraMode==CameraMode::Local && event->button()==Qt::LeftButton && event->modifiers()==Qt::NoModifier) {
        const int axis=designGizmoAxisAt(event->position());
        if(axis>=0) {
            navigation.cancelAnimation();
            if(designDragStarted&&!designDragStarted(axis))return;
            setProperty("designGizmoAxis",axis);
            designDragAxis=axis;designDragAnchor=designAnchor;designDragFrom=event->position();return;
        }
    }
    if(activeScene().valid) navigation.press(event);
}
// D-179 gives solid faces priority over origin guides. The datafile overlay
// has pickable triangles but cannot support a Design sketch.
static bool sketchFaceTakesPriority(const Fluid::DesignPick &pick)
{
    return pick.hit && pick.feature!="datafile";
}

void Viewport::mouseMoveEvent(QMouseEvent *event)
{
    const auto pointer=qScopeGuard([this,event]{updatePointer(event->position());});
    if (commandHandleDragging) {
        moveCommandHandle(event->position());
        return;
    }
    const bool covered = event->buttons() ? coveredPress : designCovered();
    Fluid::DesignPick hoveredFace;
    if (!covered && (designHoverPicked || designPlanePick) && !sketchController &&
        cameraMode == CameraMode::Local && event->buttons() == Qt::NoButton) {
        hoveredFace=Fluid::pickDesign(designGeometry,projectionMatrix()*camera.modelView(),size(),event->position(),true);
        if(designHoverPicked) {
            setProperty("designHoverPixel", QString("%1,%2").arg(event->position().x()).arg(event->position().y()));
            designHoverPicked(hoveredFace);
        }
    }
    updateSketchScale();
    if (sketchController && !covered && !(event->buttons() & ~Qt::LeftButton) && !property("sketchOrbit").toBool()) {
        if (event->buttons().testFlag(Qt::LeftButton) && property("sketchDragDeferred").toBool()) {
            setProperty("sketchMoveMilliseconds", 0.0);
            return;
        }
        const QPointF p = sketchCoordinate(event->position());
        if (std::isfinite(p.x()) && std::isfinite(p.y())) {
            QElapsedTimer clock;
            clock.start();
            sketchController->move(p, event->modifiers());
            const double milliseconds = clock.nsecsElapsed() / 1e6;
            setProperty("sketchMoveMilliseconds", milliseconds);
            if (event->buttons().testFlag(Qt::LeftButton) && milliseconds > 8)
                setProperty("sketchDragDeferred", true);
            if (sketchChanged)
                sketchChanged();
        }
        update();
        return;
    }
    if(sectionDragging && sectionRotating) {
        const QPointF d=event->position()-sectionDragFrom;const auto &T=sectionRotateTangent;
        const double t2=T.x()*T.x()+T.y()*T.y();
        double degrees=t2>1e-9?(d.x()*T.x()+d.y()*T.y())/t2*180/3.14159265358979323846:0;
        if(event->modifiers()&Qt::ShiftModifier)degrees=std::round(degrees/15)*15;
        sectionCurrent=Section::rotatedAboutVector(sectionDragStart,sectionRotateAxis,degrees,sectionRotatePivot);
        double az=0,el=0;Section::anglesOf(sectionCurrent,&az,&el);
        sectionReadout=QString::fromUtf8("%1%2\xC2\xB0  (az %3\xC2\xB0, el %4\xC2\xB0)").arg(degrees>=0?"+":"").arg(degrees,0,'f',1).arg(az,0,'f',1).arg(el,0,'f',1);
        sectionReadoutAt=event->position();
        if(sectionPanel)sectionPanel->refresh();
        update();return;
    }
    if(sectionDragging) {
        double anchor[3];sectionAnchor(anchor);
        const auto &n=sectionCurrent.normal;
        const double length=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
        // Keep the initial anchor fixed: perspective drag distance is measured
        // from the press, not from the plane moved by the previous event.
        if(length>0)for(int k=0;k<3;++k)anchor[k]+=n[k]*(sectionDragOffset-sectionCurrent.offset)/(length*length);
        const double distance=Fluid::axisDragDistance(projectionMatrix()*camera.modelView(),size(),{anchor[0],anchor[1],anchor[2]},{n[0],n[1],n[2]},sectionDragFrom,event->position());
        sectionCurrent.offset=sectionDragOffset+distance*length;
        sectionReadout=QString("%1%2").arg(distance*length>=0?"+":"").arg(distance,0,'g',4);sectionReadoutAt=event->position();
        if(sectionPanel)sectionPanel->refresh();
        update();return;
    }
    if(designDragAxis>=0) {
        Fluid::Vec3 axis{designDragAxis==0?1.0:0,designDragAxis==1?1.0:0,designDragAxis==2?1.0:0};
        const double distance=Fluid::axisDragDistance(projectionMatrix()*camera.modelView(),size(),designDragAnchor,axis,designDragFrom,event->position());
        if(designDragged)designDragged(designDragAxis,distance,designTurn(*this,designDragAnchor,designDragAxis,designDragFrom,event->position()),false);
        return;
    }
    const QPoint now=event->position().toPoint();
    if(designPlanePick && cameraMode==CameraMode::Local && !event->buttons()) {
        const int plane=covered || designFacePickOnly || sketchFaceTakesPriority(hoveredFace)?-1:designPlaneAt(event->position());
        if(plane!=designPlaneHover) {
            designPlaneHover=plane;
            update();
        }
    }
    if(!event->buttons()) {
        if(hoverActive()) {hoverPixel=now;hoverRequested=true;hoverTip->start();}
        else clearHover();
        setProperty("cubeHoverPixel",now);
        const auto l=ViewCube::layout(rect());
        setToolTip(activeScene().spaceDimension>3 && l.cube.contains(now)?
            "The engine projects this model; orientation views are unavailable":QString());
        update();
    }
    if((now-pressed).manhattanLength()>3 && event->buttons()) dragged=true;
    if(activeScene().valid) {
        navigation.move(event);
        updateSketchScale();
        return;
    }
    if(event->buttons()&Qt::LeftButton) {QPoint delta=now-last;yaw+=delta.x();pitch+=delta.y();update();}
    last=now;
}
void Viewport::mouseReleaseEvent(QMouseEvent *event)
{
    const auto pointer=qScopeGuard([this,event]{updatePointer(event->position());});
    if (commandHandleDragging && event->button() == Qt::LeftButton) {
        moveCommandHandle(event->position());
        commandHandleDragging = false;
        return;
    }
    updateSketchScale();
    if (sketchController && event->button() == Qt::LeftButton && property("sketchOrbit").toBool()) {
        setProperty("sketchOrbit", false);
        navigation.release(event);
        dragged=false;
        update();
        return;
    }
    if (sketchController && !coveredPress && event->button() == Qt::LeftButton && sketchController->tool() == Fluid::SketchTool::Project) {
        // The existing design pick, not sketch geometry, takes the click.
        const auto pick = Fluid::pickDesign(designGeometry, projectionMatrix() * camera.modelView(), size(), event->position(), true);
        if (sketchFacePicked)
            sketchFacePicked(pick);
        dragged = false;
        update();
        return;
    }
    if (sketchController && !coveredPress && event->button() == Qt::LeftButton) {
        const QPointF p = sketchCoordinate(event->position());
        if (std::isfinite(p.x()) && std::isfinite(p.y())) {
            if (property("sketchDragDeferred").toBool()) {
                QElapsedTimer clock;
                clock.start();
                sketchController->move(p, event->modifiers());
                setProperty("sketchMoveMilliseconds", clock.nsecsElapsed() / 1e6);
            }
            sketchController->release(p, event->modifiers());
            if (sketchChanged)
                sketchChanged();
        }
        dragged=false;
        update();
        return;
    }
    if (sketchController && !coveredPress && event->button() == Qt::RightButton && !dragged) {
        navigation.cancelAnimation();
        if (sketchContextMenu)
            sketchContextMenu(event->globalPosition().toPoint());
        update();
        return;
    }
    if(sectionDragging && event->button()==Qt::LeftButton) {
        mouseMoveEvent(event);
        // A click without travel (or the first half of a double-click) sends nothing.
        endSectionDrag(QLineF(event->position(),sectionDragFrom).length()>=3);return;
    }
    if(designDragAxis>=0) {
        Fluid::Vec3 axis{designDragAxis==0?1.0:0,designDragAxis==1?1.0:0,designDragAxis==2?1.0:0};
        const double distance=Fluid::axisDragDistance(projectionMatrix()*camera.modelView(),size(),designDragAnchor,axis,designDragFrom,event->position());
        const int k=designDragAxis;designDragAxis=-1;
        if(designDragged)designDragged(k,distance,designTurn(*this,designDragAnchor,k,designDragFrom,event->position()),true);
        return;
    }
    if(activeScene().valid && !navigation.release(event) && event->button()==Qt::LeftButton) {
        if(coveredPress || designCovered()) {dragged=false;return;}
        if(cameraMode==CameraMode::Local) {
            const bool facesOnly = designPlanePick || (designPickFacesOnly && designPickFacesOnly());
            const auto pick=Fluid::pickDesign(designGeometry,projectionMatrix()*camera.modelView(),size(),event->position(), facesOnly);
            const int plane=designPlanePick && !designFacePickOnly && !sketchFaceTakesPriority(pick)
                ?designPlaneAt(event->position()):-1;
            if(plane>=0) {
                if(designPlanePicked)
                    designPlanePicked(plane);
            } else if (designPlanePick && pick.hit) {
                if (designSketchFacePicked)
                    designSketchFacePicked(pick);
                dragged = false;
                return;
            } else if(designPicked) {
                designPicked(pick);
            }
        }
        else if(picked)picked(pickAt(event->position().toPoint()));
    }
    dragged=false;
}

QPointF Viewport::designAxisPixel(int k) const
{
    double extent=0;for(int i=0;i<3;++i)extent=qMax(extent,designGeometry.high[i]-designGeometry.low[i]);
    const double length=qMax(extent*0.25,0.00025);
    double p[3]={designAnchor.x,designAnchor.y,designAnchor.z};p[k]+=length;QPointF pixel;projectPoint(p,&pixel);return pixel;
}
namespace {
const QColor sketchAccent("#7fb2ff");
void pushGuide(QVector<float> &vertices,const double point[3],const QColor &color)
{
    vertices<<float(point[0])<<float(point[1])<<float(point[2]);
    vertices<<0.f<<0.f<<0.f;
    vertices<<float(color.redF())<<float(color.greenF())<<float(color.blueF());
    vertices<<0.f;
}
QColor dimmed(const QColor &color,const QColor &designBackground)
{
    const double keep=0.45;
    return QColor::fromRgbF(float(color.redF()*keep+designBackground.redF()*(1-keep)),
                            float(color.greenF()*keep+designBackground.greenF()*(1-keep)),
                            float(color.blueF()*keep+designBackground.blueF()*(1-keep)));
}
// The corners of origin plane `plane` (XY, XZ, YZ) with half-size `half`.
void planeCorners(int plane,double half,double corners[4][3])
{
    const int first=plane==2?1:0;
    const int second=plane==0?1:2;
    const double signs[4][2]={{-1,-1},{1,-1},{1,1},{-1,1}};
    for(int i=0;i<4;++i) {
        for(int k=0;k<3;++k)
            corners[i][k]=0;
        corners[i][first]=signs[i][0]*half;
        corners[i][second]=signs[i][1]*half;
    }
}
}

Viewport::DesignGuideColours Viewport::designGuideColours()
{
    // Default Design views use the same dark background regardless of
    // the theme, so the guides take the Dark scheme tokens chosen against it.
    const auto &dark=Theme::tokens(Theme::Scheme::Dark);
    DesignGuideColours colours;
    colours.background=QColor::fromRgbF(designClear[0],designClear[1],designClear[2]);
    colours.minor=dark.gridMinor;
    colours.major=dark.gridMajor;
    colours.axis[0]=dark.axisX;
    colours.axis[1]=dark.axisY;
    colours.axis[2]=dark.axisZ;
    colours.plane[0]=QColor("#7fb2ff");
    colours.plane[1]=QColor("#58d6a3");
    colours.plane[2]=QColor("#ffa66e");
    colours.origin=dark.text;
    return colours;
}

double Viewport::designGridStep() const
{
    // Pixels per model unit at the origin, measured over about 50 pixels.
    // No depth test here: a unit length can lie beyond the near or far plane.
    if(camera.isEmpty())
        return 0;
    const QMatrix4x4 clip=projectionMatrix()*camera.modelView();
    const auto pixelOf=[&](const QVector3D &point,QPointF *pixel) {
        const QVector4D v=clip*QVector4D(point,1.f);
        if(!(v.w()>0))
            return false;
        *pixel=QPointF((v.x()/v.w()+1)*0.5*qMax(1,width()),(1-v.y()/v.w())*0.5*qMax(1,height()));
        return true;
    };
    double length=1;
    double perUnit=0;
    for(int pass=0;pass<2;++pass) {
        QPointF centre;
        if(!pixelOf(QVector3D(0,0,0),&centre))
            return 0;
        perUnit=0;
        for(int axis=0;axis<2;++axis) {
            QVector3D end(0,0,0);
            end[axis]=float(length);
            QPointF pixel;
            if(pixelOf(end,&pixel))
                perUnit=qMax(perUnit,QLineF(centre,pixel).length()/length);
        }
        if(!(perUnit>0) || !std::isfinite(perUnit))
            return 0;
        length=50/perUnit;
    }
    return Fluid::adaptiveGridStep(perUnit);
}

double Viewport::designGridHalfSize() const
{
    const double step=designGridStep();
    if(!(step>0))
        return 0;
    double extent=0;
    for(int k=0;k<3;++k)
        extent=qMax(extent,qMax(std::fabs(designGeometry.low[k]),std::fabs(designGeometry.high[k])));
    const double half=qMax(extent*1.25,40*step);
    const double major=5*step;
    return std::ceil(half/major)*major;
}

double Viewport::designPlaneHalfSize() const
{
    return designGridHalfSize()*0.5;
}

double Viewport::designPositiveAxisLength() const
{
    return qMin(designGridHalfSize(), 4 * designGridStep());
}

QPolygonF Viewport::designOriginArrow(int axis) const
{
    if (axis < 0 || axis > 2)
        return {};
    const double origin[3] = {0, 0, 0};
    double positive[3] = {0, 0, 0};
    positive[axis] = designPositiveAxisLength();
    QPointF centre;
    QPointF tip;
    if (!projectPoint(origin, &centre) || !projectPoint(positive, &tip))
        return {};
    const double length = QLineF(centre, tip).length();
    if (length < 12)
        return {};
    const QPointF direction = (tip - centre) / length;
    const QPointF normal(-direction.y(), direction.x());
    return QPolygonF{tip, tip - direction * 11 + normal * 4.5, tip - direction * 11 - normal * 4.5};
}

void Viewport::setDesignPlanePick(bool on)
{
    if (!on)
        designFacePickOnly = false;
    designPlanePick=on;
    designPlaneHover=-1;
    update();
    if(designPlanePickChanged)
        designPlanePickChanged(on);
}

int Viewport::designPlaneAt(const QPointF &pixel,double *depth) const
{
    const double half=designPlaneHalfSize();
    if(!(half>0) || camera.isEmpty())
        return -1;
    Fluid::Vec3 point;
    const auto plane=Fluid::originPlaneAt(projectionMatrix()*camera.modelView(),size(),pixel,half,&point);
    if(plane==Fluid::OriginPlane::None)
        return -1;
    if(depth) {
        const double xyz[3]={point.x,point.y,point.z};
        projectPoint(xyz,nullptr,depth);
    }
    return int(plane);
}

void Viewport::paintDesignGuideLines()
{
    designGridLineCount=0;
    designAxesPainted=false;
    double step=designGridStep();
    const double half=designGridHalfSize();
    if(!(step>0) || !(half>0))
        return;
    const auto colours=activeGuideColours(*this);
    QVector<float> lines;
    // Axes first: at equal depth the later grid lines lose the depth test.
    const QColor *axisColors=colours.axis;
    for(int axis=0;axis<3;++axis) {
        const double origin[3]={0,0,0};
        double positive[3]={0,0,0};
        double negative[3]={0,0,0};
        positive[axis]=designPositiveAxisLength();
        negative[axis]=-half;
        pushGuide(lines,origin,axisColors[axis]);
        pushGuide(lines,positive,axisColors[axis]);
        pushGuide(lines,origin,dimmed(axisColors[axis],colours.background));
        pushGuide(lines,negative,dimmed(axisColors[axis],colours.background));
    }
    // A sketch draws its own in-plane grid; the ground grid steps aside.
    if(presentation.grid && !sketchController) {
        while(half/step>200)
            step*=5;
        const int ticks=int(std::lround(half/step));
        for(int axis=0;axis<2;++axis) {
            for(int i=-ticks;i<=ticks;++i) {
                const QColor color=i%5==0?colours.major:colours.minor;
                double a[3]={-half,-half,0};
                double b[3]={half,half,0};
                a[axis]=i*step;
                b[axis]=i*step;
                pushGuide(lines,a,color);
                pushGuide(lines,b,color);
                ++designGridLineCount;
            }
        }
    }
    glLineWidth(1.5f);
    sceneRenderer.paintGuides(lines,GL_LINES,1.f,camera,projectionMatrix());
    glLineWidth(1.f);
    designAxesPainted=true;
}

void Viewport::paintDesignPlanes()
{
    if(!designPlanePick || designFacePickOnly || sketchController)
        return;
    const double half=designPlaneHalfSize();
    if(!(half>0))
        return;
    QVector<float> outlines;
    QVector<float> fills;
    QVector<float> hovered;
    const auto colours = activeGuideColours(*this);
    for(int plane=0;plane<3;++plane) {
        double corners[4][3];
        planeCorners(plane,half,corners);
        auto &fill=plane==designPlaneHover?hovered:fills;
        for(int i:{0,1,2,0,2,3})
            pushGuide(fill,corners[i],colours.plane[plane]);
        for(int i=0;i<4;++i) {
            pushGuide(outlines,corners[i],plane == designPlaneHover ? colours.origin : colours.plane[plane]);
            pushGuide(outlines,corners[(i+1)%4],plane == designPlaneHover ? colours.origin : colours.plane[plane]);
        }
    }
    sceneRenderer.paintGuides(outlines,GL_LINES,1.f,camera,projectionMatrix());
    sceneRenderer.paintGuides(fills,GL_TRIANGLES,0.20f,camera,projectionMatrix());
    sceneRenderer.paintGuides(hovered,GL_TRIANGLES,0.42f,camera,projectionMatrix());
}

void Viewport::paintDesignOrigin(QPainter &painter)
{
    if(!designAxesPainted)
        return;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    const double origin[3]={0,0,0};
    QPointF centre;
    if(projectPoint(origin,&centre)) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(activeGuideColours(*this).origin);
        painter.drawEllipse(centre,3.0,3.0);
    }
    for (int axis = 0; axis < 3; ++axis) {
        const QPolygonF arrow = designOriginArrow(axis);
        if (arrow.isEmpty())
            continue;
        painter.setPen(Qt::NoPen);
        painter.setBrush(activeGuideColours(*this).axis[axis]);
        painter.drawPolygon(arrow);
        painter.setPen(activeGuideColours(*this).axis[axis]);
        painter.drawText(arrow.first() + QPointF(6, -6), QString("+%1").arg(QChar('X' + axis)));
    }
    if(designPlanePick && !designFacePickOnly && !sketchController) {
        const QStringList names={"XY","XZ","YZ"};
        const double half=designPlaneHalfSize();
        for(int plane=0;plane<3;++plane) {
            double corners[4][3];
            planeCorners(plane,half,corners);
            QPointF label;
            for (int axis = 0; axis < 3; ++axis)
                corners[2][axis] *= 0.35;
            if(projectPoint(corners[2],&label)) {
                const bool hovered = plane == designPlaneHover;
                const QRectF box(label + QPointF(4, -24), QSizeF(painter.fontMetrics().horizontalAdvance(names[plane]) + 12, painter.fontMetrics().height() + 8));
                painter.setBrush(QColor(20, 26, 36, 235));
                painter.setPen(QPen(hovered ? designGuideColours().origin : designGuideColours().plane[plane], hovered ? 2 : 1));
                painter.drawRoundedRect(box, 3, 3);
                painter.setPen(designGuideColours().plane[plane]);
                painter.drawText(box, Qt::AlignCenter, names[plane]);
            }
        }
    }
    painter.restore();
}

void Viewport::paintDesignGizmo(QPainter &painter)
{
    if(designSelected.isEmpty() || !designGizmoEnabled || !commandHandles.isEmpty())return;
    painter.save();painter.setRenderHint(QPainter::Antialiasing);painter.setBrush(Qt::NoBrush);
    double p[3]={designAnchor.x,designAnchor.y,designAnchor.z};QPointF centre;projectPoint(p,&centre);
    const auto &t=Theme::tokens(Theme::current());const QColor colors[]={t.axisX,t.axisY,t.axisZ};
    for(int k=0;k<3;++k) {
        painter.setPen(QPen(colors[k],3));const auto end=designAxisPixel(k);painter.drawLine(centre,end);painter.drawEllipse(end,4,4);
        painter.drawText(end+QPointF(6,-6),QString(QChar('X'+k)));
        if(designRotate) {
            double extent=0;for(int i=0;i<3;++i)extent=qMax(extent,designGeometry.high[i]-designGeometry.low[i]);
            const double radius=qMax(extent*0.2,0.0002);QPolygonF ring;
            for(int i=0;i<=64;++i){double q[3]={p[0],p[1],p[2]};q[(k+1)%3]+=radius*std::cos(i*2*M_PI/64);q[(k+2)%3]+=radius*std::sin(i*2*M_PI/64);QPointF pixel;projectPoint(q,&pixel);ring<<pixel;}
            painter.setPen(QPen(colors[k],2));painter.drawPolyline(ring);
        }
    }
    painter.restore();
}

void Viewport::wheelEvent(QWheelEvent *event)
{
    if(!activeScene().valid) {QOpenGLWidget::wheelEvent(event);return;}
    navigation.wheel(event);
    updateSketchScale();
}
bool Viewport::event(QEvent *event)
{
    // The user is never made to wait: any input hurries the rest along.
    if (arrival.running() && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::Wheel ||
                              event->type() == QEvent::KeyPress)) arrival.hurry();
    // QWidget consumes Tab for focus traversal before keyPressEvent.
    if (event->type() == QEvent::KeyPress && sketchController && sketchFocusInput &&
        !sketchController->view().inputs.isEmpty()) {
        const auto key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Tab && key->modifiers() == Qt::NoModifier) {
            keyPressEvent(key);
            return key->isAccepted();
        }
    }
    return QOpenGLWidget::event(event);
}

void Viewport::keyPressEvent(QKeyEvent *event)
{
    if(sectionDragging && event->key()==Qt::Key_Escape){sectionCurrent=sectionDragStart;endSectionDrag(false);event->accept();return;}
    updateSketchScale();
    if (sketchController && !designCovered() && sketchController->key(event->key(), event->modifiers())) {
        event->accept();
        update();
        if (sketchChanged)
            sketchChanged();
        return;
    }
    if (sketchController && event->key() == Qt::Key_Tab && event->modifiers() == Qt::NoModifier &&
        sketchFocusInput && sketchFocusInput()) {
        event->accept();
        return;
    }
    if (designPlanePick && event->key() == Qt::Key_Escape && event->modifiers() == Qt::NoModifier) {
        setDesignPlanePick(false);
        if (designPlanePickCancelled)
            designPlanePickCancelled();
        event->accept();
        return;
    }
    if (!sketchController && designKey && designKey(event->key(), event->modifiers())) {
        event->accept();
        return;
    }
    if (!activeScene().valid || camera.isEmpty()) { QOpenGLWidget::keyPressEvent(event); return; }
    const bool back=event->modifiers()&Qt::ControlModifier;
    double direction[3]={0,0,0};
    switch(event->key()) {
    case Qt::Key_1: direction[0]=back?-1:1;standardView(direction);return;
    case Qt::Key_3: direction[1]=back?-1:1;standardView(direction);return;
    case Qt::Key_7: direction[2]=back?-1:1;standardView(direction);return;
    case Qt::Key_0: direction[0]=direction[1]=direction[2]=1;standardView(direction);return;
    case Qt::Key_H: homeView();return;
    case Qt::Key_Z: zoomToSelection();return;
    case Qt::Key_P: {auto p=presentation;p.perspective=!p.perspective;setPresentation(p);return;}
    }
    navigation.cancelAnimation();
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

void Viewport::setPresentation(const ViewPresentation &next)
{
    auto applied=next;
    // A style/workspace update cannot retarget an active engine section.
    if(sectionEnabled)applied.sectionPlane=presentation.sectionPlane;
    if (presentation == applied) return;
    presentation = applied;
    navigationActions[8]->setChecked(presentation.perspective);
    // D-275 Task 10: presentationChanged mirrors the fields into the Shell's
    // SettingsStore, which keeps the remembered defaults.
    sceneDirty = true;
    sceneRenderer.markDirty();
    updateSketchScale();
    update();
    if(presentationChanged)presentationChanged();
}

QMatrix4x4 Viewport::projectionMatrix() const
{
    return reframe > 0 || shown.scale < 1 ? arrivalTransform() * restingProjection() : restingProjection();
}

void Viewport::sceneCentre(double out[3]) const
{
    double low[3],high[3];const bool found=activeScene().bounds(low,high);
    for(int k=0;k<3;++k)out[k]=found?(low[k]+high[k])/2:0;
}
void Viewport::standardView(const double direction[3])
{
    if(!activeScene().valid)return;
    if(activeScene().spaceDimension!=3) {if(navigationStatus)navigationStatus("Standard views need a three-dimensional model");return;}
    double centre[3];sceneCentre(centre);QString note;
    const auto target=Navigation::standardTarget(camera,centre,direction,&note);
    setProperty("navigationNote",note);
    navigation.animateTo(target);
    if(!note.isEmpty()&&navigationStatus)navigationStatus(note);
}
void Viewport::restoreView(const NamedView &view)
{
    if(view.dimension!=camera.dimension) {if(navigationStatus)navigationStatus("View saved for a different model dimension");return;}
    Camera target;target.dimension=view.dimension;target.view=view.view;
    if(target.isEmpty())return;
    if(target.dimension==4&&target.decompose().similarity)navigation.animateTo(target.decompose());
    else {navigation.cancelAnimation();camera=target;previewing=true;update();commitCamera();}
}
void Viewport::homeView()
{
    if(cameraMode==CameraMode::Local&&!presentation.home) {
        // Critique F4: Design's Home is its first, isometric view (Task 23a),
        // not the engine's identity camera, which looks edge-on at z = 0.
        navigation.cancelAnimation();camera.setIdentity(4);
        const double origin[3]={0,0,0},isometric[3]={1,1,1};
        camera.compose(Navigation::standardTarget(camera,origin,isometric,nullptr));
        fit();return;
    }
    if(activeScene().spaceDimension!=3) {if(navigationStatus)navigationStatus("Standard views need a three-dimensional model");return;}
    if(presentation.home)restoreView(*presentation.home);
    else restoreView({"Loaded view",loadedCamera.dimension,loadedCamera.view});
}
void Viewport::zoomToSelection()
{
    if(property("selectionCurrent").isValid() && !property("selectionCurrent").toBool()) {
        if(navigationStatus)navigationStatus("Select and confirm a current element first");
        return;
    }
    if(highlight<0) {if(navigationStatus)navigationStatus("Select an element first");return;}
    if(camera.dimension!=4) {if(navigationStatus)navigationStatus("Standard views need a three-dimensional model");return;}
    double low[3]={INFINITY,INFINITY,INFINITY},high[3]={-INFINITY,-INFINITY,-INFINITY};
    bool found=false;
    auto add=[&](const double p[3]) {found=true;for(int k=0;k<3;++k){low[k]=qMin(low[k],p[k]);high[k]=qMax(high[k],p[k]);}};
    for(const auto &e:activeScene().edges) {
        if(highlight==ElementKey::Edge&&e.edgeId==highlightId)for(const auto &p:e.point)add(p);
        if(highlight==ElementKey::Vertex)for(int i=0;i<2;++i)if(e.vertexId[i]==highlightId)add(e.point[i]);
    }
    for(const auto &f:activeScene().facets) {
        if(highlight==ElementKey::Facet&&f.facetId==highlightId)for(const auto &p:f.point)add(p);
        for(int i=0;i<3;++i) {
            if(highlight==ElementKey::Vertex&&f.vertexId[i]==highlightId)add(f.point[i]);
            if(highlight==ElementKey::Edge&&f.edgeId[i]==highlightId){add(f.point[i]);add(f.point[(i+1)%3]);}
        }
    }
    if(!found) {if(navigationStatus)navigationStatus("Select an element first");return;}
    Camera fitted=camera;fitted.fit(low,high);auto target=fitted.decompose();auto now=camera.decompose();
    double centre[3],q[3];for(int k=0;k<3;++k)centre[k]=(low[k]+high[k])/2;fitted.viewPoint(centre,q);
    for(int i=0;i<3;++i) {
        double rc=0;for(int j=0;j<3;++j){target.rotation[i][j]=now.rotation[i][j];rc+=target.rotation[i][j]*centre[j];}
        target.translation[i]=q[i]-target.scale*rc;
    }
    navigation.animateTo(target);
}
ViewCube::Hit Viewport::cubeHit(const QPointF &pixel) const
{
    if(!activeScene().valid || !presentation.showCube || activeScene().spaceDimension<3)return {};
    const auto parts=camera.decompose();
    return ViewCube::hitTest(parts.rotation,ViewCube::layout(rect()),pixel);
}
void Viewport::activateCube(const ViewCube::Hit &hit)
{
    if(activeScene().spaceDimension!=3) {
        setToolTip("The engine projects this model; orientation views are unavailable");
        if(navigationStatus)navigationStatus(toolTip());
        return;
    }
    if(hit.kind==ViewCube::HitKind::Target)standardView(hit.direction);
    else if(hit.kind==ViewCube::HitKind::Home)homeView();
    else if(hit.kind==ViewCube::HitKind::RollLeft||hit.kind==ViewCube::HitKind::RollRight) {
        double centre[3],q[3];sceneCentre(centre);camera.viewPoint(centre,q);Camera target=camera;
        Navigation::rollAbout(target,q,hit.kind==ViewCube::HitKind::RollLeft?-M_PI/2:M_PI/2);
        navigation.animateTo(target.decompose());
    }
}

QString Viewport::presentationNotice() const
{
    QStringList notes;
    if(!sceneRenderer.studioFailure.isEmpty())notes<<sceneRenderer.studioFailure;
    const auto rules=RenderRules::rules(presentation.style,settings.hiddenSurface);
    if(presentation.style!=ViewPresentation::Style::Engine) {
        if(rules.fills!=settings.hiddenSurface || rules.fillsAsBackground)
            notes<<QString("Display style %1 overrides the engine's hidden_surface %2 for this window only")
                .arg(styleName(presentation.style),settings.hiddenSurface?"on":"off");
        if(rules.allEdges || !rules.engineEdges)
            notes<<"Local edge visibility overrides the engine's edgeshow for this window only; CLEAR and UNSHOWN remain respected";
    }
    if(presentation.grid)notes<< (scene.spaceDimension==3 ? QString("Grid spacing: %1 (display only)").arg(sceneRenderer.gridStep,0,'g',12)
                                                          : QString("Ground grid requires space dimension 3"));
    return notes.join("\n");
}

void Viewport::endSectionDrag(bool commit)
{
    sectionDragging=false;sectionRotating=0;sectionReadout.clear();
    if(commit){commitSection();return;}
    // Nothing applied: drop the local preview and show the engine's cut again.
    sectionCurrent=sectionDragStart;sectionClipping=sectionQueued;notifySection();update();
}
void Viewport::mouseDoubleClickEvent(QMouseEvent *event)
{
    if(sectionEnabled && event->button()==Qt::LeftButton) {
        if(QLineF(event->position(),sectionHandlePixel()).length()<=12){sectionChoice(4);event->accept();return;}   // flip
        if(sectionArcHit(event->position())) {   // square up to the nearest world axis
            double pivot[3];sectionAnchor(pivot);applySectionPlane(Section::snappedToAxis(sectionCurrent,pivot));event->accept();return;
        }
    }
    QOpenGLWidget::mouseDoubleClickEvent(event);
}
QVector<QPointF> Viewport::sectionArcPixels(int which,double from,double to) const
{
    QVector<QPointF> out;if(which<1 || which>2)return out;
    double p[3],u[3],v[3],extent=0;sectionAnchor(p);Section::basis(sectionCurrent,u,v);
    const auto unit=Section::unitized(sectionCurrent);const double *n=unit.normal;
    for(int k=0;k<3;++k)extent=qMax(extent,sectionHigh[k]-sectionLow[k]);
    const double r=extent*.3,*side=which==1?v:u;const int steps=from==to?0:24;
    for(int i=0;i<=steps;++i) {
        const double t=(from+(to-from)*(steps?double(i)/steps:0))*3.14159265358979323846/180;
        double q[3];for(int k=0;k<3;++k)q[k]=p[k]+r*(std::cos(t)*side[k]+std::sin(t)*n[k]);
        QPointF pixel;if(!projectPoint(q,&pixel))return {};
        out<<pixel;
    }
    return out;
}
int Viewport::sectionArcHit(QPointF at) const
{
    for(int which=1;which<=2;++which) {
        const auto line=sectionArcPixels(which);
        for(int i=1;i<line.size();++i) {
            const QPointF a=line[i-1],b=line[i],ab=b-a;const double l2=ab.x()*ab.x()+ab.y()*ab.y();
            const double s=l2>0?qBound(0.,((at-a).x()*ab.x()+(at-a).y()*ab.y())/l2,1.):0;
            if(QLineF(at,a+ab*s).length()<=9)return which;
        }
    }
    return 0;
}
void Viewport::retryQueuedSection()
{
    if(!sectionQueued || !sectionEnabled || sectionDragging || sectionEditing || sectionPending)return;
    if(!sectionRefusal || !sectionRefusal().isEmpty())return;
    commitSection();
}
void Viewport::cancelSection()
{
    sectionQueued=false;sectionRotating=0;sectionReadout.clear();
    sectionEnabled=sectionClipping=sectionDragging=sectionPending=sectionCommitted=false;
    notifySection();
    update();
}
static bool parsePlane(const QJsonArray &row,SectionPlane *out);
bool Viewport::setSection(bool on)
{
    const QString reason=sectionRefusal?sectionRefusal():"Section plane requires a model at READY_MAIN";
    if(!reason.isEmpty()){if(navigationStatus)navigationStatus(reason);notifySection();return false;}
    if(!on) {
        if(!sectionEnabled)return true;
        if(!submitSection || !submitSection(Section::offCommand()))return false;
        cancelSection();return true;
    }
    if(sectionEnabled)return true;
    const auto coeff=property("engineClipCoeff").value<QJsonArray>();
    // Re-enabling reuses the plane this tool committed last (if nobody edited it), so a
    // forgotten earlier section plane cannot keep clipping beside the new one.
    int index=0;SectionPlane previous;bool reuse=false;
    if(lastOwnedPlane>=1 && lastOwnedPlane<=coeff.size() && !lastOwnedRow.isEmpty() && coeff[lastOwnedPlane-1].toArray()==lastOwnedRow && parsePlane(lastOwnedRow,&previous)) {
        index=lastOwnedPlane;reuse=true;
    }
    if(!index)index=Section::choosePlane(coeff);
    if(!index){if(navigationStatus)navigationStatus("All 10 engine clip planes are in use");notifySection();return false;}
    if(!scene.bounds(sectionLow,sectionHigh))return false;
    presentation.sectionPlane=index;sectionCurrent=reuse?previous:Section::axisPlane(2,sectionLow,sectionHigh);
    sectionClearDefault=index!=1 && !coeff.isEmpty() && Section::isEngineDefault(coeff[0].toArray());
    sectionEnabled=true;sectionCommitted=false;sectionClipping=false;
    if(!sectionPanel)sectionPanel=new EngineSectionPanel(this);
    notifySection();
    update();return true;
}
void Viewport::sectionAnchor(double out[3]) const
{
    double dot=0,length=0;for(int k=0;k<3;++k){out[k]=(sectionLow[k]+sectionHigh[k])/2;dot+=sectionCurrent.normal[k]*out[k];length+=sectionCurrent.normal[k]*sectionCurrent.normal[k];}
    if(length>0)for(int k=0;k<3;++k)out[k]+=sectionCurrent.normal[k]*(sectionCurrent.offset-dot)/length;
}
QPointF Viewport::sectionHandlePixel() const
{
    double p[3];sectionAnchor(p);double extent=0,length=0;
    for(int k=0;k<3;++k){extent=qMax(extent,sectionHigh[k]-sectionLow[k]);length+=sectionCurrent.normal[k]*sectionCurrent.normal[k];}
    if(length>0)for(int k=0;k<3;++k)p[k]+=sectionCurrent.normal[k]*extent*.25/std::sqrt(length);
    QPointF pixel;projectPoint(p,&pixel);return pixel;
}
void Viewport::paintSection(QPainter &painter)
{
    double p[3];sectionAnchor(p);QPointF from;projectPoint(p,&from);const QPointF to=sectionHandlePixel();
    painter.save();painter.setRenderHint(QPainter::Antialiasing);painter.setPen(QPen(QColor(70,195,255),3));painter.drawLine(from,to);
    const auto delta=to-from;const double length=std::hypot(delta.x(),delta.y());
    if(length>1){const auto u=delta/length;const QPointF side(-u.y()*5,u.x()*5);painter.drawLine(to,to-u*10+side);painter.drawLine(to,to-u*10-side);}
    painter.setBrush(QColor(70,195,255));painter.drawEllipse(to,5,5);
    // Curved double arrows: drag to rotate about the plane's in-plane axes, Shift snaps to 15 degrees.
    const QColor arcColour[]={QColor(255,150,60),QColor(120,215,110)};
    for(int which=1;which<=2;++which) {
        const auto arc=sectionArcPixels(which);if(arc.size()<2)continue;
        QColor c=arcColour[which-1];if(sectionRotating && sectionRotating!=which)c.setAlpha(90);
        painter.setPen(QPen(c,sectionRotating==which?4:3,Qt::SolidLine,Qt::RoundCap));painter.setBrush(Qt::NoBrush);
        painter.drawPolyline(arc.constData(),int(arc.size()));
        for(int end=0;end<2;++end) {
            const QPointF tip=end?arc.last():arc.first(),base=end?arc[arc.size()-2]:arc[1];
            const QPointF d=tip-base;const double l=std::hypot(d.x(),d.y());if(l<=0)continue;
            const QPointF w=d/l,side(-w.y()*5,w.x()*5);painter.drawLine(tip,tip-w*10+side);painter.drawLine(tip,tip-w*10-side);
        }
    }
    painter.setPen(Theme::tokens(Theme::current()).text);
    if(!sectionReadout.isEmpty())painter.drawText(sectionReadoutAt+QPointF(14,-10),sectionReadout);
    painter.drawText(16,100,sectionQueued?QString("Section waiting for the engine - applies at READY_MAIN"):sectionClipping?(sectionPending?"Section applying - awaiting engine snapshot":"Section preview - release to apply"):(QString("Section plane %1 - drag arrow to move, curved arrows to rotate (Shift 15\xC2\xB0), double-click arrow to flip, curve to square up, Esc cancels").arg(presentation.sectionPlane)));
    painter.restore();
}
// Reads one published clip_coeff row; false when any entry is missing or non-finite.
static bool parsePlane(const QJsonArray &row,SectionPlane *out)
{
    if(row.size()<4)return false;
    SectionPlane next;
    for(int k=0;k<4;++k){bool ok=row[k].isDouble();const double v=ok?row[k].toDouble():row[k].toString().toDouble(&ok);if(!ok||!std::isfinite(v))return false;if(k<3)next.normal[k]=v;else next.offset=v;}
    *out=next;return true;
}
void Viewport::notifySection()
{
    if(sectionChanged)sectionChanged();
    if(sectionPanel)sectionPanel->refresh();
}
bool Viewport::commitSection()
{
    if(!sectionEnabled)return false;
    const QString reason=sectionRefusal?sectionRefusal():"Section plane requires READY_MAIN";
    if(!reason.isEmpty()) {
        // Keep the preview and apply it at the next READY_MAIN instead of dropping the edit.
        sectionQueued=true;sectionClipping=true;
        if(navigationStatus)navigationStatus(reason+"; section applies when the engine is ready");notifySection();update();return false;
    }
    sectionQueued=false;
    auto command=Section::commitCommands(presentation.sectionPlane,sectionCurrent);
    // The engine clips against every non-zero plane, including its seeded default plane 1
    // ({1,0,0,0}); left alone it keeps cutting the YZ plane whatever this tool does.
    if(!command.isEmpty() && sectionClearDefault)command=Section::clearCommands({1})+"; "+command;
    sectionPending=true;
    if(command.isEmpty() || !submitSection || !submitSection(command)){sectionPending=false;return false;}
    sectionClearDefault=false;lastOwnedPlane=presentation.sectionPlane;lastOwnedRow=QJsonArray();
    sectionCommitted=true;notifySection();update();return true;
}
void Viewport::previewSectionPlane(const SectionPlane &plane)
{
    if(!sectionEnabled)return;
    sectionCurrent=plane;sectionClipping=true;
    notifySection();update();
}
bool Viewport::applySectionPlane(const SectionPlane &plane)
{
    if(!sectionEnabled)return false;
    previewSectionPlane(plane);
    return commitSection();   // queues when the engine is busy, so the cut always follows the panel
}
QList<int> Viewport::sectionForeignPlanes() const
{
    if(!sectionEnabled)return {};
    auto coeff=property("engineClipCoeff").value<QJsonArray>();
    auto others=Section::foreignPlanes(coeff,presentation.sectionPlane);
    if(sectionClearDefault)others.removeAll(1);   // already scheduled to clear with the first commit
    return others;
}
bool Viewport::clearForeignSectionPlanes()
{
    const auto others=sectionForeignPlanes();
    if(others.isEmpty() || !submitSection)return false;
    const QString reason=sectionRefusal?sectionRefusal():QString();
    if(!reason.isEmpty()){if(navigationStatus)navigationStatus(reason);return false;}
    return submitSection(Section::clearCommands(others));
}
void Viewport::sectionChoice(int choice)
{
    if(!sectionEnabled || choice<0 || choice>4)return;
    if(choice<3)sectionCurrent=Section::axisPlane(choice,sectionLow,sectionHigh);
    else if(choice==4)sectionCurrent=Section::flipped(sectionCurrent);
    else {
        const auto inverse=camera.modelView().inverted();const auto d=inverse*QVector4D(1,0,0,0);
        double dir[]={d.x(),d.y(),d.z()},centre[3];double length=std::sqrt(dir[0]*dir[0]+dir[1]*dir[1]+dir[2]*dir[2]);if(length<=0)return;
        for(int k=0;k<3;++k){dir[k]/=length;centre[k]=(sectionLow[k]+sectionHigh[k])/2;}
        sectionCurrent=Section::alignedToView(dir,centre);
    }
    sectionClipping=true;commitSection();
}
void Viewport::syncSection(const QJsonArray &coeff,bool clipView)
{
    setProperty("engineClipCoeff",QVariant::fromValue(coeff));
    if(sectionQueued){retryQueuedSection();if(sectionQueued || sectionPending)return;}
    if(sectionPanel && sectionEnabled)sectionPanel->refresh();   // the foreign-plane note follows the engine
    if(!sectionEnabled || sectionDragging || sectionEditing || sectionPending || !sectionCommitted)return;
    if(!clipView){cancelSection();return;}
    const int index=presentation.sectionPlane-1;
    if(index<0 || index>=coeff.size())return;
    SectionPlane next;
    if(!parsePlane(coeff[index].toArray(),&next))return;
    lastOwnedRow=coeff[index].toArray();
    sectionCurrent=next;notifySection();update();
}
