// D-197: real controls, real constraint sampler and real OpenGL pixels.
#include "constraintview.h"
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QSpinBox>
#include <QTextStream>
#include <QToolButton>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

int verifyConstraintSurfaces(Shell &shell,Engine &engine,const QString &directory)
{
    QDir out(directory);out.mkpath(".");QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&checks);bool passed=true;
    auto check=[&](bool ok,const QString &name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';log.flush();passed&=ok;};
    auto save=[&](const QString &name,const QByteArray &bytes){QFile f(out.filePath(name));return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();};
    auto settle=[&]{QElapsedTimer t;t.start();int quiet=0;do{QTest::qWait(20);if(engine.failed||engine.finished)return false;
        quiet=engine.ready&&!engine.busy()&&!shell.elementQueryInFlight&&shell.elementQueue.isEmpty()?quiet+1:0;
    }while(quiet<3&&t.elapsed()<90000);return quiet>=3;};
    auto preview=[&]{return engine.geometryManifest.value("constraint_preview").toObject();};
    auto energy=[&]{return engine.stateValues.value("total_energy").toString();};
    check(QGuiApplication::platformName()=="windows"&&shell.windowHandle()->isExposed()&&shell.frameGeometry().right()<0,"real native window exposed off desktop");
    check(shell.viewport->isValid()&&!shell.viewport->renderer.toLower().contains("software")&&!shell.viewport->renderer.toLower().contains("llvmpipe"),"hardware OpenGL viewport");
    log<<"renderer "<<shell.viewport->renderer<<'\n';
    shell.viewport->setPresentation(ViewPresentation::legacy());
    if(auto box=shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))box->setChecked(false);
    check(settle(),"initial engine ready");
    const auto model=QFileInfo("fe/vanetank.fe").absoluteFilePath();
    check(shell.runAction("startup.load",{{"path",model}},"Constraint view gate")&&settle(),"reference loads unchanged");
    QMenu *view=nullptr;
    for(auto entry:shell.menuBar()->actions())
        if(entry->menu()&&entry->text().remove('&')=="View")view=entry->menu();
    auto action=shell.findChild<QAction *>("action_display.constraints");
    check(view&&action&&view->actions().contains(action)&&action->isVisible()&&action->isEnabled(),
          "Constraint surfaces remains in the final View menu after navigation setup");
    auto dock=shell.findChild<QDockWidget *>("displayPanel");
    if(!view||!action||!view->actions().contains(action)||!dock)return 1;
    dock->hide();action->trigger();QTest::qWait(100);
    auto panel=shell.findChild<QWidget *>("constraintView");
    check(dock->isVisible()&&panel&&panel->visibleRegion().contains(panel->rect().center()),
          "View menu action reveals and scrolls to the production constraint panel");
    auto tray=shell.viewport->findChild<QToolButton *>("hud_action_display.constraints");
    check(tray&&tray->defaultAction()==action&&tray->isVisible()&&tray->isEnabled()&&!tray->icon().isNull(),
          "3D viewport tray has an enabled constraint button sharing the View action");
    if(!tray)return 1;
    dock->hide();QTest::mouseClick(tray,Qt::LeftButton);QTest::qWait(100);
    check(dock->isVisible()&&panel&&panel->visibleRegion().contains(panel->rect().center()),
          "clicking the 3D tray button reveals the production constraint panel");
    auto show=shell.findChild<QCheckBox *>("constraintShow");auto list=shell.findChild<QListWidget *>("constraintList");
    auto refresh=shell.findChild<QPushButton *>("constraintRefresh");auto clip=shell.findChild<QComboBox *>("constraintClip");
    auto opacity=shell.findChild<QSpinBox *>("constraintOpacity");auto wire=shell.findChild<QCheckBox *>("constraintWire");
    auto box=shell.findChild<QCheckBox *>("constraintBox");auto fit=shell.findChild<QPushButton *>("constraintFit");
    check(show&&show->isEnabled()&&list&&list->count()==3&&refresh&&opacity&&wire&&box&&fit&&clip,"production constraint controls and all three constraints available");
    if(!show||!list||!refresh||!opacity||!wire||!box||!fit||!clip)return 1;
    check(show->isChecked()&&preview().value("automatic").toBool()&&engine.geometryEncoding=="evolver-primitives-v3",
          "a model shows its constraints when it loads");
    check(clip->currentData().toInt()==-1&&preview().value("clipped_by").toArray()==QJsonArray{"1","2","3"},
          "automatic clipping uses every one-sided constraint that the mesh satisfies");
    show->setChecked(false);check(settle()&&!preview().value("enabled").toBool()&&shell.viewport->snapshot().constraintFacets.isEmpty(),
          "Hide wins over the default");
    check(shell.dispatch("showq","Constraint view gate")&&settle()&&!show->isChecked(),"hidden constraints stay hidden at the next display");
    clip->setCurrentIndex(clip->findData(2));check(clip->currentData().toInt()==2,"clipping by tank constraint 1 alone can be chosen");
    const auto before=energy();show->setChecked(true);check(settle(),"Show samples constraints through shared dispatcher");
    check(energy()==before,"enabling preview leaves energy unchanged");
    check(engine.geometryEncoding=="evolver-primitives-v3","optional v3 display encoding received");
    const auto &scene=shell.viewport->snapshot();QSet<int> numbers;
    bool identities=true,finite=true;
    for(const auto &f:scene.constraintFacets){numbers.insert(f.constraintNumber);identities&=!f.facetId&&!f.vertexId[0]&&!f.vertexId[1]&&!f.vertexId[2]&&!f.edgeId[0]&&!f.edgeId[1]&&!f.edgeId[2];for(auto &p:f.point)for(double v:p)finite&=std::isfinite(v);}
    check(scene.facets.size()==12&&numbers==QSet<int>{1,2,3},"model mesh remains separate from tank and vane previews");
    check(identities&&finite,"preview triangles are finite and carry no selectable model identities");
    check(!preview().value("truncated").toBool(),"default reference preview fits without truncation");
    double vertexError=0,interiorError=0;int junctionFacets=0;
    auto tankValue=[](const double *p) {
        const double end=std::max(0.0,std::abs(p[2])-.6);
        return 1-p[0]*p[0]-p[1]*p[1]-4*end*end;
    };
    auto vaneError=[](const double *p,int number) {
        const double normal=p[number==2?0:1],radial=p[number==2?1:0];
        const double side=std::max(0.0,std::abs(radial)-.15);
        const double end=std::max(0.0,p[2]-.95);
        const double low=std::max(0.0,p[2]+.6),high=std::max(0.0,.95-p[2]);
        return std::abs(std::sqrt(normal*normal+std::min(side*side+end*end,std::min(low*low,high*high)))-.02);
    };
    for(const auto &f:scene.constraintFacets) {
        if(f.constraintNumber!=2&&f.constraintNumber!=3)continue;
        if(tankValue(f.point[0])<.05||tankValue(f.point[1])<.05||tankValue(f.point[2])<.05)continue;
        double centre[3]={0,0,0};
        for(int i=0;i<3;++i) {
            vertexError=std::max(vertexError,vaneError(f.point[i],f.constraintNumber));
            for(int k=0;k<3;++k)centre[k]+=f.point[i][k]/3;
        }
        interiorError=std::max(interiorError,vaneError(centre,f.constraintNumber));++junctionFacets;
    }
    check(junctionFacets>0&&vertexError<1e-7,"vane preview vertices follow actual straight-strip constraint, without sampling shoulders");
    check(junctionFacets>0&&interiorError<.004,"triangle interiors preserve perpendicular cap joins within display tolerance .004");
    log<<"vane display residuals vertices "<<vertexError<<" interiors "<<interiorError<<'\n';
    fit->click();check(settle(),"Fit includes constraint surfaces and commits engine camera");
    bool unpickable=false,meshPick=false;
    for(const auto &f:shell.viewport->snapshot().constraintFacets) {
        double center[3];for(int k=0;k<3;++k)center[k]=(f.point[0][k]+f.point[1][k]+f.point[2][k])/3;
        QPointF at;if(!shell.viewport->projectPoint(center,&at)||!shell.viewport->rect().contains(at.toPoint()))continue;
        if(!shell.viewport->pickAt(at.toPoint()).hit){unpickable=true;break;}
    }
    for(const auto &f:shell.viewport->snapshot().facets) {
        double center[3];for(int k=0;k<3;++k)center[k]=(f.point[0][k]+f.point[1][k]+f.point[2][k])/3;
        QPointF at;if(!shell.viewport->projectPoint(center,&at))continue;
        const auto pick=shell.viewport->pickAt(at.toPoint());if(pick.hit&&pick.id){meshPick=true;break;}
    }
    check(unpickable&&meshPick,"visible constraint surfaces are excluded from picking while model elements remain pickable");
    opacity->setValue(0);QTest::qWait(100);const auto clear=shell.viewport->grabFramebuffer();
    const auto localEnergy=energy();const auto records=engine.recordNumber;
    opacity->setValue(35);QTest::qWait(150);const auto colored=shell.viewport->grabFramebuffer();
    int changed=0;for(int y=2;y<clear.height()-2;++y)for(int x=2;x<clear.width()-2;++x)if(clear.pixel(x,y)!=colored.pixel(x,y))++changed;
    check(changed>1000,"translucent tank and vane colors change real interior pixels");
    check(energy()==localEnergy&&engine.recordNumber==records,"opacity changes are local and send no commands");
    const auto builds=preview().value("builds").toString();
    check(shell.runAction("evolve.go",{{"count","10"}},"Constraint view gate")&&settle(),"bubble evolves with constraints visible");
    check(preview().value("builds").toString()==builds,"mesh motion uses cached constraint samples");
    wire->setChecked(true);box->setChecked(true);QTest::qWait(100);
    check(shell.viewport->property("constraintWire").toBool()&&shell.viewport->property("constraintBox").toBool(),"wireframe and sampling box are available");
    wire->setChecked(false);box->setChecked(false);
    list->item(2)->setCheckState(Qt::Unchecked);QTest::qWait(50);
    check(!shell.viewport->property("constraintVisible").toList().contains(3),"individual constraint visibility is local");
    list->item(2)->setCheckState(Qt::Checked);
    const auto oldBuilds=preview().value("builds").toString().toULongLong();refresh->click();check(settle(),"explicit Refresh remains usable");
    check(preview().value("builds").toString().toULongLong()>oldBuilds,"Refresh rebuilds even unchanged formulas");
    check(shell.dispatch("WV:=0.16; showq","Constraint view gate")&&settle(),"parameter edit refreshes display");
    check(preview().value("builds").toString().toULongLong()>oldBuilds+1,"scalar parameter edit invalidates sampler cache");
    show->setChecked(false);check(settle(),"Hide returns to ordinary display");
    check(engine.geometryEncoding=="evolver-primitives-v2"&&shell.viewport->snapshot().constraintFacets.isEmpty(),"v2 compatibility retained when preview is disabled");
    const auto zeroModel=QFileInfo("fe/vanetank-zero-thickness.fe").absoluteFilePath();
    check(shell.runAction("startup.load",{{"path",zeroModel}},"Constraint view gate")&&settle(),"zero-thickness reference loads");
    check(show->isChecked()&&show->isEnabled()&&preview().value("automatic").toBool(),"another model shows its own constraints although the last one had them hidden");
    // FIX-052: the vane planes are the named constraints xzero and yzero; read their numbers
    // from the engine catalog (2.70a numbers them 7 and 8), as the fixture does by name.
    auto named=[&](const QString &name){for(const auto &v:preview().value("catalog").toArray())if(v.toObject().value("name").toString()==name)return v.toObject().value("number").toString().toInt();return -1;};
    const int xzero=named("xzero"),yzero=named("yzero");
    log<<"zero-thickness vane constraints xzero "<<xzero<<" yzero "<<yzero<<'\n';
    check(xzero>1&&yzero>1&&xzero!=yzero,"engine catalog names both vane planes");
    QSet<int> selected;
    for(int i=0;i<list->count();++i)if(list->item(i)->checkState()==Qt::Checked)selected.insert(list->item(i)->data(Qt::UserRole).toInt());
    check(selected==QSet<int>{1,xzero,yzero}&&clip->currentData().toInt()==2,"file defaults select the tank guard itself and both bounded vane planes, with tank clipping");
    const auto zeroEnergy=energy();const auto zeroCounts=engine.stateValues.value("counts");
    show->setChecked(false);check(settle(),"zero-thickness walls can be hidden");
    show->setChecked(true);check(settle(),"Show samples zero-thickness wall patches through production controls");
    numbers.clear();double areas[2][3]={{0,0,0},{0,0,0}};bool bounded=true;
    for(const auto &f:shell.viewport->snapshot().constraintFacets) {
        numbers.insert(f.constraintNumber);if(f.constraintNumber!=xzero&&f.constraintNumber!=yzero)continue;
        const int axis=f.constraintNumber==xzero?0:1;double centre[3]={0,0,0};
        for(int i=0;i<3;++i)for(int k=0;k<3;++k)centre[k]+=f.point[i][k]/3;
        auto within=[&](const double *p){return std::abs(p[axis])<1e-12&&tankValue(p)>-1e-7&&
            (std::abs(p[1-axis])<=.15+1e-12||p[2]<=-.6+1e-12||p[2]>=.95-1e-12);};
        bounded&=within(centre);for(auto &p:f.point)bounded&=within(p);
        double cross[3];for(int k=0;k<3;++k){const int a=(k+1)%3,b=(k+2)%3;cross[k]=(f.point[1][a]-f.point[0][a])*(f.point[2][b]-f.point[0][b])-(f.point[1][b]-f.point[0][b])*(f.point[2][a]-f.point[0][a]);}
        const int region=centre[2]<-.6?0:centre[2]>.95?2:1;
        areas[axis][region]+=.5*std::sqrt(cross[0]*cross[0]+cross[1]*cross[1]+cross[2]*cross[2]);
    }
    bool complete=true;for(auto &regions:areas)for(double area:regions)complete&=area>.01;
    check(numbers==QSet<int>{1,xzero,yzero}&&!preview().value("truncated").toBool()&&complete,"both zero-thickness vane planes include axial strips and both dome caps without truncation");
    check(bounded,"vane triangle vertices and interiors remain inside the physical patches and tank");
    check(energy()==zeroEnergy&&engine.stateValues.value("counts")==zeroCounts,"finite wall display leaves energy and numerical topology exactly unchanged");
    fit->click();check(settle(),"zero-thickness tank and vane Fit settles");
    opacity->setValue(0);QTest::qWait(100);const auto frontClear=shell.viewport->grabFramebuffer();
    opacity->setValue(22);QTest::qWait(100);const auto frontWalls=shell.viewport->grabFramebuffer();
    int covered=0,probes=0;
    for(double z:{.72,.78,.84})for(double y:{-.6,-.5,-.4,-.3,.3,.4,.5,.6}) {
        const double point[3]={0,y,z};QPointF at;
        if(!shell.viewport->projectPoint(point,&at))continue;
        const auto pixel=(at*shell.viewport->devicePixelRatioF()).toPoint();
        if(!frontWalls.rect().contains(pixel))continue;
        ++probes;covered+=frontWalls.pixel(pixel)!=frontClear.pixel(pixel);
    }
    check(probes==24&&covered==probes,"tank fill covers every interior dome probe without polygon-offset holes");
    frontWalls.save(out.filePath("zero-thickness-front.png"));
    const double zeroDirection[3]={1,-1,.35};shell.viewport->standardView(zeroDirection);QTest::qWait(650);
    check(settle(),"zero-thickness isometric view settles");
    opacity->setValue(0);QTest::qWait(100);const auto withoutWalls=shell.viewport->grabFramebuffer();
    opacity->setValue(22);QTest::qWait(150);const auto withWalls=shell.viewport->grabFramebuffer();
    changed=0;for(int y=2;y<withWalls.height()-2;++y)for(int x=2;x<withWalls.width()-2;++x)if(withWalls.pixel(x,y)!=withoutWalls.pixel(x,y))++changed;
    check(changed>1000,"finite tank and vanes change real framebuffer pixels");
    withWalls.save(out.filePath("zero-thickness-tank-and-vanes.png"));shell.grab().save(out.filePath("zero-thickness-window.png"));
    for(int number:{xzero,yzero}) {
        for(int i=0;i<list->count();++i)list->item(i)->setCheckState(list->item(i)->data(Qt::UserRole).toInt()==number?Qt::Checked:Qt::Unchecked);
        QTest::qWait(100);const auto vanes=shell.viewport->grabFramebuffer();
        changed=0;for(int y=2;y<vanes.height()-2;++y)for(int x=2;x<vanes.width()-2;++x)if(vanes.pixel(x,y)!=withoutWalls.pixel(x,y))++changed;
        check(changed>200,QString("zero-thickness vane plane %1 independently changes real framebuffer pixels").arg(number));
        vanes.save(out.filePath(QString("zero-thickness-vane-%1.png").arg(number)));
    }
    for(int i=0;i<list->count();++i)list->item(i)->setCheckState(QSet<int>{1,xzero,yzero}.contains(list->item(i)->data(Qt::UserRole).toInt())?Qt::Checked:Qt::Unchecked);
    // The vanes have no model edges; their outline comes from the open rims
    // of the sampled patches. Probe both strip sides of each vane above the
    // bubble, where only the outline can change a pixel.
    auto outline=shell.findChild<QCheckBox *>("constraintOutline");
    if(outline) {
        outline->setChecked(false);QTest::qWait(150);const auto bare=shell.viewport->grabFramebuffer();
        outline->setChecked(true);QTest::qWait(150);const auto rimmed=shell.viewport->grabFramebuffer();
        int sides=0,outlined=0;
        for(double side:{-.15,.15})for(int axis:{0,1})for(double z:{.7,.8,.9}) {
            double point[3]={0,0,z};point[axis]=side;QPointF at;
            if(!shell.viewport->projectPoint(point,&at))continue;
            const auto pixel=(at*shell.viewport->devicePixelRatioF()).toPoint();++sides;bool hit=false;
            for(int dy=-2;dy<=2;++dy)for(int dx=-2;dx<=2;++dx)
                if(rimmed.rect().contains(pixel+QPoint(dx,dy))&&rimmed.pixel(pixel+QPoint(dx,dy))!=bare.pixel(pixel+QPoint(dx,dy)))hit=true;
            outlined+=hit;
        }
        check(sides==12&&outlined==sides,QString("vane outlines draw both strip sides of both vanes (%1/%2 probes)").arg(outlined).arg(sides));
        rimmed.save(out.filePath("zero-thickness-outlines.png"));
    }else check(false,"outline control exists");
    log<<"zero-thickness triangles "<<preview().value("triangle_count").toString()<<'\n';
    // D-299, FIX-641: constraint 2 repeats constraint 1, so clipping one by
    // the other left ragged strips of the tube wall.
    const auto tube=QFileInfo("fe/channel-ellipse.fe").absoluteFilePath();
    check(shell.runAction("startup.load",{{"path",tube}},"Constraint view gate")&&settle(),"elliptic tube loads");
    auto wall=[&](QSet<int> &seen){double sum=0;for(const auto &f:shell.viewport->snapshot().constraintFacets) {
        seen.insert(f.constraintNumber);double cross[3];
        for(int k=0;k<3;++k){const int a=(k+1)%3,b=(k+2)%3;cross[k]=(f.point[1][a]-f.point[0][a])*(f.point[2][b]-f.point[0][b])-(f.point[1][b]-f.point[0][b])*(f.point[2][a]-f.point[0][a]);}
        sum+=.5*std::sqrt(cross[0]*cross[0]+cross[1]*cross[1]+cross[2]*cross[2]);}return sum;};
    QSet<int> seen;const double automaticArea=wall(seen);
    check(show->isChecked()&&seen==QSet<int>{1}&&list->count()==2&&list->item(1)->text().contains("same surface as 1"),"two constraints on one wall draw it once and say so");
    const double perimeter=automaticArea/(preview().value("bounds").toArray().at(5).toString().toDouble()-preview().value("bounds").toArray().at(4).toString().toDouble());
    log<<"tube wall area "<<automaticArea<<" perimeter "<<perimeter<<'\n';
    check(perimeter>6.2&&perimeter<6.3,"the tube wall is whole between its two rims");
    for(int choice:{3,0,-1}) {
        clip->setCurrentIndex(clip->findData(choice));Q_EMIT clip->activated(clip->currentIndex());check(settle(),"clip choice settles");
        seen.clear();const double area=wall(seen);
        check(preview().value("clip").toString().toInt()==choice&&std::abs(area-automaticArea)<1e-6*automaticArea,QString("clip choice %1 leaves the tube wall whole").arg(choice));
    }
    list->item(0)->setCheckState(Qt::Unchecked);QTest::qWait(50);
    check(shell.viewport->property("constraintVisible").toList().contains(1),"the shared wall stays while one of its constraints is ticked");
    list->item(1)->setCheckState(Qt::Unchecked);QTest::qWait(50);
    check(shell.viewport->property("constraintVisible").toList().isEmpty(),"unticking both hides the wall");
    list->item(0)->setCheckState(Qt::Checked);list->item(1)->setCheckState(Qt::Checked);check(settle(),"both ticked again");
    fit->click();check(settle(),"tube Fit settles");shell.viewport->standardView(zeroDirection);QTest::qWait(650);check(settle(),"tube view settles");
    shell.grab().save(out.filePath("tube-window.png"));shell.viewport->grabFramebuffer().save(out.filePath("tube.png"));
    check(shell.runAction("startup.load",{{"path",model}},"Constraint view gate")&&settle(),"reload clears preview configuration and cached geometry");
    show->setChecked(true);check(settle(),"reference preview can be enabled after reload");
    check(shell.dispatch("gomesh","Constraint view gate")&&settle(),"documented preparation evolves with tank visible");
    const double result=energy().toDouble();
    const double direction[3]={1,-1,1};shell.viewport->standardView(direction);QTest::qWait(500);check(settle(),"isometric view remains usable with preview");
    fit->click();check(settle(),"Fit restores full tank framing after model preparation");
    opacity->setValue(18);QTest::qWait(100);
    shell.viewport->grabFramebuffer().save(out.filePath("tank-and-bubble.png"));
    const double sideDirection[3]={1,-1,0};shell.viewport->standardView(sideDirection);
    QTest::qWait(650);
    check(settle(),"side view exposes straight strip and perpendicular joins");
    QTest::qWait(200);shell.viewport->grabFramebuffer().save(out.filePath("straight-joins.png"));
    shell.grab().save(out.filePath("window.png"));
    QProcess cli;auto env=QProcessEnvironment::systemEnvironment();env.insert("EVOLVERPATH",engine.searchPath());cli.setProcessEnvironment(env);cli.setWorkingDirectory(QDir::currentPath());
    cli.start(QFileInfo(engine.executablePath()).dir().filePath("evolver.exe"),{"-p1","-x",model});
    bool done=cli.waitForStarted(5000);if(done){cli.write("gomesh\nprintf \"CONSTRAINT_GATE %.17g\\n\",total_energy\nq\nq\n");cli.closeWriteChannel();done=cli.waitForFinished(90000);}
    if(!done){cli.kill();cli.waitForFinished(5000);}const auto output=cli.readAllStandardOutput();save("cli.txt",output);
    const auto match=QRegularExpression("CONSTRAINT_GATE ([0-9.eE+-]+)").match(QString::fromUtf8(output));
    check(done&&cli.exitCode()==0&&match.hasMatch()&&std::abs(result-match.captured(1).toDouble())<=1e-12*std::abs(result),"preview does not change evolution energy versus plain CLI at1e-12");
    log<<"constraint triangles "<<preview().value("triangle_count").toString()<<" final energy "<<QString::number(result,'g',17)<<'\n';
    save("events.jsonl",engine.records.join('\n').toUtf8());save("stdout.txt",engine.stdoutBytes);save("stderr.txt",engine.stderrBytes);
    engine.stop();QElapsedTimer t;t.start();while(!engine.finished&&t.elapsed()<10000)QTest::qWait(20);check(engine.finished&&!engine.failed,"clean acknowledged shutdown");
    shell.hide();log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}
