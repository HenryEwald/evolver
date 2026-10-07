#include "shell.h"
#include "engine.h"
#include "fluid/generator.h"
#include "fluid/templates.h"
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QLineF>
#include <QPushButton>
#include <QTabBar>
#include <QTableWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QWindow>
#include <QtTest/QTest>

// FM7.1: the template library is authored through the Design workspace's own
// controls (Create, Properties, Fluid, Mesh, Study, Sketch, Save), so every
// committed template is a document the workspace itself produces.
int authorFluidTemplates(Shell &shell,Engine &engine,const QString &directory)
{
    using namespace Fluid;QDir().mkpath(directory);QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));if(!file.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&file);bool passed=true;
    auto check=[&](bool ok,QString text){log<<(ok?"PASS ":"FAIL ")<<text.trimmed()<<'\n';log.flush();passed&=ok;return ok;};
    auto wait=[&](auto predicate,int limit=30000){QElapsedTimer t;t.start();while(!predicate()&&t.elapsed()<limit)QTest::qWait(20);return predicate();};
    check(wait([&]{return engine.ready&&!engine.busy();}),"real engine ready");
    check(shell.isVisible()&&shell.windowHandle()->isExposed(),"real window exposed");
    if(auto autosave=shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))autosave->setChecked(false);
    shell.findChild<QComboBox *>("workspaceMode")->setCurrentIndex(2);QTest::qWait(100);
    auto tabs=shell.findChild<QTabBar *>("designTabs");
    auto tab=[&](QString name){for(int i=0;i<tabs->count();++i)if(tabs->tabText(i)==name){tabs->setCurrentIndex(i);QTest::qWait(40);return true;}return false;};
    auto button=[&](QString name){auto b=shell.findChild<QAbstractButton *>(name);check(b&&b->isVisible(),"control "+name);if(b)QTest::mouseClick(b,Qt::LeftButton);QTest::qWait(60);return b!=nullptr;};
    auto edit=[&](QString name,QString value){auto e=shell.findChild<QLineEdit *>(name);if(!check(e!=nullptr,"field "+name))return;e->setText(value);QMetaObject::invokeMethod(e,"editingFinished",Qt::DirectConnection);QTest::qWait(40);};
    auto prop=[&](QString key,QString value){edit("designProperty_"+key,value);};
    auto activate=[&](QString name,int index){auto c=shell.findChild<QComboBox *>(name);if(!check(c&&index>=0&&index<c->count(),"combo "+name))return;c->setCurrentIndex(index);QMetaObject::invokeMethod(c,"activated",Qt::DirectConnection,Q_ARG(int,index));QTest::qWait(40);};
    auto select=[&](QString text){auto tree=shell.findChild<QTreeWidget *>("designTree");auto items=tree->findItems(text,Qt::MatchExactly|Qt::MatchRecursive);
        if(!check(!items.isEmpty(),"Browser item "+text))return;tree->setCurrentItem(items.first());QTest::qWait(80);};
    auto clearSelection=[&]{auto tree=shell.findChild<QTreeWidget *>("designTree");tree->setCurrentItem(nullptr);shell.designSelection.clear();shell.renderDesign();QTest::qWait(40);};
    auto fluidId=[&](QString name){for(const auto &f:shell.design.fluids)if(f.name==name)return f.id;check(false,"fluid "+name);return Id();};
    auto fresh=[&](QString name){auto a=shell.findChild<QAction *>("designFile_new");check(a!=nullptr,"New design action");if(a)a->trigger();QTest::qWait(60);clearSelection();prop("design_name",name);};
    auto parameter=[&](QString name,QString expression){tab("Modify");button("design_add_parameterButton");prop("name",name);select(name);prop("expression",expression);};
    // Create a feature with the Create toolbar and set its Properties.
    auto create=[&](int kind,QString name,QMap<QString,QString> dims){tab("Create");button("designCreate_"+QString::number(kind)+"Button");
        prop("name",name);select(name);for(auto it=dims.cbegin();it!=dims.cend();++it){const auto f=shell.design.feature(shell.designSelection);prop(f&&f->dims.contains(it.key())?"dim_"+it.key():it.key(),it.value());}};
    auto place=[&](QString name,QString x,QString y,QString z,QString ax="0",QString ay="0",QString az="1",QString degrees="0"){select(name);prop("origin_x",x);prop("origin_y",y);prop("origin_z",z);prop("axis_x",ax);prop("axis_y",ay);prop("axis_z",az);prop("angle",degrees);};
    auto role=[&](QString name,Role r){select(name);activate("designProperty_role",int(r));};
    auto fluidOf=[&](QString name,QString fluid){select(name);auto c=shell.findChild<QComboBox *>("designProperty_fluid");if(check(c!=nullptr,"fluid combo"))activate("designProperty_fluid",c->findText(fluid));};
    auto angle=[&](QString wall,QString fluid,QString degrees){select(wall);prop("theta_"+fluidId(fluid),degrees);};
    auto gravity=[&](bool on){tab("Fluid");auto g=shell.findChild<QCheckBox *>("designGravity");if(check(g!=nullptr,"gravity control")&&g->isChecked()!=on){g->click();QTest::qWait(60);}};
    auto mesh=[&](QString length){tab("Mesh");edit("design_meshLength",length);};
    auto study=[&](int refinements){tab("Study");edit("design_studyRefinements",QString::number(refinements));};
    auto library=[&](QString name){tab("Fluid");auto c=shell.findChild<QComboBox *>("designFluidLibrary");if(check(c&&c->findText(name)>=0,"library "+name))c->setCurrentIndex(c->findText(name));button("designAddLibraryFluid");};
    auto custom=[&](QString name,QString tension,QString density){tab("Fluid");button("designAddCustomFluid");auto table=shell.findChild<QTableWidget *>("designFluids");if(!check(table!=nullptr,"fluid table"))return;
        const int row=table->rowCount()-1;table->item(row,1)->setText(tension);table=shell.findChild<QTableWidget *>("designFluids");table->item(row,2)->setText(density);table=shell.findChild<QTableWidget *>("designFluids");table->item(row,0)->setText(name);QTest::qWait(40);};
    auto fluidCell=[&](QString fluid,int column,QString value){tab("Fluid");auto table=shell.findChild<QTableWidget *>("designFluids");for(int r=0;table&&r<table->rowCount();++r)if(table->item(r,0)->text()==fluid){table->item(r,column)->setText(value);QTest::qWait(40);return;}check(false,"fluid row "+fluid);};
    auto removeFluid=[&](QString fluid){tab("Fluid");auto table=shell.findChild<QTableWidget *>("designFluids");for(int r=0;table&&r<table->rowCount();++r)if(table->item(r,0)->text()==fluid){table->setCurrentCell(r,0);button("designRemoveFluid");return;}check(false,"fluid row "+fluid);};
    auto tension=[&](QString a,QString b,QString value){tab("Fluid");edit("design_interface_"+fluidId(a)+"_"+fluidId(b),value);};
    // Sketch helpers: production tools and clicks, then Fixed constraints with
    // parameter expressions so every sketch point follows the design parameters.
    auto tool=[&](QString name){button("sketchTool_"+name+"Button");};
    auto click=[&](QPointF p){auto pixel=shell.viewport->sketchPixel(p).toPoint();check(shell.viewport->rect().contains(pixel),QString("sketch click %1,%2 inside viewport").arg(p.x()).arg(p.y()));QTest::mouseClick(shell.viewport,Qt::LeftButton,Qt::NoModifier,pixel);QTest::qWait(60);};
    auto pointNear=[&](QPointF p){for(const auto &s:shell.design.sketches)if(s.id==shell.designSelection){for(auto q:s.points)if(std::hypot(q.x-p.x(),q.y-p.y())<1e-6)return q.id;for(auto q:s.points)log<<"  point "<<q.id<<' '<<q.x<<' '<<q.y<<'\n';}check(false,QString("sketch point at %1,%2").arg(p.x()).arg(p.y()));return -1;};
    // Look every point up before the first constraint: each solve moves free points.
    auto fixedId=[&](int id,QString expression){activate("sketchConstraintKind",int(ConstraintKind::Fixed));
        auto refs=shell.findChild<QLineEdit *>("sketchRefs");refs->setText(QString::number(id));auto dim=shell.findChild<QLineEdit *>("sketchDimension");dim->setText(expression);button("sketchAddConstraint");};
    auto fixAll=[&](QVector<QPair<QPointF,QString>> list){QVector<int> ids;for(auto &x:list)ids<<pointNear(x.first);for(int i=0;i<list.size();++i)fixedId(ids[i],list[i].second);};
    auto newSketch=[&](int plane,double extent){tab("Sketch");activate("sketchPlane",plane);button("sketchNew");QTest::qWait(400);
        const double pixelsPerUnit=0.8*qMin(shell.viewport->width(),shell.viewport->height())/(2*extent);log<<"viewport "<<shell.viewport->width()<<"x"<<shell.viewport->height()<<'\n';
        auto scale=[&]{return QLineF(shell.viewport->sketchPixel({0,0}),shell.viewport->sketchPixel({1,0})).length();};
        for(int i=0;i<4&&std::fabs(scale()/pixelsPerUnit-1)>0.05;++i){const double before=scale();shell.viewport->zoomBy(pixelsPerUnit/before);QTest::qWait(100);if(std::fabs(scale()-pixelsPerUnit)>std::fabs(before-pixelsPerUnit)){shell.viewport->zoomBy(before/pixelsPerUnit);shell.viewport->zoomBy(before/pixelsPerUnit);QTest::qWait(100);}}
        log<<"sketch pixels per unit "<<scale()<<'\n';QTest::qWait(300);};
    auto save=[&](QString name){study(shell.design.study.refinements);QString why;check(shell.saveDesign(out.filePath(name),&why),"saved "+name+" "+why);
        const auto s=generate(shell.design);check(s.errors.isEmpty(),name+" generates: "+(s.errors+s.warnings).join("; "));};
    const QString capRadius="(3*drop_volume/(pi*(2-3*cos(theta*pi/180)+cos(theta*pi/180)^3)))^(1/3)";

    // 1. Sessile drop on a plate.
    fresh("Sessile drop on a plate");parameter("drop_volume","4");parameter("theta","60");
    create(4,"Plate",{{"width","12"},{"depth","12"},{"thickness","1"}});
    create(3,"Drop",{{"radius",capRadius},{"contact_angle","theta"},{"target_volume","drop_volume"}});
    angle("Plate","Water","theta");mesh("0.25");study(2);save("01-sessile-drop.evfd");
    // 2. Pendant drop under a plate: plate and drop turned over, gravity -Z.
    fresh("Pendant drop under a plate");parameter("drop_volume","4");parameter("theta","90");
    create(4,"Plate",{{"width","12"},{"depth","12"},{"thickness","1"}});
    create(3,"Drop",{{"radius",capRadius},{"contact_angle","theta"},{"target_volume","drop_volume"}});
    place("Plate","0","0","0","1","0","0","180");place("Drop","0","0","0","1","0","0","180");
    angle("Plate","Water","theta");mesh("0.25");study(2);save("02-pendant-drop.evfd");
    // 3. Drop on an inclined plate, pinned by a support rim (D-163).
    fresh("Drop on an inclined plate");parameter("drop_volume","4");parameter("tilt","20");parameter("rim_radius","1.2");
    create(4,"Plate",{{"width","12"},{"depth","12"},{"thickness","1"}});
    create(3,"Drop",{{"radius","rim_radius"},{"contact_angle","90"},{"target_volume","drop_volume"}});
    create(6,"Support rim",{{"radius","rim_radius"}});
    for(auto name:{"Plate","Drop","Support rim"})place(name,"0","0","0","0","1","0","tilt");
    angle("Plate","Water","90");mesh("0.25");study(2);save("03-inclined-drop.evfd");
    // 4. Drop on a sphere, without gravity.
    fresh("Drop on a sphere");parameter("sphere_radius","2");parameter("base_radius","1");parameter("drop_volume","2");parameter("theta","90");
    create(2,"Sphere",{{"radius","sphere_radius"}});role("Sphere",Role::Wall);place("Sphere","0","0","-sqrt(sphere_radius^2-base_radius^2)");
    create(3,"Drop",{{"radius","base_radius"},{"contact_angle","90"},{"support_radius","sphere_radius"},{"target_volume","drop_volume"}});
    angle("Sphere","Water","theta");gravity(false);mesh("0.18");study(1);save("04-sphere-drop.evfd");
    // 5. Liquid bridge between parallel plates.
    fresh("Liquid bridge between parallel plates");parameter("bridge_radius","1");parameter("gap","2");parameter("theta","90");
    create(4,"Bottom plate",{{"width","8"},{"depth","8"},{"thickness","1"}});
    create(4,"Top plate",{{"width","8"},{"depth","8"},{"thickness","1"}});place("Top plate","0","0","gap","1","0","0","180");
    create(1,"Bridge",{{"radius","bridge_radius"},{"height","gap"}});
    angle("Bottom plate","Water","theta");angle("Top plate","Water","theta");mesh("0.2");study(1);save("05-plate-bridge.evfd");
    // 6. Liquid bridge between a rod end and a plate.
    fresh("Liquid bridge between a rod end and a plate");parameter("rod_radius","1.5");parameter("gap","1");parameter("bridge_radius","1");parameter("theta","60");
    create(4,"Plate",{{"width","8"},{"depth","8"},{"thickness","1"}});
    create(5,"Rod",{{"radius","rod_radius"},{"height","4"}});role("Rod",Role::Wall);place("Rod","0","0","gap");
    create(1,"Bridge",{{"radius","bridge_radius"},{"height","gap"}});
    angle("Plate","Water","theta");angle("Rod","Water","theta");mesh("0.2");study(1);save("06-rod-bridge.evfd");
    // 7. Liquid bridge between two spheres: a revolved profile of two
    // sphere arcs, the axis and the free neck line, without gravity.
    fresh("Liquid bridge between two spheres");parameter("sphere_radius","1");parameter("gap","0.2");parameter("neck","0.6");parameter("theta","45");
    newSketch(1,1.15);
    tool("Arc");click({0,-1.1});click({0.6,-0.3});click({0,-0.1});
    tool("Line");click({0,-0.1});click({0,0.1});
    tool("Arc");click({0,1.1});click({0,0.1});click({0.6,0.3});
    tool("Line");click({0.6,0.3});click({0.6,-0.3});
    shell.findChild<QCheckBox *>("sketchConstruction")->setChecked(true);tool("Line");click({0,-0.7});click({0,0.7});shell.findChild<QCheckBox *>("sketchConstruction")->setChecked(false);
    tool("Select");
    fixAll({{{0,-1.1},"0,-(sphere_radius+gap/2)"},{{0.6,-0.3},"neck,sqrt(sphere_radius^2-neck^2)-sphere_radius-gap/2"},{{0,-0.1},"0,-gap/2"},
        {{0,0.1},"0,gap/2"},{{0,1.1},"0,sphere_radius+gap/2"},{{0.6,0.3},"neck,sphere_radius+gap/2-sqrt(sphere_radius^2-neck^2)"},
        {{0,-0.7},"0,-(sphere_radius+gap/2)"},{{0,0.7},"0,sphere_radius+gap/2"}});
    button("sketchFinish");tab("Create");button("designCreate_10Button");prop("name","Bridge");
    create(2,"Lower sphere",{{"radius","sphere_radius"}});role("Lower sphere",Role::Wall);place("Lower sphere","0","0","-(sphere_radius+gap/2)");
    create(2,"Upper sphere",{{"radius","sphere_radius"}});role("Upper sphere",Role::Wall);place("Upper sphere","0","0","sphere_radius+gap/2");
    angle("Lower sphere","Water","theta");angle("Upper sphere","Water","theta");gravity(false);mesh("0.1");study(1);save("07-sphere-bridge.evfd");
    // 8. Solder column between pinned rings (fe/column.fe).
    fresh("Solder column between pinned rings");parameter("pad_radius","0.5");parameter("column_height","0.8");parameter("pad_shift","0.25");parameter("solder_volume","0.45");
    library("Solder Sn-Pb");removeFluid("Water");fluidCell("Air",2,"0");tab("Fluid");edit("design_gravityMagnitude","9.8");
    create(6,"Bottom pad",{{"radius","pad_radius"}});create(6,"Top pad",{{"radius","pad_radius"}});place("Top pad","0","pad_shift","column_height");
    create(1,"Column",{{"radius","pad_radius"},{"height","column_height"},{"top_shift_y","pad_shift"},{"target_volume","solder_volume"}});fluidOf("Column","Solder Sn-Pb");
    mesh("0.12");study(2);save("08-solder-column.evfd");
    // 9. Liquid ring in a cylindrical tank (fe/tankex.fe): tank radius one
    // capillary length, axis +Y, floor y = 0, floor loop radius sqrt(1/2) and
    // wall loop height 1/2 in tank radii, volume 0.6, 45 degrees, gravity -Z.
    fresh("Liquid ring in a cylindrical tank");parameter("tank_radius","1000*sqrt(0.07275/((998.21-1.204)*9.80665))");parameter("ring_volume","0.6*tank_radius^3");parameter("theta","45");
    newSketch(0,2.8);
    tool("Polyline");click({1.9,0});click({2.7,0});click({2.7,1.4});click({1.9,0});
    shell.findChild<QCheckBox *>("sketchConstruction")->setChecked(true);tool("Line");click({0,0});click({0,2.7});shell.findChild<QCheckBox *>("sketchConstruction")->setChecked(false);
    tool("Select");
    fixAll({{{1.9,0},"tank_radius*sqrt(0.5),0"},{{2.7,0},"tank_radius,0"},{{2.7,1.4},"tank_radius,tank_radius/2"},{{0,0},"0,0"},{{0,2.7},"0,tank_radius"}});
    button("sketchFinish");tab("Create");button("designCreate_10Button");prop("name","Ring liquid");select("Ring liquid");prop("target_volume","ring_volume");
    create(7,"Tank",{{"radius","tank_radius"},{"height","2*tank_radius"},{"wall","0.1*tank_radius"}});place("Tank","0","0","0","1","0","0","-90");
    select("Tank");if(auto convex=shell.findChild<QCheckBox *>("designWallConvex"))if(!convex->isChecked()){convex->click();QTest::qWait(60);}
    angle("Tank","Water","theta");mesh("0.39");study(1);save("09-tank-ring.evfd");
    // 10. Two-layer liquid in a box tank: oil on water on the tank floor,
    // clear of the side walls (corner contact lines are outside v1, D-172).
    fresh("Two-layer liquid in a box tank");parameter("layer_radius","1.5");parameter("water_depth","1");parameter("oil_depth","1");
    custom("Light oil","30","850");
    create(8,"Tank",{{"width","8"},{"depth","8"},{"height","4"},{"wall","0.5"}});
    create(1,"Water layer",{{"radius","layer_radius"},{"height","water_depth"}});
    create(1,"Oil layer",{{"radius","layer_radius"},{"height","oil_depth"}});place("Oil layer","0","0","water_depth");fluidOf("Oil layer","Light oil");
    tension("Water","Light oil","50");angle("Tank","Water","60");angle("Tank","Light oil","60");mesh("0.25");study(1);save("10-two-layer.evfd");
    // 11. Gas bubble in a liquid drop, without gravity.
    fresh("Gas bubble in a liquid drop");parameter("drop_radius","1");parameter("bubble_radius","0.3");
    custom("Air bubble","72.75","1.204");
    create(2,"Drop",{{"radius","drop_radius"}});create(2,"Bubble",{{"radius","bubble_radius"}});role("Bubble",Role::Gas);fluidOf("Bubble","Air bubble");
    tension("Water","Air bubble","72.75");gravity(false);mesh("0.12");study(1);save("11-bubble-in-drop.evfd");
    // 12. Double bubble: two gas bodies sharing a film. Each bubble starts as a
    // spherical cap on the shared disk with its own volume.
    fresh("Double bubble");parameter("large_volume","1");parameter("small_volume","0.6");parameter("film_radius","0.55");
    parameter("large_height","2*film_radius*sinh(asinh(3*large_volume/(pi*film_radius^3))/3)");parameter("small_height","2*film_radius*sinh(asinh(3*small_volume/(pi*film_radius^3))/3)");
    custom("Air A","50","1.204");custom("Air B","50","1.204");removeFluid("Water");
    create(3,"Large bubble",{{"radius","(film_radius^2+large_height^2)/(2*large_height)"},{"contact_angle","2*atan(large_height/film_radius)*180/pi"},{"target_volume","large_volume"}});
    create(3,"Small bubble",{{"radius","(film_radius^2+small_height^2)/(2*small_height)"},{"contact_angle","2*atan(small_height/film_radius)*180/pi"},{"target_volume","small_volume"}});
    role("Large bubble",Role::Gas);fluidOf("Large bubble","Air A");role("Small bubble",Role::Gas);fluidOf("Small bubble","Air B");
    place("Large bubble","0","0","0","0","1","0","90");place("Small bubble","0","0","0","0","1","0","-90");
    tension("Air A","Air B","50");gravity(false);mesh("0.2");study(1);save("12-double-bubble.evfd");

    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}
