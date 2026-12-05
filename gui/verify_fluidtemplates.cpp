#include "verify_workspacecommon.h"
#include "shell.h"
#include "ide/programrunner.h"
#include "ribbon.h"
#include "engine.h"
#include "fluid/designcommandmodel.h"
#include "fluid/generator.h"
#include "fluid/sketchcontroller.h"
#include "fluid/sketchgeom.h"
#include "fluid/templates.h"
#include "fluid/zerovanegen.h"
#include "fluid/checksmodel.h"
#include "fluid/fluidshape.h"
#include "fluid/prismwall.h"
#include <cmath>
#include "authoring/validation.h"
#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QLineF>
#include <QPushButton>
#include <QSpinBox>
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
    WorkspaceEvidence::selector(shell)->setCurrentIndex(2);QTest::qWait(100);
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
    auto button=[&](QString name){auto b=shell.findChild<QAbstractButton *>(name);check(b&&b->isVisible(),"control "+name);if(b)QTest::mouseClick(b,Qt::LeftButton);QTest::qWait(60);return b!=nullptr;};
    auto edit=[&](QString name,QString value){auto e=shell.findChild<QLineEdit *>(name);if(!check(e!=nullptr,"field "+name))return;e->setText(value);QMetaObject::invokeMethod(e,"editingFinished",Qt::DirectConnection);QTest::qWait(40);};
    auto prop=[&](QString key,QString value){edit("designProperty_"+key,value);};
    auto activate=[&](QString name,int index){auto c=shell.findChild<QComboBox *>(name);if(!check(c&&index>=0&&index<c->count(),"combo "+name))return;c->setCurrentIndex(index);QMetaObject::invokeMethod(c,"activated",Qt::DirectConnection,Q_ARG(int,index));QTest::qWait(40);};
    auto select=[&](QString text){auto tree=shell.findChild<QTreeWidget *>("designTree");auto items=tree->findItems(text,Qt::MatchExactly|Qt::MatchRecursive);
        if(!check(!items.isEmpty(),"Browser item "+text))return;tree->setCurrentItem(items.first());QTest::qWait(80);};
    auto clearSelection=[&]{auto tree=shell.findChild<QTreeWidget *>("designTree");tree->setCurrentItem(nullptr);shell.designSelection.clear();shell.renderDesign();QTest::qWait(40);};
    auto fluidId=[&](QString name){for(const auto &f:shell.design.fluids)if(f.name==name)return f.id;check(false,"fluid "+name);return Id();};
    auto fresh=[&](QString name){auto a=shell.findChild<QAction *>("designFile_new");check(a!=nullptr,"New design action");if(a)a->trigger();QTest::qWait(60);clearSelection();prop("design_name",name);};
    auto ribbonButton = [&](QString id, QString name) {
        auto b = shell.ribbon->button(id);
        check(b && b->isVisible(), "control " + name);
        if (b)
            QTest::mouseClick(b, Qt::LeftButton);
        QTest::qWait(60);
        return b != nullptr;
    };
    // R5 command model: the same commandFields/applyCommand the Create dialogs use,
    // committed as one Design edit (Shell::applyDesignEdit), so no design JSON is written here.
    auto command = [&](CommandKind kind, QMap<QString, QString> values, CommandContext context, QString name) {
        QString why;
        const auto fields = commandFields(kind, shell.design, context);
        for (auto it = values.cbegin(); it != values.cend(); ++it) {
            bool known = false;
            for (const auto &f : fields)
                known |= f.key == it.key();
            check(known, name + " command field " + it.key());
        }
        const auto after = applyCommand(shell.design, kind, values, context, &why);
        check(after.has_value(), name + " command " + commandLabel(kind) + " " + why);
        if (after) {
            shell.applyDesignEdit(*after, commandLabel(kind));
            QTest::qWait(60);
        }
        return after.has_value();
    };
    auto parameter = [&](QString name, QString expression) {
        tab("Modify");
        ribbonButton("design.add_parameter", "design_add_parameterButton");
        prop("name", name);
        select(name);
        // D-251: the selected parameter's Expression field is named for the parameter.
        edit("designParameter_" + name, expression);
    };
    // Create a feature with the command model, then set the properties the
    // command does not carry (target volume, support radius, optional dims).
    auto create = [&](int kind, QString name, QMap<QString, QString> dims) {
        static const CommandKind kinds[] = {CommandKind::Box, CommandKind::Cylinder, CommandKind::Sphere, CommandKind::SphericalCap, CommandKind::Plate,
            CommandKind::Rod, CommandKind::Ring, CommandKind::CylinderTank, CommandKind::BoxTank};
        const CommandKind commandKind = kinds[kind];
        QMap<QString, QString> values{{"name", name}};
        QMap<QString, QString> extras;
        const auto fields = commandFields(commandKind, shell.design, {});
        for (auto it = dims.cbegin(); it != dims.cend(); ++it) {
            bool known = false;
            for (const auto &f : fields)
                known |= f.key == it.key();
            (known ? values : extras)[it.key()] = it.value();
        }
        command(commandKind, values, {}, name);
        select(name);
        for (auto it = extras.cbegin(); it != extras.cend(); ++it)
            prop(it.key(), it.value());
    };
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
    // Sketch helpers: the SketchController the canvas uses, driven with the same
    // press/release/key/input calls the viewport makes, in sketch units. Driving
    // dimensions with parameter expressions pin every point to the design parameters.
    SketchController *sc = nullptr;
    auto sync = [&] {
        sc->setPixelsPerUnit(shell.viewport->sketchPixelsPerUnit());
    };
    auto tool = [&](SketchTool t) {
        sync();
        sc->setTool(t);
    };
    auto click = [&](QPointF p) {
        sync();
        sc->move(p, {});
        sc->press(p, {});
        sc->release(p, {});
        QTest::qWait(10);
    };
    auto escape = [&] {
        sc->key(Qt::Key_Escape, {});
    };
    auto dimension = [&](QPointF a, QPointF b, QPointF label, QString expression) {
        const auto before = sc->sketch().constraints.size();
        tool(SketchTool::Dimension);
        click(a);
        click(b);
        click(label);
        const bool typed = sc->setInput(0, expression);
        sc->key(Qt::Key_Return, {});
        const bool added = typed && sc->sketch().constraints.size() == before + 1;
        // The solver refuses a dimension the profile already determines (redundant); the
        // sketchState check below still requires the whole sketch fully constrained.
        log << (added ? "dimension " : "NOTE dimension refused, already determined: ") << expression << " between "
            << a.x() << ',' << a.y() << " and " << b.x() << ',' << b.y() << '\n';
        if (!added)
            escape();
    };
    // Horizontal and vertical distances from the sketch origin to p.
    auto pin = [&](QPointF p, QString x, QString y, double offset) {
        if (!x.isEmpty())
            dimension({0, 0}, p, {p.x() / 2, qMax(0.0, p.y()) + offset}, x);
        if (!y.isEmpty())
            dimension({0, 0}, p, {qMax(0.0, p.x()) + offset, p.y() / 2}, y);
    };
    auto newSketch = [&](SketchPlane plane, double extent) {
        shell.finishSketch();
        check(shell.newSketch(plane, "0"), "new sketch");
        QTest::qWait(400);
        sc = shell.sketchController.get();
        const double pixelsPerUnit = 0.8 * qMin(shell.viewport->width(), shell.viewport->height()) / (2 * extent);
        auto scale = [&] {
            return QLineF(shell.viewport->sketchPixel({0, 0}), shell.viewport->sketchPixel({1, 0})).length();
        };
        for (int i = 0; i < 4 && std::fabs(scale() / pixelsPerUnit - 1) > 0.05; ++i) {
            const double before = scale();
            shell.viewport->zoomBy(pixelsPerUnit / before);
            QTest::qWait(100);
            if (std::fabs(scale() - pixelsPerUnit) > std::fabs(before - pixelsPerUnit)) {
                shell.viewport->zoomBy(before / pixelsPerUnit);
                shell.viewport->zoomBy(before / pixelsPerUnit);
                QTest::qWait(100);
            }
        }
        SnapSettings snaps;
        snaps.grid = false;
        sc->setSnapSettings(snaps);
        sync();
        log << "sketch pixels per unit " << scale() << '\n';
        QTest::qWait(300);
    };
    auto sketchState = [&](QString name) {
        const auto &result = sc->status();
        log << name << " sketch status " << int(result.status) << " freedoms " << result.freedoms << " residual " << result.residual << '\n';
        check(result.status == SketchStatus::FullyConstrained && danglingReferences(sc->sketch()).isEmpty(),
              name + " sketch fully constrained with no dangling reference");
    };
    // Finish the sketch and revolve it with the Revolve command: about the sketch's construction
    // line when it has one, otherwise about the design axis "Spin".
    auto revolveSketch=[&](QString name,QMap<QString,QString> values,bool open){
        CommandContext context;
        context.sketch=sc->sketch().id;
        context.profileIndex=0;
        context.profileOpen=open;
        for(const auto &e:sc->sketch().entities)
            if(e.construction)
                context.axisEntity=e.id;
        if(context.axisEntity<0){
            context.axisRef=shell.design.axes.value(0).id;
            values["axis"]="Spin";
        }
        shell.finishSketch();
        values["name"]=name;
        command(CommandKind::Revolve,values,context,name);
        select(name);};
    auto fixRings=[&]{
        for(auto name:{"Lower ring","Upper ring"}){
            select(name);
            auto fixed=shell.findChild<QCheckBox *>("designBoundaryFixed");
            if(check(fixed!=nullptr,QString("fixed flag of ")+name)&&!fixed->isChecked()){
                fixed->click();
                QTest::qWait(60);
            }
        }};
    auto save=[&](QString name){study(shell.design.study.refinements);QString why;check(shell.saveDesign(out.filePath(name),&why),"saved "+name+" "+why);
        const auto s=generate(shell.design);check(s.errors.isEmpty(),name+" generates: "+(s.errors+s.warnings).join("; "));};
    auto authorZeroVanes=[&] {
        shell.setMinimumSize(1600,960);shell.resize(1600,960);
        if(shell.propertiesDock){shell.propertiesDock->show();shell.propertiesDock->raise();}
        fresh("Zero-thickness vane tank");
        for(const auto &p:QVector<QPair<QString,QString>>{{"RD","1"},{"L","1.2"},{"dome_aspect","0.5"},
            {"vane_extent","1.3"},{"tip_radius","0.15"},{"window_top","0.95"},
            {"gas_outer","0.9"},{"gas_inner","0.3"},{"fill_fraction","0.8"},{"Bo_input","0.3"}})parameter(p.first,p.second);
        tab("Fluid");activate("designUnitSystem",1);edit("designLengthScale","RD");
        fluidCell("Air",2,"1");fluidCell("Air",3,"Dimensionless liquid normalization");fluidCell("Air",0,"Liquid");
        fluidCell("Water",1,"1");fluidCell("Water",2,"0");fluidCell("Water",3,"Dimensionless gas normalization");fluidCell("Water",0,"Gas");
        gravity(true);edit("designBondNumber","Bo_input");activate("designGravityPreset",3);
        edit("design_gx","0");edit("design_gy","1");edit("design_gz","0");
        command(CommandKind::DomedTank,{{"name","Tank"},{"radius","RD"},{"length","L"},
            {"low_aspect","dome_aspect"},{"high_aspect","dome_aspect"},{"wall","0.05*RD"}},{},"Tank");
        auto selectId=[&](const Id &id) {
            auto tree=shell.findChild<QTreeWidget *>("designTree");
            for(QTreeWidgetItemIterator it(tree);tree&&*it;++it)if((*it)->data(0,Qt::UserRole).toString()==id){tree->setCurrentItem(*it);QTest::qWait(80);return true;}
            return check(false,"Browser identity "+id);
        };
        const QVector<QPointF> outline{{0,-1.3},{1.3,-1.3},{1.3,-.6},{.15,-.6},{.15,.95},{1.3,.95},{1.3,1.3},{0,1.3}};
        newSketch(SketchPlane::XZ,1.4);tool(SketchTool::Line);
        for(auto p:outline)click(p);click(outline[0]);escape();
        for(auto p:outline) {
            const auto x=p.x()==0?QString("0"):p.x()<.2?QString("tip_radius*RD"):QString("vane_extent*RD");
            const auto y=std::fabs(p.y())>1?QString("vane_extent*RD"):p.y()<0?QString("L/2"):QString("window_top*RD");
            pin(p,x,y,.12);
        }
        tool(SketchTool::Select);sketchState("zero vane outline");const auto vaneSketch=sc->sketch().id;shell.finishSketch();
        tab("Modify");selectId(vaneSketch);ribbonButton("design.role_obstacle","Obstacle from vane sketch");
        Id obstacle;for(const auto &f:shell.design.features)if(f.role==Role::Obstacle)obstacle=f.id;
        if(obstacle.isEmpty()){check(false,"Obstacle created");return;}
        selectId(obstacle);prop("name","Vanes");select("Vanes");activate("designObstacleThickness",1);
        auto copies=shell.findChild<QSpinBox *>("designObstacleCopies");
        if(!check(copies!=nullptr,"Copies control"))return;
        copies->setValue(4);QMetaObject::invokeMethod(copies,"editingFinished",Qt::DirectConnection);QTest::qWait(80);
        newSketch(SketchPlane::XY,1.2);
        for(double radius:{.9,.3}) {
            const QVector<QPointF> loop{{radius,0},{0,radius},{-radius,0},{0,-radius}};
            tool(SketchTool::Line);for(auto p:loop)click(p);click(loop[0]);escape();
            for(auto p:loop)pin(p,p.x()==0?QString("0"):radius>.5?QString("gas_outer*RD"):QString("gas_inner*RD"),
                p.y()==0?QString("0"):radius>.5?QString("gas_outer*RD"):QString("gas_inner*RD"),.1);
        }
        tool(SketchTool::Select);sketchState("Gas annulus");CommandContext context;context.sketch=sc->sketch().id;shell.finishSketch();
        command(CommandKind::Extrude,{{"name","Gas"},{"role","Gas"},{"fluid","Gas"},
            {"extent","Liquid fill fraction"},{"distance","fill_fraction"},{"symmetric","true"}},context,"Gas");
        angle("Tank","Gas","0");mesh("0.25");study(3);
        shell.showSweepDialog();QTest::qWait(100);auto dialog=shell.findChild<QDialog *>("designSweepDialog");
        if(!check(dialog!=nullptr,"Configure Sweep opens"))return;
        for(const auto &p:QVector<QPair<QString,QString>>{{"designSweepFrom","0.8"},{"designSweepTo","0.2"},
            {"designSweepStep","0.05"},{"designSweepPushBond","0.1"}})dialog->findChild<QLineEdit *>(p.first)->setText(p.second);
        dialog->findChild<QSpinBox *>("designSweepIterations")->setValue(2000);
        dialog->findChild<QSpinBox *>("designSweepPushSteps")->setValue(30);
        auto pushes=dialog->findChild<QListWidget *>("designSweepPushes");
        for(int i=1;i<pushes->count();++i)pushes->item(i)->setCheckState(pushes->item(i)->text()=="+x"?Qt::Checked:Qt::Unchecked);
        auto shapes=dialog->findChild<QListWidget *>("designSweepStartingShapes");
        check(shapes&&shapes->count()==4,"W1-W4 offered by default");
        if(shapes)for(int i=0;i<shapes->count();++i)shapes->item(i)->setCheckState(Qt::Checked);
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();QTest::qWait(100);
        if(!check(!shell.findChild<QDialog *>("designSweepDialog"),"Configure Sweep accepted"))return;
        const auto layout=zeroVaneLayout(shell.design);
        if(!check(layout.errors.isEmpty(),"template15 layout: "+layout.errors.join("; ")))return;
        check(layout.set.count==4&&layout.summary.euler==0&&layout.summary.crossings==4,"template15 ring class start");
        check(std::fabs(layout.set.window.s0-.15)<1e-9&&std::fabs(layout.set.window.t0+.6)<1e-9&&std::fabs(layout.set.window.t1-.95)<1e-9,"template15 homework window");
        save("15-zero-vane-tank.fe");
    };
    // Task 45: templates 16 and 17, the channel templates (plan CC9). The
    // dimensioned profile, Tube wall and starting shapes go in as one design
    // edit; the document then saves through the production route.
    auto authorChannel=[&](bool ellipse) {
        fresh(ellipse?"Elliptic tube":"Flattened tube");
        auto d=shell.design;d.gravity.enabled=false;
        const QString waterId=d.fluids.size()>1?d.fluids[1].id:Id();
        auto param=[&](QString name,QString expression,bool runtime=false){d.parameters.append({Authoring::newAuthorId(),name,expression,runtime});};
        Sketch s;s.id=Authoring::newAuthorId();s.name="Tube profile";
        auto entity=[&](EntityKind kind,int a,int b,int centre,double radius){SketchEntity e{};e.id=int(s.entities.size());e.kind=kind;e.a=a;e.b=b;e.centre=centre;e.radius=radius;s.entities<<e;};
        auto fix=[&](int point,QString x,QString y){s.constraints.append({int(s.constraints.size()),ConstraintKind::Fixed,{point},x+","+y});};
        if(ellipse) {
            param("AR","2");param("a","pi/(2*ellipticE(1-1/AR^2))");param("b","a/AR");
            const double m=1-1/4.0,a=M_PI/(2*std::comp_ellint_2(std::sqrt(m))),b=a/2;
            s.points={{0,0,0},{1,a,0}};entity(EntityKind::Ellipse,1,-1,0,b);
            fix(0,"0","0");fix(1,"a","0");s.constraints.append({int(s.constraints.size()),ConstraintKind::Radius,{0},"b"});
        } else {
            param("AR","1.5");param("RE","pi/(2*(AR-1)+pi)");param("LF","(pi - pi*RE)/2");
            const double re=M_PI/(2*0.5+M_PI),lf=(M_PI-M_PI*re)/2;
            s.points={{0,-lf,0},{1,lf,0},{2,-lf,-re},{3,lf,-re},{4,lf,re},{5,-lf,re}};
            entity(EntityKind::Line,2,3,-1,0);entity(EntityKind::Arc,3,4,1,re);entity(EntityKind::Line,4,5,-1,0);entity(EntityKind::Arc,5,2,0,re);
            fix(0,"-LF","0");fix(1,"LF","0");fix(2,"-LF","-RE");fix(3,"LF","-RE");fix(4,"LF","RE");fix(5,"-LF","RE");
        }
        param("th","30",true);
        d.sketches={s};
        Feature wall;wall.id=Authoring::newAuthorId();wall.name="Tube";wall.kind=FeatureKind::Extrude;wall.role=Role::Wall;wall.sketch=s.id;wall.distance="4";
        wall.dims={{"tube","inside"},{"extent","infinite"}};if(ellipse)wall.dims["gap_constant"]="1";
        d.features={wall};d.angles={{waterId,wall.id,"th"}};
        d.reportScales={"sqrt(area_tube_profile/pi)",QString::fromUtf8("√(A/π)")};
        auto shape=[&](QString name,QString kind,QString volume,bool suppressed,QMap<QString,QString> extra={}){
            Feature f;f.id=Authoring::newAuthorId();f.name=name;f.kind=FeatureKind::FluidShape;f.role=Role::Liquid;f.fluid=waterId;f.suppressed=suppressed;
            f.dims={{"host",wall.id},{"shape",kind}};if(!volume.isEmpty()){f.dims["volume"]=volume;f.dims["volume_mode"]="normalized";}
            for(auto i=extra.cbegin();i!=extra.cend();++i)f.dims[i.key()]=i.value();d.features.append(f);return f.id;};
        // The patch under an anchor comes from the evaluated profile, so a renamed or reordered profile cannot misplace a shape.
        const auto profile=fluidShapeHost(d,[&]{Feature probe;probe.dims["host"]=wall.id;return probe;}(),nullptr);
        if(!check(profile.has_value(),"Tube wall profile evaluates"))return;
        auto anchorOn=[&](QString patch){for(double sf:{0.0,0.25,0.5,0.75}){const int k=prismPatch(*profile,prismPoint(*profile,sf,0));if(profile->patchNames.value(k)==patch)return QString::number(sf);}check(false,"anchor on "+patch);return QString();};
        if(ellipse) {
            const auto end=shape("End drop","drop","0.2",false);
            shape("Side drop","drop","0.2",true,{{"anchor_s","0.25"}});
            shape("Plug","plug","3",true);shape("Sleeve","sleeve","2",true);
            RegimeSettings r;for(const auto &f:d.features)if(f.kind==FeatureKind::FluidShape){r.families.append(f.id);r.seedVolumes[f.id]=f.dims.value("volume");}
            r.derived["split_sleeve"]="split:"+end;r.vFrom="0.1";r.vTo="7";r.vStep="0.1";d.regime=r;
            check(profile->patchNames.value(prismPatch(*profile,prismPoint(*profile,0,0)))=="end +u","End drop default anchor is the end +u");
        } else {
            const auto cap=anchorOn("cap +u"),flat=anchorOn("flat -v");
            shape("End-cap drop","drop","0.3",false,cap=="0"?QMap<QString,QString>{}:QMap<QString,QString>{{"anchor_s",cap}});
            // The Side drop blob overlaps the End-cap drop's place; it is suppressed (ruling R-74).
            shape("Side drop","blob","",true,{{"centre","LF,0,0"},{"radius","1.2*RE"}});
            shape("Flat drop","drop","0.3",true,{{"anchor_s",flat}});
            shape("Plug","plug","3",true);shape("Sleeve","sleeve","2",true);shape("Bridge","bridge","1",true);
            log<<"anchors cap +u "<<cap<<" flat -v "<<flat<<'\n';
        }
        d.mesh.targetLength="0.15";d.study.refinements=1;
        shell.applyDesignEdit(d,"Channel template");QTest::qWait(200);
        const auto checks=designChecks(shell.design);QStringList errors,notes;for(const auto &c:checks)(c.severity==DesignCheck::Error?errors:notes)<<c.code;log<<"checks "<<notes.join(", ")<<QChar(10);
        check(errors.isEmpty(),"no design check errors: "+errors.join(", "));
        save(ellipse?"17-elliptic-tube.fe":"16-flattened-tube.fe");
    };
    if(qEnvironmentVariable("EVOLVER_AUTHOR_TEMPLATE")=="16"||qEnvironmentVariable("EVOLVER_AUTHOR_TEMPLATE")=="17") {
        authorChannel(qEnvironmentVariable("EVOLVER_AUTHOR_TEMPLATE")=="17");log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
    }
    if(qEnvironmentVariable("EVOLVER_AUTHOR_TEMPLATE")=="15") {
        authorZeroVanes();log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
    }
    const QString capRadius="(3*drop_volume/(pi*(2-3*cos(theta*pi/180)+cos(theta*pi/180)^3)))^(1/3)";

    // 1. Sessile drop on a plate.
    fresh("Sessile drop on a plate");parameter("drop_volume","4");parameter("theta","60");
    create(4,"Plate",{{"width","12"},{"depth","12"},{"thickness","1"}});
    create(3,"Drop",{{"radius",capRadius},{"contact_angle","theta"},{"target_volume","drop_volume"}});
    angle("Plate","Water","theta");mesh("0.25");study(2);save("01-sessile-drop.fe");
    // 2. Pendant drop under a plate: plate and drop turned over, gravity -Z.
    fresh("Pendant drop under a plate");parameter("drop_volume","4");parameter("theta","90");
    create(4,"Plate",{{"width","12"},{"depth","12"},{"thickness","1"}});
    create(3,"Drop",{{"radius",capRadius},{"contact_angle","theta"},{"target_volume","drop_volume"}});
    place("Plate","0","0","0","1","0","0","180");place("Drop","0","0","0","1","0","0","180");
    angle("Plate","Water","theta");mesh("0.25");study(2);save("02-pendant-drop.fe");
    // 3. Drop on an inclined plate, pinned by a support rim (D-163).
    fresh("Drop on an inclined plate");parameter("drop_volume","4");parameter("tilt","20");parameter("rim_radius","1.2");
    create(4,"Plate",{{"width","12"},{"depth","12"},{"thickness","1"}});
    create(3,"Drop",{{"radius","rim_radius"},{"contact_angle","90"},{"target_volume","drop_volume"}});
    create(6,"Support rim",{{"radius","rim_radius"}});
    for(auto name:{"Plate","Drop","Support rim"})place(name,"0","0","0","0","1","0","tilt");
    angle("Plate","Water","90");mesh("0.25");study(2);save("03-inclined-drop.fe");
    // 4. Drop on a sphere, without gravity.
    fresh("Drop on a sphere");parameter("sphere_radius","2");parameter("base_radius","1");parameter("drop_volume","2");parameter("theta","90");
    create(2,"Sphere",{{"radius","sphere_radius"}});role("Sphere",Role::Wall);place("Sphere","0","0","-sqrt(sphere_radius^2-base_radius^2)");
    create(3,"Drop",{{"radius","base_radius"},{"contact_angle","90"},{"support_radius","sphere_radius"},{"target_volume","drop_volume"}});
    angle("Sphere","Water","theta");gravity(false);mesh("0.18");study(1);save("04-sphere-drop.fe");
    // 5. Liquid bridge between parallel plates.
    fresh("Liquid bridge between parallel plates");parameter("bridge_radius","1");parameter("gap","2");parameter("theta","90");
    create(4,"Bottom plate",{{"width","8"},{"depth","8"},{"thickness","1"}});
    create(4,"Top plate",{{"width","8"},{"depth","8"},{"thickness","1"}});place("Top plate","0","0","gap","1","0","0","180");
    create(1,"Bridge",{{"radius","bridge_radius"},{"height","gap"}});
    angle("Bottom plate","Water","theta");angle("Top plate","Water","theta");mesh("0.2");study(1);save("05-plate-bridge.fe");
    // 6. Liquid bridge between a rod end and a plate.
    fresh("Liquid bridge between a rod end and a plate");parameter("rod_radius","1.5");parameter("gap","1");parameter("bridge_radius","1");parameter("theta","60");
    create(4,"Plate",{{"width","8"},{"depth","8"},{"thickness","1"}});
    create(5,"Rod",{{"radius","rod_radius"},{"height","4"}});role("Rod",Role::Wall);place("Rod","0","0","gap");
    create(1,"Bridge",{{"radius","bridge_radius"},{"height","gap"}});
    angle("Plate","Water","theta");angle("Rod","Water","theta");mesh("0.2");study(1);save("06-rod-bridge.fe");
    // 7. Liquid bridge between two spheres: a revolved profile of two
    // sphere arcs, the axis and the free neck line, without gravity.
    fresh("Liquid bridge between two spheres");
    parameter("sphere_radius","1");
    parameter("gap","0.2");
    parameter("neck","0.6");
    parameter("theta","45");
    newSketch(SketchPlane::XZ,1.15);
    tool(SketchTool::Arc);
    click({0,-1.1});
    click({0.6,-0.3});
    click({0,-0.1});
    tool(SketchTool::Line);
    click({0,-0.1});
    click({0,0.1});
    escape();
    tool(SketchTool::Arc);
    click({0,1.1});
    click({0,0.1});
    click({0.6,0.3});
    tool(SketchTool::Line);
    click({0.6,0.3});
    click({0.6,-0.3});
    escape();
    sc->setConstruction(true);
    tool(SketchTool::Line);
    click({0,-1.1});
    click({0,1.1});
    escape();
    sc->setConstruction(false);
    const QString cap="sphere_radius+gap/2-sqrt(sphere_radius^2-neck^2)";
    pin({0,-1.1},"0","sphere_radius+gap/2",0.15);
    pin({0.6,-0.3},"neck",cap,0.15);
    pin({0,-0.1},"0","gap/2",0.15);
    pin({0,0.1},"0","gap/2",0.15);
    pin({0,1.1},"0","sphere_radius+gap/2",0.15);
    pin({0.6,0.3},"neck",cap,0.15);
    tool(SketchTool::Select);
    sketchState("sphere bridge");
    tab("Create");
    revolveSketch("Bridge",{},false);
    create(2,"Lower sphere",{{"radius","sphere_radius"}});role("Lower sphere",Role::Wall);place("Lower sphere","0","0","-(sphere_radius+gap/2)");
    create(2,"Upper sphere",{{"radius","sphere_radius"}});role("Upper sphere",Role::Wall);place("Upper sphere","0","0","sphere_radius+gap/2");
    angle("Lower sphere","Water","theta");angle("Upper sphere","Water","theta");gravity(false);mesh("0.1");study(1);save("07-sphere-bridge.fe");
    // 8. Solder column between pinned rings (fe/column.fe).
    fresh("Solder column between pinned rings");parameter("pad_radius","0.5");parameter("column_height","0.8");parameter("pad_shift","0.25");parameter("solder_volume","0.45");
    library("Solder Sn-Pb");removeFluid("Water");fluidCell("Air",2,"0");tab("Fluid");edit("design_gravityMagnitude","9.8");
    create(6,"Bottom pad",{{"radius","pad_radius"}});create(6,"Top pad",{{"radius","pad_radius"}});place("Top pad","0","pad_shift","column_height");
    create(1,"Column",{{"radius","pad_radius"},{"height","column_height"},{"top_shift_y","pad_shift"},{"target_volume","solder_volume"}});fluidOf("Column","Solder Sn-Pb");
    mesh("0.12");study(2);save("08-solder-column.fe");
    // 9. Liquid ring in a cylindrical tank (fe/tankex.fe): tank radius one
    // capillary length, axis +Y, floor y = 0, floor loop radius sqrt(1/2) and
    // wall loop height 1/2 in tank radii, volume 0.6, 45 degrees, gravity -Z.
    fresh("Liquid ring in a cylindrical tank");
    parameter("tank_radius","1000*sqrt(0.07275/((998.21-1.204)*9.80665))");
    parameter("ring_volume","0.6*tank_radius^3");
    parameter("theta","45");
    newSketch(SketchPlane::XY,2.8);
    tool(SketchTool::Line);
    click({1.9,0});
    click({2.7,0});
    click({2.7,1.4});
    click({1.9,0});
    escape();
    sc->setConstruction(true);
    tool(SketchTool::Line);
    click({0,0});
    click({0,2.7});
    escape();
    sc->setConstruction(false);
    pin({1.9,0},"tank_radius*sqrt(0.5)","0",0.2);
    pin({2.7,0},"tank_radius","0",0.2);
    pin({2.7,1.4},"tank_radius","tank_radius/2",0.2);
    pin({0,2.7},"0","tank_radius",0.2);
    tool(SketchTool::Select);
    sketchState("tank ring");
    tab("Create");
    revolveSketch("Ring liquid",{},false);
    prop("target_volume","ring_volume");
    create(7,"Tank",{{"radius","tank_radius"},{"height","2*tank_radius"},{"wall","0.1*tank_radius"}});place("Tank","0","0","0","1","0","0","-90");
    select("Tank");if(auto convex=shell.findChild<QCheckBox *>("designWallConvex"))if(!convex->isChecked()){convex->click();QTest::qWait(60);}
    angle("Tank","Water","theta");mesh("0.39");study(1);save("09-tank-ring.fe");
    // 10. Two-layer liquid in a box tank: oil on water on the tank floor,
    // clear of the side walls (corner contact lines are outside v1, D-172).
    fresh("Two-layer liquid in a box tank");parameter("layer_radius","1.5");parameter("water_depth","1");parameter("oil_depth","1");
    custom("Light oil","30","850");
    create(8,"Tank",{{"width","8"},{"depth","8"},{"height","4"},{"wall","0.5"}});
    create(1,"Water layer",{{"radius","layer_radius"},{"height","water_depth"}});
    create(1,"Oil layer",{{"radius","layer_radius"},{"height","oil_depth"}});place("Oil layer","0","0","water_depth");fluidOf("Oil layer","Light oil");
    tension("Water","Light oil","50");angle("Tank","Water","60");angle("Tank","Light oil","60");mesh("0.25");study(1);save("10-two-layer.fe");
    // 11. Gas bubble in a liquid drop, without gravity.
    fresh("Gas bubble in a liquid drop");parameter("drop_radius","1");parameter("bubble_radius","0.3");
    custom("Air bubble","72.75","1.204");
    create(2,"Drop",{{"radius","drop_radius"}});create(2,"Bubble",{{"radius","bubble_radius"}});role("Bubble",Role::Gas);fluidOf("Bubble","Air bubble");
    tension("Water","Air bubble","72.75");gravity(false);mesh("0.12");study(1);save("11-bubble-in-drop.fe");
    // 12. Double bubble: two gas bodies sharing a film. Each bubble starts as a
    // spherical cap on the shared disk with its own volume.
    fresh("Double bubble");parameter("large_volume","1");parameter("small_volume","0.6");parameter("film_radius","0.55");
    parameter("large_height","2*film_radius*sinh(asinh(3*large_volume/(pi*film_radius^3))/3)");parameter("small_height","2*film_radius*sinh(asinh(3*small_volume/(pi*film_radius^3))/3)");
    custom("Air A","50","1.204");custom("Air B","50","1.204");removeFluid("Water");
    create(3,"Large bubble",{{"radius","(film_radius^2+large_height^2)/(2*large_height)"},{"contact_angle","2*atan(large_height/film_radius)*180/pi"},{"target_volume","large_volume"}});
    create(3,"Small bubble",{{"radius","(film_radius^2+small_height^2)/(2*small_height)"},{"contact_angle","2*atan(small_height/film_radius)*180/pi"},{"target_volume","small_volume"}});
    role("Large bubble",Role::Gas);fluidOf("Large bubble","Air A");role("Small bubble",Role::Gas);fluidOf("Small bubble","Air B");
    place("Large bubble","0","0","0","0","1","0","90");place("Small bubble","0","0","0","0","1","0","-90");
    tension("Air A","Air B","50");gravity(false);mesh("0.2");study(1);save("12-double-bubble.fe");

    // 13. Spline tank: a revolved spline wall (Level-set; spline walls are
    // experimental: both Level-set and Boundary failed their reference gates,
    // Task 62a) over a floor, with a water fill that
    // meets the wall at 60 degrees, in millimetres and under gravity.
    fresh("Spline tank");
    parameter("base_radius","1");
    parameter("fill_height","2");
    command(CommandKind::Axis,{{"name","Spin"}},{},"Spin axis");
    create(4,"Floor",{{"width","5"},{"depth","5"},{"thickness","0.2"}});
    newSketch(SketchPlane::XZ,3.2);
    tool(SketchTool::Spline);
    click({1.39,3});
    click({1.24,2});
    click({1.11,1});
    click({1,0});
    escape();
    pin({1,0},"base_radius","0",0.2);
    pin({1.11,1},"1.11","1",0.2);
    pin({1.24,2},"1.24","2",0.2);
    pin({1.39,3},"1.39","3",0.2);
    tool(SketchTool::Select);
    sketchState("spline wall");
    revolveSketch("Spline wall",{{"role","Wall"},{"wall_representation","Level-set"}},true);
    newSketch(SketchPlane::XZ,3.2);
    // The fill follows the wall: three fit points of the same rho(z) = 1 + 0.1 z + 0.01 z^2 reproduce
    // the wall's piece exactly (Catmull-Rom with quadratic end conditions), so the side face is a contact.
    tool(SketchTool::Line);
    click({0,0});
    click({1,0});
    escape();
    tool(SketchTool::Spline);
    click({1,0});
    click({1.11,1});
    click({1.24,2});
    escape();
    tool(SketchTool::Line);
    click({1.24,2});
    click({0,2});
    click({0,0});
    escape();
    pin({1,0},"base_radius","0",0.2);
    pin({1.11,1},"1.11","1",0.2);
    pin({1.24,2},"1.24","fill_height",0.2);
    pin({0,2},"0","fill_height",0.2);
    tool(SketchTool::Select);
    sketchState("spline tank fill");
    revolveSketch("Fill",{{"role","Liquid"}},false);
    angle("Spline wall","Water","60");
    mesh("0.25");
    study(1);
    save("13-spline-tank.fe");
    // 14. Catenoid film: two fixed Boundary-curve rings and a Film revolved from
    // an open line (the R6 film gate fixture), without gravity.
    fresh("Catenoid film");
    parameter("ring_radius","1");
    parameter("half_gap","0.55");
    create(6,"Lower ring",{{"radius","ring_radius"}});
    role("Lower ring",Role::BoundaryCurve);
    place("Lower ring","0","0","-half_gap");
    create(6,"Upper ring",{{"radius","ring_radius"}});
    role("Upper ring",Role::BoundaryCurve);
    place("Upper ring","0","0","half_gap");
    fixRings();
    command(CommandKind::Axis,{{"name","Spin"}},{},"Spin axis");
    newSketch(SketchPlane::XZ,0.9);
    tool(SketchTool::Line);
    click({1,-0.55});
    click({1,0.55});
    escape();
    pin({1,-0.55},"ring_radius","half_gap",0.1);
    pin({1,0.55},"ring_radius","half_gap",0.1);
    tool(SketchTool::Select);
    sketchState("catenoid profile");
    revolveSketch("Film",{{"role","Wall"}},true);
    role("Film",Role::Film);
    gravity(false);
    mesh("0.25");
    study(2);
    save("14-catenoid-film.fe");
    authorZeroVanes();
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}

// FM7.2: every template opens from the production chooser, generates,
// passes DisposableValidation, applies and solves with one refinement in a
// real engine; the fresh CLI replays the generated file and program to 1e-12;
// template 9 and fe/tankex.fe run to convergence with the same schedule.
int verifyFluidTemplates(Shell &shell,Engine &initialEngine,const QString &directory)
{
    using namespace Fluid;Engine *engine=&initialEngine;
    const auto executable=engine->executablePath(),workingDirectory=engine->workingDirectory();
    const auto cliExecutable=QFileInfo(executable).dir().filePath("evolver.exe");
    QDir().mkpath(directory);QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));if(!file.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&file);log.setRealNumberPrecision(17);bool passed=true;
    auto check=[&](bool ok,QString text){log<<(ok?"PASS ":"FAIL ")<<text.trimmed()<<'\n';log.flush();passed&=ok;return ok;};
    auto wait=[&](auto predicate,int limit=60000){QElapsedTimer t;t.start();while(!predicate()&&t.elapsed()<limit)QTest::qWait(20);return predicate();};
    auto settle=[&](int limit=900000){return wait([&]{return engine->failed||engine->finished||(engine->ready&&!engine->busy()&&engine->inputContext().isEmpty());},limit)&&!engine->failed&&!engine->finished;};
    auto save=[&](QString name,QByteArray bytes){QFile f(out.filePath(name));return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();};
    auto relative=[&](double measured,double expected,double tolerance,QString name){const double error=std::fabs(measured-expected)/qMax(std::fabs(expected),1e-30);
        log<<name<<" measured "<<QString::number(measured,'g',17)<<" expected "<<QString::number(expected,'g',17)<<" relative "<<QString::number(error,'g',17)<<" tolerance "<<tolerance<<'\n';return check(std::isfinite(error)&&error<=tolerance,name);};
    auto number=[](QJsonValue v){return v.isString()?v.toString().toDouble():v.toDouble(NAN);};
    check(settle(60000),"real engine ready");
    check(QGuiApplication::platformName()=="windows"&&shell.isVisible()&&shell.windowHandle()->isExposed()&&shell.frameGeometry().right()<0,"real window exposed off desktop");
    const auto renderer=shell.viewport->renderer.toLower();
    check(shell.viewport->isValid()&&!renderer.contains("software")&&!renderer.contains("llvmpipe")&&!renderer.contains("gdi generic"),"real hardware OpenGL");
    log<<"renderer "<<shell.viewport->renderer<<" GL "<<shell.viewport->version<<'\n';
    if(auto autosave=shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))autosave->setChecked(false);
    shell.programRunner->checkpointFirst=false;
    WorkspaceEvidence::selector(shell)->setCurrentIndex(2);QTest::qWait(100);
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
    auto button=[&](QString name){auto b=shell.findChild<QPushButton *>(name);check(b&&b->isEnabled(),name+" production control enabled");if(b&&b->isEnabled())b->click();QTest::qWait(40);};
    auto runCli=[&](QStringList arguments){auto p=new QProcess(&shell);p->setWorkingDirectory(workingDirectory);p->start(cliExecutable,QStringList{"-p1","-x"}+arguments);return p;};
    auto finish=[&](QProcess *p,QString name,QString marker){const bool done=wait([&]{return p->state()==QProcess::NotRunning;},1800000);
        const auto stdoutBytes=p->readAllStandardOutput();save(name+"-stdout.txt",stdoutBytes);save(name+"-stderr.txt",p->readAllStandardError());
        check(done&&p->exitStatus()==QProcess::NormalExit&&p->exitCode()==0,name+" fresh CLI completes");
        const auto m=QRegularExpression(marker+" ([-+0-9.eE]+)").match(QString::fromUtf8(stdoutBytes));return m.hasMatch()?m.captured(1).toDouble():NAN;};

    // Template 9 against fe/tankex.fe, both from their own files in fresh CLI
    // processes with one schedule: the template's refinement stage (contact
    // edges, then g 20; u; V; g 20; r per refinement; g 40), then conjugate
    // gradients to an energy change of 1e-9 (D-173). Started now, read later.
    const auto library=templateLibrary();
    const QString only=qEnvironmentVariable("EVOLVER_VERIFY_TEMPLATE");
    if(!only.isEmpty()) {
        log<<"SCOPED RERUN "<<only<<" (not the complete template matrix)\n";
        bool found=false;
        for(const auto &t:library)found|=QFileInfo(t.resource).completeBaseName()==only;
        if(!check(found,"requested template exists"))return 1;
    }
    auto schedule=[&](int wall,int refinements,QString marker){QString s="conj_grad off; refine edge where on_constraint 1; refine edge where on_constraint "+QString::number(wall)+";";
        for(int i=0;i<refinements;++i)s+=" g 20; u; V; g 20; r;";
        return s+" g 40; conj_grad on;\n{ fm7_previous := 0; fm7_steps := 0; do { fm7_previous := total_energy; g; fm7_steps := fm7_steps + 1 } while (fm7_steps < 20000 and abs(fm7_previous - total_energy) > 1e-9 and breakflag == 0) };\n"
                 "printf \""+marker+" %.17g\\n\",total_energy\nprintf \"steps %g facets %d\\n\",fm7_steps,facet_count\nq\nq\n";};
    QString why;auto tank=loadTemplate(library.value(8).resource,&why);check(tank.has_value(),"tank ring template loads "+why);
    QVector<QPair<QString,QProcess *>> tankRuns;
    if(tank&&only.isEmpty()){const auto tankStudy=generate(*tank);check(tankStudy.errors.isEmpty()&&save("tank-ring-reference.fe",emitDatafile(tankStudy)),"tank ring reference source written");
        // Constraint 1 is the floor contact in both files; the tank wall contact is 3 in the generated file and 2 in tankex.fe.
        const auto tankex=QDir(workingDirectory).filePath("fe/tankex.fe");
        for(const auto &[name,wall,refinements,source]:QVector<std::tuple<QString,int,int,QString>>{{"tank-ring-1",3,1,out.filePath("tank-ring-reference.fe")},{"tankex-1",2,1,tankex},{"tank-ring-0",3,0,out.filePath("tank-ring-reference.fe")},{"tankex-2",2,2,tankex}}){
            save(name+".cmd",schedule(wall,refinements,"FM7_TANK").toUtf8());tankRuns.append({name,runCli({"-f",out.filePath(name+".cmd"),source})});}
    }

    QVector<std::tuple<QString,double,QProcess *>> replays;
    for(int i=0;i<library.size();++i) {
        const auto &t=library[i];const QString name=QFileInfo(t.resource).completeBaseName();
        if(!only.isEmpty()&&name!=only)continue;
        // A fresh real session per template keeps the bounded session-event retention (D-169).
        if(i>0){engine->stop();check(wait([&]{return engine->finished;}),name+" previous session closed");
            engine=new Engine(&shell);engine->options={"-p1","-x"};shell.attachEngine(engine);
            engine->launch(executable,QDir(workingDirectory).filePath("fe/cube.fe"),workingDirectory);check(settle(60000),name+" fresh real session ready");}
        // Production chooser: File > New design from template...
        bool shown=false,thumbnail=false;QString description;
        QTimer::singleShot(300,&shell,[&]{auto dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());if(!dialog||dialog->objectName()!="designTemplateDialog")return;shown=true;
            auto list=dialog->findChild<QListWidget *>("designTemplateList");if(list&&list->count()==library.size())list->setCurrentRow(i);
            auto picture=dialog->findChild<QLabel *>("designTemplateThumbnail");thumbnail=picture&&!picture->pixmap().isNull();if(thumbnail)picture->pixmap().save(out.filePath(name+"-thumbnail.png"));
            if(auto text=dialog->findChild<QLabel *>("designTemplateDescription"))description=text->text();dialog->accept();});
        auto action=shell.findChild<QAction *>("designFile_new_template");check(action!=nullptr,"New design from template action");if(!action)return 1;action->trigger();QTest::qWait(100);
        check(shown&&thumbnail&&description==t.description,name+" chooser shows thumbnail and description");
        check(shell.design.name==t.title&&shell.designPath.isEmpty()&&shell.designUndo.isClean(),name+" opens as a new unsaved design: "+shell.design.name);
        tab("Study");if(auto refinements=shell.findChild<QLineEdit *>("design_studyRefinements")){refinements->setText("1");QMetaObject::invokeMethod(refinements,"editingFinished",Qt::DirectConnection);QTest::qWait(60);}
        check(shell.design.study.refinements==1,name+" short schedule: one refinement through the Study tab");
        check(shell.saveDesign(out.filePath(name+".evfd"),&why),name+" saved "+why);
        tab("Study");button("designStudy_generate");
        const bool generated=shell.generatedStudy&&shell.generatedStudy->errors.isEmpty();
        check(generated,name+" generates with no errors "+(shell.generatedStudy?shell.generatedStudy->errors.join("; "):shell.studyStatus));if(!generated)continue;
        if(!shell.generatedStudy->warnings.isEmpty())log<<name<<" warnings: "<<shell.generatedStudy->warnings.join("; ")<<'\n';
        tab("Study");button("designStudy_preview");check(wait([&]{return !shell.studyValidation;},120000)&&shell.studyStatus.startsWith("Preview accepted"),name+" passes DisposableValidation: "+shell.studyStatus);
        tab("Study");button("designStudy_apply");check(wait([&]{return !shell.studyValidation;},120000)&&settle(120000)&&shell.loadedDesignHash==shell.design.sha256Hex(),name+" Apply loads the generated model: "+shell.studyStatus);
        QElapsedTimer clock;clock.start();
        const auto previousStatus=engine->status;
        QString failureStatus;
        engine->status=[&](const QString &text){if(text.startsWith("FAILED:"))failureStatus=text;if(previousStatus)previousStatus(text);};
        tab("Study");button("designStudy_solve");check(wait([&]{return engine->busy()||shell.studyStatus.startsWith("Solve submitted");},30000)&&settle(),name+" production Solve finishes");
        engine->status=previousStatus;
        save(name+"-solve-program.cmd",shell.programRunner->runEmission.source);
        if(engine->failed) {
            wait([&]{return engine->hasExited();},5000);
            log<<name<<" failed child exited "<<engine->hasExited()<<" code "<<engine->exitCode()<<'\n';
        }
        log<<name<<" Solve status: "<<shell.studyStatus<<"; input: "<<engine->inputContext()
           <<"; failed: "<<engine->failed<<"; finished: "<<engine->finished
           <<"; retained events: "<<engine->records.size()<<"; protocol error: "<<engine->lastProtocolError<<'\n';
        if(!failureStatus.isEmpty())log<<name<<" "<<failureStatus<<'\n';
        save(name+"-engine-stdout.txt",engine->stdoutBytes);
        save(name+"-engine-stderr.txt",engine->stderrBytes);
        if(engine->failed)save(name+"-engine-events.jsonl",engine->records.join('\n').toUtf8());
        for(const auto &d:engine->diagnostics)log<<name<<" diagnostic "<<d.text<<'\n';
        const double energy=number(engine->stateValues["total_energy"]);log<<name<<" solve "<<clock.elapsed()/1000.0<<" s, energy "<<QString::number(energy,'g',17)<<'\n';
        check(std::isfinite(energy),name+" published energy");
        save(name+"-state.json",QJsonDocument(engine->stateValues).toJson());
        const auto generatedFile=out.filePath(name+".generated.fe");check(QFileInfo::exists(generatedFile),name+" generated datafile beside the design");
        save(name+".cmd","fluid_solve\nprintf \"FM7_ENERGY %.17g\\n\",total_energy\nq\nq\n");
        replays.append({name,energy,runCli({"-f",out.filePath(name+".cmd"),generatedFile})});
        shell.viewport->grabFramebuffer().save(out.filePath(name+"-solved.png"));
    }
    for(const auto &[name,energy,process]:replays)relative(finish(process,name+"-cli","FM7_ENERGY"),energy,1e-12,name+" fresh CLI replay energy equals the GUI engine");
    QMap<QString,double> tankEnergy;for(const auto &[name,process]:tankRuns){tankEnergy[name]=finish(process,name,"FM7_TANK");log<<name<<" converged energy "<<QString::number(tankEnergy[name],'g',17)<<'\n';}
    if(tank&&only.isEmpty()) {
        // Put both energies in tankex.fe's gauge for the established D-173
        // comparison. The 45-degree floor disk contributes -pi*cos(pi/4).
        const double floorCorrection=M_PI/std::sqrt(2.0);
        relative(tankEnergy.value("tank-ring-1")+floorCorrection,tankEnergy.value("tankex-1"),0.005,"template 9 and fe/tankex.fe, same schedule (one refinement), within 0.5 percent");
        relative(tankEnergy.value("tank-ring-0")+floorCorrection,tankEnergy.value("tankex-2"),0.005,"template 9 (no refinement) and fe/tankex.fe (two refinements), matched resolution, within 0.5 percent");
    }
    save("engine-stderr.txt",engine->stderrBytes);
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}
