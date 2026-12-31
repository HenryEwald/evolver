#include "verify_workspacecommon.h"
#include "commandhistory.h"
#include "shell.h"
#include "ribbon.h"
#include "engine.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "fluid/vecmath.h"
#include "fluid/commanddialog.h"
#include <QApplication>
#include <QAction>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QDockWidget>
#include <QJsonArray>
#include <QFile>
#include <QElapsedTimer>
#include <QLabel>
#include <QStatusBar>
#include <QLineEdit>
#include <QTabBar>
#include <QTreeWidget>
#include <QToolButton>
#include <QPushButton>
#include <QMouseEvent>
#include <QMessageBox>
#include <QWindow>
#include <QJsonDocument>
#include <QtTest/QTest>

namespace {
// Mask only stable identities, preserving every expression, ordering and field.
QJsonObject masked(QJsonObject object)
{
    QMap<QString,QString> ids;int next=0;
    std::function<void(QJsonValue)> collect=[&](QJsonValue v){
        if(v.isObject()){auto o=v.toObject();if(o.value("id").isString())ids[o.value("id").toString()]="id"+QString::number(next++);for(auto x:o)collect(x);}
        else if(v.isArray())for(auto x:v.toArray())collect(x);
    };
    collect(object);
    std::function<QJsonValue(QJsonValue)> replace=[&](QJsonValue v)->QJsonValue {
        if(v.isString()&&ids.contains(v.toString()))return ids[v.toString()];
        if(v.isObject()){auto o=v.toObject();for(auto it=o.begin();it!=o.end();++it)it.value()=replace(it.value());return o;}
        if(v.isArray()){auto a=v.toArray();for(int i=0;i<a.size();++i)a[i]=replace(a[i]);return a;}return v;
    };
    return replace(object).toObject();
}
}

int verifyDesignWorkspace(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);QFile checks(directory+"/checks.txt");if(!checks.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&checks);bool passed=true;
    auto check=[&](bool ok,QString name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';log.flush();passed&=ok;};
    auto wait=[&](auto condition,int timeout=30000){QElapsedTimer clock;clock.start();while(!condition()&&clock.elapsed()<timeout)QTest::qWait(20);return condition();};
    auto &v=*shell.viewport;
    check(wait([&]{return engine.ready&&!engine.busy()&&v.hasSnapshot();}),"engine and published snapshot ready");QTest::qWait(100);
    check(QGuiApplication::platformName()=="windows"&&shell.windowHandle()->isExposed()&&shell.pos().x()<0&&shell.pos().y()<0,"real window exposed off desktop");
    const auto renderer=v.renderer.toLower();check(v.isValid()&&v.failure.isEmpty()&&!renderer.isEmpty()&&!renderer.contains("software")&&!renderer.contains("llvmpipe")&&!renderer.contains("gdi generic"),"real hardware OpenGL");
    log<<"renderer "<<v.renderer<<"; OpenGL "<<v.version<<'\n';
    log << "platform " << QGuiApplication::platformName() << "; window DPR " << shell.devicePixelRatioF() << "; viewport DPR " << v.devicePixelRatioF() << '\n';
    const int history=shell.historyRecords.size(),commits=v.commits;
    const auto engineCamera=v.camera;
    // D-238 Task 34: the Editor's documents (the Author document before D-238)
    // keep their text and undo across Design edits.
    auto editorState=[&] {
        QStringList state;
        if(auto *ws=shell.editorWorkspace) for(int i=0;i<ws->documentCount();++i)
            if(auto *ed=ws->editorAt(i)) state<<ed->text()+(ed->isUndoAvailable()?"#undo":"#clean");
        return state;
    };
    const auto author=editorState();
    auto mode=WorkspaceEvidence::selector(shell);check(mode&&mode->count()==3,"three workspace modes");if(!mode)return 1;
    mode->setCurrentIndex(2);QTest::qWait(100);
    check(shell.runDesignAction("design.new"),"start a new Design document for the independent fixture");
    // This legacy fixture's geometry and independent oracles are in mm.
    // New documents remain dimensionless; choose SI explicitly for this test.
    auto fixture=shell.design;fixture.units.system="si";fixture.gravity.bond.clear();
    shell.applyDesignEdit(fixture,"SI millimetre verification fixture");shell.designUndo.clear();shell.designUndo.setClean();
    const auto empty=shell.design.serialize();const auto initial=shell.design;
    const auto browser = shell.findChild<QWidget *>("designBrowser");
    check(shell.designMode&&v.cameraMode==CameraMode::Local&&browser&&browser->isVisible()&&shell.propertiesDock->isVisible(),"Design Browser and Properties with local camera");
    auto tabs = shell.findChild<QTabBar *>("designRibbonTabs");
    QStringList tabNames;
    if (tabs)
        for (int i = 0; i < tabs->count(); ++i)
            tabNames.append(tabs->tabText(i));
    check(shell.ribbon && tabNames == QStringList{"DESIGN", "FLUID", "MESH", "STUDY", "RESULTS", "RESEARCH"} &&
          shell.designFluidDock && shell.designMeshDock && shell.designStudyDock && shell.designResultsDock && shell.designResearchDock,
          "ribbon tabs and Design docks replace the FM2 tool tabs");
    if (!shell.ribbon || !tabs)
        return 1;
    auto tab = [&](QString name) {
        if (name == "Create" || name == "Modify") {
            shell.ribbon->setCurrentTab("DESIGN");
            QTest::qWait(50);
            return true;
        }
        const QString panel = name == "Fluid" ? "Fluid setup" : name == "Sketch" ? "Sketch tools" : name;
        const bool shown = shell.showDesignPanel(panel);
        QTest::qWait(50);
        return shown;
    };
    auto create = [&](int kind) {
        auto button = shell.ribbon->button("design.create_" + QString::number(kind));
        check(button && button->isVisible(), "production control designCreate_" + QString::number(kind) + "Button");
        if (button)
            QTest::mouseClick(button, Qt::LeftButton);
        if (shell.commandDialog)
            shell.commandDialog->accept();
        QTest::qWait(30);
    };
    auto click = [&](QString name) {
        const QString action = name.mid(0, name.size() - 6).replace("design_", "design.");
        wait([&] {
            auto w = name.startsWith("design_") ? static_cast<QWidget *>(shell.ribbon->button(action)) : shell.findChild<QWidget *>(name);
            return w && w->isVisible();
        }, 1000);
        auto w = name.startsWith("design_") ? static_cast<QWidget *>(shell.ribbon->button(action)) : shell.findChild<QWidget *>(name);
        check(w && w->isVisible(), "production control " + name);
        if (w)
            QTest::mouseClick(w, Qt::LeftButton);
        QTest::qWait(30);
    };
    auto select=[&](QString id){auto tree=shell.findChild<QTreeWidget *>("designTree");
        for(int i=0;i<tree->topLevelItemCount();++i)for(int j=0;j<tree->topLevelItem(i)->childCount();++j){auto item=tree->topLevelItem(i)->child(j);if(item->data(0,Qt::UserRole).toString()==id){tree->setCurrentItem(item);QTest::qWait(20);return true;}}
        return false;};
    auto edit=[&](QString name,QString value){auto input=shell.findChild<QLineEdit *>(name);check(input,"editable field "+name);if(!input)return;
        input->setFocus();QTest::keyClick(input,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(input,value);QTest::keyClick(input,Qt::Key_Return);QTest::qWait(30);};
    auto view=[&](QString name){auto a=v.findChild<QAction *>("viewport."+name);if(a)a->trigger();wait([&]{return !v.navigation.animating();});QTest::qWait(30);};
    auto pick=[&](Fluid::Vec3 p){double xyz[]={p.x,p.y,p.z};QPointF pixel;check(v.projectPoint(xyz,&pixel),"design pick projects");QTest::mouseClick(&v,Qt::LeftButton,Qt::NoModifier,pixel.toPoint());QTest::qWait(30);};
    create(4);
    check(shell.design.features.size()==1,"synthetic Create Plate");
    if(shell.design.features.isEmpty())return 1;
    const auto plate=shell.design.features[0].id;edit("designProperty_dim_width","4");edit("designProperty_dim_depth","4");
    create(0);
    check(shell.design.features.size()==2,"synthetic Create Box");
    if(shell.design.features.size()<2)return 1;
    const auto box=shell.design.features[1].id;
    edit("designProperty_dim_width","1");edit("designProperty_dim_depth","1");edit("designProperty_dim_height","1");edit("designProperty_origin_z","0.5");
    // D-213: accepting a feature preserves the camera. Frame this picking fixture explicitly.
    v.fit();
    wait([&]{return !v.navigation.animating();});
    // Hide the plate to expose the moving bottom face, then show it to pick its top.
    auto visibility=[&](bool on){auto tree=shell.findChild<QTreeWidget *>("designTree");auto parent=tree->topLevelItem(3);for(int i=0;i<parent->childCount();++i){auto item=parent->child(i);if(item->data(0,Qt::UserRole).toString()==plate){item->setCheckState(0,on?Qt::Checked:Qt::Unchecked);break;}}QTest::qWait(20);};
    visibility(false);
    view("bottom");
    tab("Modify");
    click("design_placeButton");
    pick({0,0,0.0005});
    check(shell.commandDialog&&shell.commandDialog->session().context().faces.size()==1&&shell.commandDialog->session().context().faces[0].feature==box&&shell.commandDialog->session().context().faces[0].index==0,"synthetic moving bottom face pick");
    visibility(true);view("top");const int beforePlace=shell.designUndo.count();pick({0.0016,0.0016,0});
    if(shell.commandDialog)shell.commandDialog->accept();
    check(shell.designUndo.count()==beforePlace+1&&shell.design.feature(box)->origin.z=="0","Place on face aligns bottom and adds one undo");
    select(box);auto role=shell.findChild<QComboBox *>("designProperty_role");auto fluid=shell.findChild<QComboBox *>("designProperty_fluid");
    check(role&&role->currentText()=="Liquid"&&fluid&&fluid->currentText()=="Water","box Liquid / Water controls");
    select(plate);role=shell.findChild<QComboBox *>("designProperty_role");check(role&&role->currentText()=="Wall","plate Wall control");
    const auto water=shell.design.fluids[1].id;edit("designProperty_theta_"+water,"60");
    auto expected=initial;Fluid::Feature ep;ep.id=plate;ep.name="Plate 1";ep.kind=Fluid::FeatureKind::Plate;ep.role=Fluid::Role::Wall;ep.dims={{"width","4"},{"depth","4"},{"thickness","0.1"}};
    Fluid::Feature eb;eb.id=box;eb.name="Box 2";eb.fluid=water;eb.dims={{"width","1"},{"depth","1"},{"height","1"}};
    expected.features={ep,eb};expected.angles={{water,plate,"60"}};
    check(masked(shell.design.toJson())==masked(expected.toJson()),"document JSON equals independent expected object (ids masked)");
    QFile expectedFile(directory+"/expected.json");if(expectedFile.open(QIODevice::WriteOnly))expectedFile.write(QJsonDocument(masked(expected.toJson())).toJson());
    QFile actualFile(directory+"/actual.json");if(actualFile.open(QIODevice::WriteOnly))actualFile.write(QJsonDocument(masked(shell.design.toJson())).toJson());
    const auto completed=shell.design.serialize();int n=0;while(shell.designUndo.canUndo()){shell.designUndo.undo();++n;}
    check(n>0&&shell.design.serialize()==empty,"Design Undo xN restores empty document byte-identical");
    while(shell.designUndo.canRedo())shell.designUndo.redo();
    check(shell.design.serialize()==completed,"Design Redo xN restores completed document byte-identical");
    check(editorState()==author,"Editor documents and their Undo independent of Design Undo");
    check(completed == expected.serialize(), "completed bytes equal the independent contact document");
    auto sceneSignature = [&] {
        QCryptographicHash hash(QCryptographicHash::Sha256);
        for (const auto &triangle : v.designScene().triangles)
            hash.addData(QByteArrayView(reinterpret_cast<const char *>(triangle.p), sizeof triangle.p));
        return hash.result();
    };
    auto boxZ = [&] {
        double low = INFINITY;
        double high = -INFINITY;
        for (const auto &triangle : v.designScene().triangles) {
            if (triangle.feature != box)
                continue;
            for (int i = 0; i < 3; ++i) {
                low = qMin(low, double(triangle.p[i][2]));
                high = qMax(high, double(triangle.p[i][2]));
            }
        }
        return QPair<double, double>{low, high};
    };
    struct Baseline {
        QByteArray bytes;
        QByteArray scene;
        int index;
        int count;
        bool clean;
        QString label;
    };
    auto baseline = [&] {
        return Baseline{shell.design.serialize(), sceneSignature(), shell.designUndo.index(), shell.designUndo.count(), shell.designUndo.isClean(), mode->itemText(2)};
    };
    auto unchanged = [&](const Baseline &b) {
        return shell.design.serialize() == b.bytes && shell.designUndo.index() == b.index && shell.designUndo.count() == b.count && shell.designUndo.isClean() == b.clean && mode->itemText(2) == b.label;
    };
    auto previewPure = [&](const Baseline &b, const QString &name) {
        check(shell.commandDialog && shell.designPreviewing && sceneSignature() != b.scene, name + " changes preview geometry");
        check(unchanged(b), name + " preserves Design bytes, Undo index/count and clean state");
    };
    auto restored = [&](const Baseline &b, const QString &name) {
        check(!shell.commandDialog && !shell.designPreviewing && unchanged(b) && sceneSignature() == b.scene, name + " closes dialog and restores document and scene byte-identical");
    };
    auto activate = [&] {
        shell.activateWindow();
        check(wait([&] { return shell.isActiveWindow(); }, 1000), "off-desktop window active for keyboard input");
        v.setFocus();
        QTest::qWait(20);
        check(v.hasFocus(), "viewport focused for keyboard input");
    };
    auto key = [&](Qt::Key value, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        activate();
        QTest::keyClick(shell.windowHandle(), value, modifiers);
        QTest::qWait(30);
    };
    auto drag = [&](const QPoint &from, const QPoint &to) {
        for(const auto &p: {from, to}) {
            const auto *w = shell.childAt(v.mapTo(&shell, p));
            if(w != &v) log << "gizmo point " << p.x() << "," << p.y() << " in viewport " << v.width() << "x" << v.height()
                            << " covered by " << (w ? w->metaObject()->className() + QString(" ") + w->objectName() : QString("nothing")) << '\n';
        }
        check(v.rect().contains(from) && shell.childAt(v.mapTo(&shell, from)) == &v && v.rect().contains(to) && shell.childAt(v.mapTo(&shell, to)) == &v, "gizmo gesture endpoints exposed in viewport");
        QTest::mousePress(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, v.mapTo(&shell, from));
        QTest::mouseMove(shell.windowHandle(), v.mapTo(&shell, to), 80);
        QTest::mouseRelease(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, v.mapTo(&shell, to));
        QTest::qWait(50);
    };
    auto dialogButton = [&](const QString &name) {
        auto button = shell.commandDialog ? shell.commandDialog->findChild<QPushButton *>(name) : nullptr;
        check(button && button->isVisible() && button->isEnabled(), "production dialog button " + name);
        if (button)
            QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, button->mapTo(&shell, button->rect().center()));
        QTest::qWait(30);
    };
    QString why;
    check(shell.saveDesign(directory + "/before-gizmo.evfd", &why) && shell.designUndo.isClean(), "contact document saved clean before gizmo previews");
    select(box);
    v.fit();
    wait([&] { return !v.navigation.animating(); });
    view("front");
    QTest::qWait(50);
    tab("Modify");
    const auto contactBaseline = baseline();
    const double originPoint[] = {0, 0, 0};
    const double millimetrePoint[] = {0, 0, 0.001};
    QPointF originPixel;
    QPointF millimetrePixel;
    check(v.projectPoint(originPoint, &originPixel) && v.projectPoint(millimetrePoint, &millimetrePixel), "independent one millimetre Z projection");
    const auto pixelPerMillimetre = millimetrePixel - originPixel;
    const double expectedZ = QPointF::dotProduct(QPointF(0, -50), pixelPerMillimetre) / QPointF::dotProduct(pixelPerMillimetre, pixelPerMillimetre);
    log << "independent 50 px Move Z " << QString::number(expectedZ, 'g', 17) << " mm; scene bound tolerance 1e-9 m\n";
    for (bool accept : {false, true}) {
        click("design_moveButton");
        check(shell.commandDialog && shell.commandDialog->session().kind() == Fluid::CommandKind::Move, "Move control opens production dialog");
        auto start = v.designAxisPixel(2).toPoint();
        drag(start, start + QPoint(0, -50));
        auto field = shell.commandDialog ? shell.commandDialog->findChild<QLineEdit *>("commandField_dz") : nullptr;
        bool plain = false;
        const QString moveText = field ? field->text() : QString();
        const double z = moveText.toDouble(&plain);
        check(plain && z > 0 && std::fabs(z - expectedZ) < 1e-6, "Z arrow 50 px drag updates numeric dialog distance matching independent projection");
        previewPure(contactBaseline, "Move release");
        const auto bounds = boxZ();
        check(std::fabs(bounds.first - expectedZ * 0.001) < 1e-9 && std::fabs(bounds.second - (expectedZ + 1) * 0.001) < 1e-9, "Move preview independently translates box bottom and top by positive Z");
        if (!accept) {
            shell.grab().save(directory + "/move-preview.png");
            dialogButton("commandDialogCancel");
            restored(contactBaseline, "Move Cancel");
            continue;
        }
        auto movedExpected = expected;
        movedExpected.features[1].origin.z = moveText;
        key(Qt::Key_Return);
        check(!shell.commandDialog && !shell.designPreviewing && shell.designUndo.index() == contactBaseline.index + 1 && shell.designUndo.count() == contactBaseline.count + 1 && !shell.designUndo.isClean(), "Move Enter commits exactly one Undo and marks document modified");
        check(shell.design.serialize() == movedExpected.serialize(), "Move commit equals independent document with the measured numeric Z distance");
        key(Qt::Key_Z, Qt::ControlModifier);
        check(shell.design.serialize() == completed && shell.designUndo.index() == contactBaseline.index && shell.designUndo.isClean() && sceneSignature() == contactBaseline.scene, "Ctrl+Z undo accepted drag restores contact document and geometry byte-identical");
        key(Qt::Key_Y, Qt::ControlModifier);
        check(shell.design.serialize() == movedExpected.serialize() && shell.designUndo.index() == contactBaseline.index + 1 && std::fabs(boxZ().first - expectedZ * 0.001) < 1e-9, "Ctrl+Y redoes accepted Design drag and positive Z geometry");
        key(Qt::Key_Z, Qt::ControlModifier);
    }
    edit("designProperty_origin_z", "1/2");
    auto expressionExpected = expected;
    expressionExpected.features[1].origin.z = "1/2";
    check(shell.design.serialize() == expressionExpected.serialize(), "expression fixture equals independent document with literal 1/2 origin");
    check(shell.saveDesign(directory + "/before-expression.evfd", &why) && shell.designUndo.isClean(), "expression fixture saved clean");
    const auto expressionBaseline = baseline();
    auto start = v.designAxisPixel(2).toPoint();
    drag(start, start + QPoint(0, -50));
    check(!shell.commandDialog && unchanged(expressionBaseline) && sceneSignature() == expressionBaseline.scene && shell.statusBar()->currentMessage().contains("origin is an expression"), "no-dialog expression origin gizmo refused without document or scene edit");
    for (bool accept : {false, true}) {
        click("design_moveButton");
        start = v.designAxisPixel(2).toPoint();
        drag(start, start + QPoint(0, -50));
        auto field = shell.commandDialog ? shell.commandDialog->findChild<QLineEdit *>("commandField_dz") : nullptr;
        const QString delta = field ? field->text() : QString();
        check(field && std::fabs(delta.toDouble() - expectedZ) < 1e-6 && delta.toDouble() > 0, "expression-origin dialog gizmo changes positive Z distance");
        previewPure(expressionBaseline, "Expression Move release");
        check(std::fabs(boxZ().first - (0.5 + expectedZ) * 0.001) < 1e-9, "expression Move preview retains half millimetre origin plus independent Z displacement");
        if (!accept) {
            key(Qt::Key_Escape);
            restored(expressionBaseline, "Expression Move Escape");
            continue;
        }
        auto translatedExpression = expressionExpected;
        translatedExpression.features[1].origin.z = "(1/2)+(" + delta + ")";
        dialogButton("commandDialogOk");
        check(!shell.commandDialog && !shell.designPreviewing && shell.designUndo.index() == expressionBaseline.index + 1 && shell.designUndo.count() == expressionBaseline.count + 1 && shell.design.serialize() == translatedExpression.serialize(), "expression Move OK commits one Undo while preserving literal origin expression");
        shell.designUndo.undo();
        check(shell.design.serialize() == expressionBaseline.bytes && shell.designUndo.isClean(), "expression Move Undo restores original expression byte-identical and clean");
    }
    shell.designUndo.undo();
    check(!shell.commandDialog && shell.design.serialize() == completed && sceneSignature() == contactBaseline.scene, "all Move dialogs closed and independent contact baseline restored before save");
    const auto path=directory+"/roundtrip.evfd";
    check(shell.saveDesign(path,&why),"save .evfd");QFile saved(path);saved.open(QIODevice::ReadOnly);const auto savedBytes=saved.readAll();
    check(savedBytes==completed&&Shell::fileKind(path)==Shell::FileKind::FluidDesign,"saved bytes and content-based Files kind");
    check(shell.openDesign(path,&why)&&shell.design.serialize()==savedBytes,".evfd reload byte-identical");
    QFile workspace(directory+"/protected.evw");workspace.open(QIODevice::WriteOnly);const QByteArray protectedBytes="{\"kind\":\"evolver-gui-workspace\"}\n";workspace.write(protectedBytes);workspace.close();
    check(!shell.saveDesign(workspace.fileName(),&why)&&why.contains("GUI workspace"),"saving over .evw refused with kind explanation");workspace.open(QIODevice::ReadOnly);check(workspace.readAll()==protectedBytes,"refused overwrite keeps .evw bytes");
    tab("Fluid");
    QTest::qWait(30);
    auto scales=shell.findChild<QLabel *>("designScales");
    check(scales&&std::fabs(scales->property("bond").toDouble()-1)<1e-12,"Fluid panel Bond 1.0 at capillary-length L0");
    select(water);edit("designProperty_density","998200");scales=shell.findChild<QLabel *>("designScales");
    check(scales&&scales->text().contains("Bond number exceeds 100")&&scales->text().contains("Geometry Bond"),"typed density 998200 shows labelled geometry Bond unit warning");shell.designUndo.undo();
    select(box);
    tab("Modify");
    v.fit();
    wait([&] { return !v.navigation.animating(); });
    view("top");
    QTest::qWait(50);
    // The density edit was undone; save through the production path to clear its dirty indicator.
    why.clear();
    const bool savedRotationBaseline = shell.saveDesign(directory + "/before-rotate.evfd", &why);
    log << "Rotate baseline save " << savedRotationBaseline << "; clean " << shell.designUndo.isClean() << "; reason " << why << '\n';
    check(savedRotationBaseline && shell.designUndo.isClean(), "independent contact baseline clean before Rotate");
    const auto rotationBaseline = baseline();
    for (bool accept : {false, true}) {
        click("design_rotateButton");
        check(shell.commandDialog && shell.commandDialog->session().kind() == Fluid::CommandKind::Rotate, "Rotate control opens production dialog");
        auto degrees = shell.commandDialog ? shell.commandDialog->findChild<QLineEdit *>("commandField_degrees") : nullptr;
        check(degrees != nullptr, "Rotate dialog angle field available");
        if (degrees) {
            QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, degrees->mapTo(&shell, degrees->rect().center()));
            QTest::keyClick(shell.windowHandle(), Qt::Key_A, Qt::ControlModifier);
            QTest::keyClick(shell.windowHandle(), Qt::Key_0);
            QTest::qWait(30);
        }
        check(degrees && degrees->text() == "0", "Rotate starts from typed zero rather than default 90 degrees");
        double extent = 0;
        for (int i = 0; i < 3; ++i)
            extent = qMax(extent, v.designScene().high[i] - v.designScene().low[i]);
        const double radius = extent * 0.2;
        // D-238 Task 34: the same +90 degree quarter turn on the lower half of
        // the ring (225 to 315 degrees). Without the Author docks the window is
        // shorter, the fitted scene larger, and the upper half lies under the
        // Rotate dialog below the view cube.
        const double first[] = {-radius / std::sqrt(2.0), -radius / std::sqrt(2.0), 0};
        const double last[] = {radius / std::sqrt(2.0), -radius / std::sqrt(2.0), 0};
        QPointF firstPixel;
        QPointF lastPixel;
        check(v.projectPoint(first, &firstPixel) && v.projectPoint(last, &lastPixel), "independent quarter-turn Z ring endpoints project");
        drag(firstPixel.toPoint(), lastPixel.toPoint());
        previewPure(rotationBaseline, "Rotate release");
        auto dialog = shell.commandDialog;
        const QString angle = degrees ? degrees->text() : QString();
        const QString axisX = dialog ? dialog->session().value("axis_x") : QString();
        const QString axisY = dialog ? dialog->session().value("axis_y") : QString();
        const QString axisZ = dialog ? dialog->session().value("axis_z") : QString();
        log << "rotate preview undo index " << rotationBaseline.index << " -> " << shell.designUndo.index() << "; axis hit " << v.property("designGizmoAxis").toInt() << "; angle " << angle << "; axis Z " << axisZ << '\n';
        check(v.property("designGizmoAxis").toInt() == 2 && std::fabs(angle.toDouble() - 90) < 2 && std::fabs(axisX.toDouble()) < 1e-6 && std::fabs(axisY.toDouble()) < 1e-6 && axisZ.toDouble() > 0.99, "view-normal Z ring independently previews positive quarter turn within original 2 degree tolerance");
        if (!accept) {
            shell.grab().save(directory + "/rotate-preview.png");
            dialogButton("commandDialogCancel");
            restored(rotationBaseline, "Rotate Cancel");
            continue;
        }
        dialogButton("commandDialogOk");
        const auto rotatedFeature = shell.design.feature(box);
        check(!shell.commandDialog && !shell.designPreviewing && shell.designUndo.index() == rotationBaseline.index + 1 && shell.designUndo.count() == rotationBaseline.index + 1 && !shell.designUndo.isClean() && std::fabs(rotatedFeature->rotationDegrees.toDouble() - 90) < 2 && rotatedFeature->rotationAxis.z.toDouble() > 0.99, "Rotate OK commits one Undo and independent positive Z quarter turn");
        auto rotatedExpected = expected;
        rotatedExpected.features[1].rotationDegrees = angle;
        rotatedExpected.features[1].rotationAxis = {axisX, axisY, axisZ};
        check(shell.design.serialize() == rotatedExpected.serialize(), "Rotate commit changes only expected axis and angle in independent contact document");
        shell.designUndo.undo();
    }
    check(shell.design.serialize()==savedBytes,"rotate Undo restores saved design byte-identical");
    select(box);
    tab("Mesh");
    click("designPreviewMesh");
    auto diagnostic=shell.findChild<QLabel *>("designMeshDiagnostics");
    log<<"mesh diagnostics "<<(diagnostic?diagnostic->text():"missing")<<'\n';
    check(!v.designScene().meshTriangles.isEmpty()&&!v.designScene().meshLines.isEmpty()&&v.designScene().contactLines.size()>0,"Mesh preview overlays generated triangles and contact edges > 0");
    check(v.designScene().contactLines.size()==24&&v.designScene().contactLines.size()<v.designScene().meshLines.size(),"contact colour excludes one-sided guard edges (24 contact edges)");
    const auto image=v.grabFramebuffer();image.save(directory+"/design.png");
    log<<"OpenGL failure '"<<v.failure<<"'; frames "<<v.frames<<"; image "<<image.width()<<'x'<<image.height()<<'\n';
    check(!image.isNull()&&v.failure.isEmpty()&&v.frames>0,"design scene and mesh drawn by real OpenGL");
    // Every camera operation must remain local, including perspective and gestures.
    view("isometric");v.orbit(15,9);v.commitCamera();v.pan(5,6);v.commitCamera();v.zoomBy(1.2);v.commitCamera();v.homeView();wait([&]{return !v.navigation.animating();});
    v.findChild<QAction *>("viewport.perspective")->trigger();v.commitCamera();
    check(!v.property("cameraCommitRefused").toBool()&&v.commits==commits,"Design navigation never commits or shows refusal chip");
    check(shell.unsavedDocuments().isEmpty(),"saved Design has no unsaved-close warning");
    edit("design_meshLength","0.2");check(shell.unsavedDocuments().contains("the Design document")&&mode->itemText(2).contains('*'),"unsaved Design marks workspace and close protection");
    bool asked=false;shell.confirmDiscard=[&](const QString &text){asked=text.contains("Design document");return false;};shell.requestExit();shell.confirmDiscard={};
    check(asked&&!engine.finished,"close asks about unsaved Design and refusal preserves session");shell.designUndo.undo();
    mode->setCurrentIndex(0);check(!v.camera.differsFrom(engineCamera,0),"return to Explore restores engine camera");
    check(shell.historyRecords.size()==history&&v.commits==commits,"History unchanged: no Design engine command");
    const auto designFile=shell.designPath;
    auto changed=shell.design;
    changed.name="Saved before New";
    shell.applyDesignEdit(changed,"Rename before New");
    QTimer::singleShot(0,&shell,[] {
        if(auto box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            box->button(QMessageBox::Save)->click();
    });
    const bool replaced=shell.runDesignAction("design.new");
    QFile savedDesign(designFile);
    check(replaced && savedDesign.open(QIODevice::ReadOnly) && savedDesign.readAll().contains("Saved before New") &&
          shell.design.name!=changed.name,"Save writes the edited Design before New replaces it");
    log<<"Undo count "<<n<<"; mesh edges "<<v.designScene().meshLines.size()<<"; contact edges "<<v.designScene().contactLines.size()<<'\n';
    return passed?0:1;
}
