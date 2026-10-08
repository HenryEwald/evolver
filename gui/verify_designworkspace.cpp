#include "shell.h"
#include "ribbon.h"
#include "engine.h"
#include "authoring/editordocument.h"
#include "fluid/vecmath.h"
#include <QApplication>
#include <QAction>
#include <QComboBox>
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
    const int history=shell.historyRecords.size(),commits=v.commits;
    const auto engineCamera=v.camera;
    const auto author=shell.authorDocument->model().toJson();
    const auto empty=shell.design.serialize();const auto initial=shell.design;
    auto mode=shell.findChild<QComboBox *>("workspaceMode");check(mode&&mode->count()==3,"three workspace modes");if(!mode)return 1;
    mode->setCurrentIndex(2);QTest::qWait(100);
    const auto browser = shell.findChild<QWidget *>("designBrowser");
    check(shell.designMode&&v.cameraMode==CameraMode::Local&&browser&&browser->isVisible()&&shell.propertiesDock->isVisible(),"Design Browser and Properties with local camera");
    auto tabs = shell.findChild<QTabBar *>("designRibbonTabs");
    QStringList tabNames;
    if (tabs)
        for (int i = 0; i < tabs->count(); ++i)
            tabNames.append(tabs->tabText(i));
    check(shell.ribbon && tabNames == QStringList{"DESIGN", "FLUID", "MESH", "STUDY", "RESULTS"} &&
          shell.designFluidDock && shell.designMeshDock && shell.designStudyDock && shell.designResultsDock,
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
    auto expected=initial;Fluid::Feature ep;ep.id=plate;ep.name="Plate 1";ep.kind=Fluid::FeatureKind::Plate;ep.role=Fluid::Role::Wall;ep.fluid=water;ep.dims={{"width","4"},{"depth","4"},{"thickness","0.10000000000000001"}};
    Fluid::Feature eb;eb.id=box;eb.name="Box 2";eb.fluid=water;eb.dims={{"width","1"},{"depth","1"},{"height","1"}};
    expected.features={ep,eb};expected.angles={{water,plate,"60"}};
    check(masked(shell.design.toJson())==masked(expected.toJson()),"document JSON equals independent expected object (ids masked)");
    QFile expectedFile(directory+"/expected.json");if(expectedFile.open(QIODevice::WriteOnly))expectedFile.write(QJsonDocument(masked(expected.toJson())).toJson());
    QFile actualFile(directory+"/actual.json");if(actualFile.open(QIODevice::WriteOnly))actualFile.write(QJsonDocument(masked(shell.design.toJson())).toJson());
    const auto completed=shell.design.serialize();int n=0;while(shell.designUndo.canUndo()){shell.designUndo.undo();++n;}
    check(n>0&&shell.design.serialize()==empty,"Design Undo xN restores empty document byte-identical");
    while(shell.designUndo.canRedo())shell.designUndo.redo();
    check(shell.design.serialize()==completed,"Design Redo xN restores completed document byte-identical");
    check(shell.authorDocument->model().toJson()==author,"Author document and Undo independent");
    select(box);
    view("front");
    tab("Modify");
    click("design_moveButton");
    auto start=v.designAxisPixel(2).toPoint();auto end=start+QPoint(0,-50);const int beforeDrag=shell.designUndo.count();
    QTest::mousePress(&v,Qt::LeftButton,Qt::NoModifier,start);QMouseEvent move(QEvent::MouseMove,end,v.mapToGlobal(end),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&v,&move);QTest::mouseRelease(&v,Qt::LeftButton,Qt::NoModifier,end);QTest::qWait(30);
    bool plain=false;const double z=shell.design.feature(box)->origin.z.toDouble(&plain);
    check(shell.designUndo.count()==beforeDrag+1&&plain&&z>0,"Z arrow 50 px drag adds one undo and plain numeric origin");
    shell.activateWindow();
    wait([&] { return shell.isActiveWindow(); }, 1000);
    v.setFocus();
    QTest::qWait(20);
    QTest::keyClick(&v,Qt::Key_Z,Qt::ControlModifier);
    QTest::qWait(20);
    check(shell.design.serialize()==completed,"Ctrl+Z undo drag restores contact geometry byte-identical");
    QTest::keyClick(&v,Qt::Key_Y,Qt::ControlModifier);QTest::qWait(20);check(shell.design.feature(box)->origin.z==QString::number(z,'g',17),"Ctrl+Y redoes Design drag");shell.designUndo.undo();
    edit("designProperty_origin_z","1/2");const auto expressionBytes=shell.design.serialize();const int expressionCount=shell.designUndo.count();
    start=v.designAxisPixel(2).toPoint();end=start+QPoint(0,-50);QTest::mousePress(&v,Qt::LeftButton,Qt::NoModifier,start);
    QMouseEvent refusedMove(QEvent::MouseMove,end,v.mapToGlobal(end),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&v,&refusedMove);QTest::mouseRelease(&v,Qt::LeftButton,Qt::NoModifier,end);
    check(shell.design.serialize()==expressionBytes&&shell.designUndo.count()==expressionCount&&shell.statusBar()->currentMessage().contains("origin is an expression"),"expression origin gizmo refused without document edit");shell.designUndo.undo();
    QString why;const auto path=directory+"/roundtrip.evfd";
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
    click("design_rotateButton");
    view("top");
    double extent=0;for(int i=0;i<3;++i)extent=qMax(extent,v.designScene().high[i]-v.designScene().low[i]);const double radius=extent*0.2;
    const double first[]={radius/std::sqrt(2.0),radius/std::sqrt(2.0),0},last[]={-radius/std::sqrt(2.0),radius/std::sqrt(2.0),0};QPointF firstPixel,lastPixel;v.projectPoint(first,&firstPixel);v.projectPoint(last,&lastPixel);
    const int beforeRotate=shell.designUndo.index();QTest::mousePress(&v,Qt::LeftButton,Qt::NoModifier,firstPixel.toPoint());
    QMouseEvent rotate(QEvent::MouseMove,lastPixel,v.mapToGlobal(lastPixel.toPoint()),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&v,&rotate);QTest::mouseRelease(&v,Qt::LeftButton,Qt::NoModifier,lastPixel.toPoint());
    const auto rotatedFeature=shell.design.feature(box);
    log<<"rotate undo index "<<beforeRotate<<" -> "<<shell.designUndo.index()<<"; axis hit "<<v.property("designGizmoAxis").toInt()<<"; angle "<<rotatedFeature->rotationDegrees<<"; axis "<<rotatedFeature->rotationAxis.x<<','<<rotatedFeature->rotationAxis.y<<','<<rotatedFeature->rotationAxis.z<<'\n';
    check(shell.designUndo.index()==beforeRotate+1&&std::fabs(shell.design.feature(box)->rotationDegrees.toDouble()-90)<2&&std::fabs(shell.design.feature(box)->rotationAxis.z.toDouble())>0.99,"view-normal Z rotate ring produces one undo and a quarter turn");shell.designUndo.undo();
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
    log<<"Undo count "<<n<<"; mesh edges "<<v.designScene().meshLines.size()<<"; contact edges "<<v.designScene().contactLines.size()<<'\n';
    return passed?0:1;
}
