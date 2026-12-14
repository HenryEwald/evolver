// gui/tests/test_settingspreviews.cpp: D-275 Task 20 preview widget checks.
#include "unit.h"
#include "settings/previews.h"
#include "settings/settingsstore.h"
#include <QButtonGroup>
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
        const bool expect=spec.preview!=Preview::None && spec.preview!=Preview::SolverSketch;
        if(w) ++made;
        if(expect!=(w!=nullptr)) u.check(false,"preview made only for its kinds: "+spec.key);
    }
    u.check(made>=5,QString("previews made (%1)").arg(made));
    u.check(parent.findChild<QWidget *>("previewTheme") && parent.findChild<QWidget *>("previewNumber")
            && parent.findChild<QWidget *>("previewImageChoice_viewport_style") && parent.findChild<QWidget *>("previewMouse")
            && parent.findChild<QWidget *>("interfaceMotionPreview"),"preview object names");

    auto *with=parent.findChild<QLabel *>("previewNumberWith");
    auto *number=parent.findChild<QWidget *>("previewNumber");
    setCandidate(number,"6");
    u.check(with && with->text().endsWith("4.21474"),"number candidate shows 6 digits");
    setCandidate(number,QVariant());
    u.check(with && with->text().endsWith("4.214738291"),"number returns to the stored digits");

    auto *styles=parent.findChild<QWidget *>("previewImageChoice_viewport_style");
    auto *wire=styles?styles->findChild<QToolButton *>("previewChoice_wireframe"):nullptr;
    if(wire) wire->click();
    u.check(store.value("viewport/style").toString()=="wireframe" && wire && wire->isChecked(),
            "image choice click writes the store and checks the button");
}
