// gui/tests/test_settingspreviews.cpp: D-275 Task 20 preview widget checks.
#include "unit.h"
#include "settings/previews.h"
#include "settings/settingsstore.h"
#include <QButtonGroup>
#include <QCoreApplication>
#include <QEventLoop>
#include <QKeyEvent>
#include <QLabel>
#include <QTemporaryDir>
#include <QToolButton>

UNIT_SUITE(settingsPreviews)
{
    using namespace Settings;
    for(auto scheme : {Theme::Scheme::Dark,Theme::Scheme::Light})
        for(const auto &[text,surface] : previewTextPairs(scheme))
            u.check(Theme::contrast(text,surface)>=4.5,QString("preview label contrast %1 on %2 (%3)")
                    .arg(text.name(),surface.name(),scheme==Theme::Scheme::Dark?"dark":"light"));

    for(auto scheme : {Theme::Scheme::Dark,Theme::Scheme::Light})
        for(const auto &[text,surface] : windowTextPairs(scheme))
            u.check(Theme::contrast(text,surface)>=4.5,QString("settings window contrast %1 on %2 (%3)")
                    .arg(text.name(),surface.name(),scheme==Theme::Scheme::Dark?"dark":"light"));

    u.check(numberSampleLine(10)=="4.214738291","number sample at 10 digits");
    u.check(numberSampleLine(6)=="4.21474","number sample at 6 digits");
    u.check(numberSampleLine(0)==numberSampleValue(),"full precision shows the published decimal");

    using P=ViewPresentation::NavPreset;
    u.check(mousePreset("fusion")==P::Fusion && mousePreset("ansys")==P::Ansys && mousePreset("evolver")==P::Evolver,
            "mouse preset values");
    u.check(mouseBindings(P::Evolver,Qt::LeftButton).contains("Drag: Orbit")
            && mouseBindings(P::Evolver,Qt::LeftButton).contains("Click: Select"),"Evolver left drag orbits, click selects");
    u.check(mouseBindings(P::Evolver,Qt::MiddleButton).contains("Drag: Pan"),"Evolver middle drag pans");
    u.check(mouseBindings(P::Fusion,Qt::MiddleButton).contains("Shift+drag: Orbit"),"Fusion Shift+middle orbits");
    u.check(mouseBindings(P::Ansys,Qt::MiddleButton).contains("Drag: Orbit")
            && mouseBindings(P::Ansys,Qt::RightButton).contains("Drag: Box zoom"),"Ansys middle orbits, right box-zooms");
    u.check(mouseBindings(P::Evolver,Qt::NoButton)==QStringList{"Scroll: Zoom"},"wheel zooms");

    QTemporaryDir dir;
    SettingsStore store(nullptr,dir.filePath("previews.ini"),true);
    QWidget parent;
    int made=0;
    for(const auto &spec : all()) {
        QWidget *w=makePreview(spec,store,&parent);
        const bool expect=spec.preview!=Preview::None;
        if(w) ++made;
        if(expect!=(w!=nullptr)) u.check(false,"preview made only for its kinds: "+spec.key);
    }
    u.check(made>=5,QString("previews made (%1)").arg(made));
    // Task 31: every preview carries a name and a description for screen readers.
    for(auto *w : parent.findChildren<QWidget *>(Qt::FindDirectChildrenOnly))
        u.check(!w->accessibleName().isEmpty() && !w->accessibleDescription().isEmpty(),
                "preview accessible name and description: "+w->objectName());
    u.check(parent.findChild<QWidget *>("previewTheme") && parent.findChild<QWidget *>("previewNumber")
            && parent.findChild<QWidget *>("previewImageChoice_viewport_style") && parent.findChild<QWidget *>("previewMouse")
            && parent.findChild<QWidget *>("interfaceMotionPreview"),"preview object names");

    auto *with=parent.findChild<QLabel *>("previewNumberWith");
    auto *number=parent.findChild<QWidget *>("previewNumber");
    setCandidate(number,"6");
    u.check(with && with->text().endsWith("4.21474"),"number candidate shows 6 digits");
    u.check(number && number->accessibleDescription().endsWith("With this 4.21474"),"number description follows the candidate");
    setCandidate(number,QVariant());
    u.check(with && with->text().endsWith("4.214738291"),"number returns to the stored digits");

    auto *styles=parent.findChild<QWidget *>("previewImageChoice_viewport_style");
    auto *wire=styles?styles->findChild<QToolButton *>("previewChoice_wireframe"):nullptr;
    if(wire) wire->click();
    u.check(store.value("viewport/style").toString()=="wireframe" && wire && wire->isChecked(),
            "image choice click writes the store and checks the button");

    // Task 21: solver sketches.
    QStringList kinds;
    for(const auto &spec : all()) {
        if(spec.preview!=Preview::SolverSketch) continue;
        const QString kind=solverSketchKind(spec);
        u.check(!kind.isEmpty(),"solver sketch has a drawing: "+spec.key);
        kinds<<kind;
        QString suffix=spec.key;
        suffix.replace('/','_').replace('.','_');
        auto *sketch=parent.findChild<QWidget *>("previewSolver_"+suffix);
        u.check(sketch && sketch->size()==QSize(120,56),"solver sketch 120x56: "+spec.key);
        u.check(sketch && sketch->accessibleDescription()==spec.summary && !spec.summary.isEmpty(),
                "solver sketch description is the row summary: "+spec.key);
    }
    kinds.sort();
    u.check(kinds==QStringList({"area_normalization","autochop","autopop","cg","check_increase","diffusion",
                                "jiggle","ribiere","runge_kutta"}),"nine solver sketches: "+kinds.join(','));
    QWidget *cg=parent.findChild<QWidget *>("previewSolver_engine_solver_conjugate_gradient");
    if(cg) {
        const auto keep=Motion::mode();
        cg->setParent(nullptr);
        cg->setAttribute(Qt::WA_DontShowOnScreen);
        Motion::setMode(Motion::Mode::Off);
        cg->show();
        u.check(!Motion::running(cg,"phase"),"solver sketch is static when motion is Off");
        cg->hide();
        Motion::setMode(Motion::Mode::Full);
        cg->show();
        u.check(Motion::running(cg,"phase")!=nullptr,"solver sketch loops when motion is Full");
        cg->hide();
        u.check(!Motion::running(cg,"phase"),"hidden solver sketch stops its loop");
        cg->grab();
        Motion::setMode(keep);
        delete cg;
    }

    // Task 22: the hover previewer waits hoverDelayMs, then previews; Leave
    // and Esc end it; it is off in verification unless forced.
    {
        const auto wait=[](int ms) { QEventLoop loop;QTimer::singleShot(ms,&loop,&QEventLoop::quit);loop.exec(); };
        const auto *style=find("viewport/style");
        const QString storedStyle=store.value("viewport/style").toString();
        QWidget host;
        auto *button=new QToolButton(&host);
        HoverPreviewer hover(*style,store,&host);
        hover.watch(button,[] { return QVariant("wireframe"); });
        QEvent enter(QEvent::Enter),leaveEvent(QEvent::Leave);
        QCoreApplication::sendEvent(button,&enter);
        wait(hoverDelayMs+150);
        u.check(store.previewKey().isEmpty(),"no hover preview while verifying");
        setHoverPreviewForced(true);
        QCoreApplication::sendEvent(button,&enter);
        wait(hoverDelayMs/3);
        u.check(store.previewKey().isEmpty(),"hover preview waits for the delay");
        wait(hoverDelayMs);
        u.check(store.previewKey()=="viewport/style" && hover.previewing() && store.value("viewport/style").toString()==storedStyle,
                "resting on a choice previews it without writing");
        QCoreApplication::sendEvent(button,&leaveEvent);
        u.check(store.previewKey().isEmpty() && !hover.previewing(),"leaving ends the preview");
        QCoreApplication::sendEvent(button,&enter);
        wait(hoverDelayMs+150);
        QKeyEvent esc(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
        QCoreApplication::sendEvent(&host,&esc);
        u.check(store.previewKey().isEmpty(),"Esc ends the preview");
        QCoreApplication::sendEvent(button,&enter);
        QCoreApplication::sendEvent(button,&leaveEvent);
        wait(hoverDelayMs+150);
        u.check(store.previewKey().isEmpty(),"leaving before the delay previews nothing");
        HoverPreviewer engineRow(*find("engine/solver.conjugate_gradient"),store,&host);
        engineRow.hover(true);
        wait(hoverDelayMs+150);
        u.check(store.previewKey().isEmpty(),"Engine rows never preview");
        setHoverPreviewForced(false);
    }
}
