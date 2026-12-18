// VP6 / D-142: the live Model tree, viewport context menus and hover, on the
// real engine and real desktop OpenGL. Launched with --model fe/mound.fe.
#include "shell.h"
#include "commandhistory.h"
#include "modelhistory.h"
#include "engine.h"
#include "viewport.h"
#include "actions.h"
#include <QApplication>
#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QTextStream>
#include <QTimer>
#include <QTreeWidget>
#include <QWindow>
#include <QtTest/QTest>
#include <algorithm>
#include <cmath>

int verifyModelTree(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&checks);bool passed=true;int count=0;
    auto check=[&](bool ok,const QString &name){++count;log<<(ok?"PASS ":"FAIL ")<<name<<'\n';log.flush();passed&=ok;};
    auto wait=[&](auto condition,int timeout=60000){QElapsedTimer t;t.start();while(!condition()&&t.elapsed()<timeout)QTest::qWait(10);return condition();};
    auto ready=[&]{return engine.ready&&!engine.busy()&&engine.inputContext().isEmpty()&&
        !shell.modelHistory->locked()&&!shell.modelHistory->settling();};
    auto settle=[&]{return wait(ready)&&(QTest::qWait(60),wait(ready));};
    auto run=[&](const QString &command){return shell.dispatch(command,"Model tree verification")&&settle();};
    auto &v=*shell.viewport;
    auto tree=shell.modelTree;
    auto item=[&](const QString &key)->QTreeWidgetItem * {
        std::function<QTreeWidgetItem *(QTreeWidgetItem *)> walk=[&](QTreeWidgetItem *parent)->QTreeWidgetItem * {
            const int n=parent?parent->childCount():tree->topLevelItemCount();
            for(int i=0;i<n;++i) {
                auto c=parent?parent->child(i):tree->topLevelItem(i);
                if(c->data(0,Qt::UserRole).toString()==key)return c;
                if(auto found=walk(c))return found;
            }
            return nullptr;
        };
        return walk(nullptr);
    };
    auto value=[&](const QString &key){auto i=item(key);return i?i->text(1):QString("<missing>");};
    auto published=[&](const QString &name){for(const auto &p:engine.stateValues.value("parameters").toArray())if(p.toObject().value("name").toString()==name)return p.toObject().value("value").toString();return QString();};
    auto typeLine=[&](const QString &text){shell.input->setText(text);QTest::keyClick(shell.input,Qt::Key_Return);return settle();};
    // File > Open's own route, so the tree knows which datafile it loaded.
    auto load=[&](const QString &path){const auto generation=engine.stateGeneration;
        return shell.openModel(QFileInfo(path).absoluteFilePath())&&settle()&&
               wait([&]{return engine.stateGeneration!=generation&&v.hasSnapshot()&&engine.geometryGeneration==engine.stateGeneration;});};
    auto history=[&]{return shell.historyRecords.size();};

    check(settle()&&wait([&]{return v.hasSnapshot();}),"engine and snapshot ready");
    if(!v.hasSnapshot()){log<<"RESULT FAIL\n";return 1;}
    // The batch launches every route with cube.fe; this one works on mound.fe.
    if(QFileInfo(shell.loadedModelPath).fileName()!="mound.fe")check(load("fe/mound.fe"),"mound.fe opened through File > Open");
    check(QGuiApplication::platformName()=="windows"&&shell.windowHandle()->isExposed()&&shell.pos().x()<0&&shell.pos().y()<0,"real window exposed off desktop");
    const auto renderer=v.renderer.toLower();
    check(v.isValid()&&v.failure.isEmpty()&&!renderer.isEmpty()&&!renderer.contains("software")&&!renderer.contains("llvmpipe")&&!renderer.contains("gdi generic"),"real hardware OpenGL");
    log<<"renderer "<<v.renderer<<" GL "<<v.version<<'\n';

    // ---- the live tree ------------------------------------------------------
    check(tree&&tree->objectName()=="modelTree"&&shell.modelDock->widget()==tree&&!shell.modelDock->windowTitle().contains("fixture"),
          "Model dock holds the live tree, not the fixture");
    check(item("model")&&item("model")->text(0).contains("mound.fe")&&value("model").contains("soapfilm"),"model node names the loaded datafile");
    check(value("parameters/angle")==published("angle")&&published("angle")=="90","parameters/angle shows the published 90");
    const auto counts=[&](const QString &k){return engine.stateValues.value("counts").toObject().value(k).toString();};
    check(value("elements/facets")==counts("facets")&&value("elements/vertices")==counts("vertices"),"element counts equal published counts");
    check(item("constraints/1")&&item("bodies/1"),"constraint and body nodes present");
    auto parameters=item("parameters");auto angle=item("parameters/angle");
    parameters->setExpanded(true);tree->setCurrentItem(angle);
    const auto before=history();
    for(int i=0;i<5;++i)shell.renderModelTree();
    check(history()==before&&ready(),"rebuilding the tree sends nothing");

    check(typeLine("angle := 45")&&wait([&]{return value("parameters/angle")=="45";}),"typed angle := 45 reads 45 in the tree");
    check(published("angle")=="45","tree value is the published value");
    check(item("parameters")==parameters&&parameters->isExpanded(),"Parameters expansion survives the update");
    check(item("parameters/angle")==angle&&tree->currentItem()==angle,"selected item kept, not recreated");
    check(typeLine("r")&&wait([&]{return value("elements/facets")==counts("facets");})&&counts("facets").toInt()>0,
          "after r the facet count node equals the published count");
    log<<"facets after r "<<counts("facets")<<" tree "<<value("elements/facets")<<'\n';

    // Double-click opens the owning panel; it sends nothing.
    const auto beforeOpen=history();
    // The tree dock shares a tab group with Author; show it as a user would.
    shell.modelDock->show();shell.modelDock->raise();QTest::qWait(100);
    auto open=[&](const QString &key){auto i=item(key);if(!i)return false;tree->scrollToItem(i);
        const auto r=tree->visualItemRect(i);
        // The press/release/double-click/release sequence a real double click
        // produces. QTest::mouseDClick left the global left button pressed.
        const QPoint c=r.center(),g=tree->viewport()->mapToGlobal(c);
        for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease,QEvent::MouseButtonDblClick,QEvent::MouseButtonRelease}) {
            QMouseEvent e(type,c,g,Qt::LeftButton,type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(tree->viewport(),&e);
        }
        QTest::qWait(50);
        log<<"open "<<key<<" tree visible "<<tree->isVisible()<<" rect "<<r.x()<<","<<r.y()<<" "<<r.width()<<"x"<<r.height()
           <<" activated "<<tree->property("modelTreeActivated").toString()<<'\n';
        return tree->property("modelTreeActivated").toString()==key;};
    check(open("parameters/angle")&&shell.modelPanelDock->isVisible()&&shell.findChild<QLineEdit *>("modelParameter_angle"),"parameter opens its Model panel field");
    item("elements")->setExpanded(true);
    check(open("elements/facets")&&wait([&]{return shell.browseType==ElementKey::Facet;})&&shell.selectionDock->isVisible(),"facet count opens the facet browser");
    check(settle()&&history()==beforeOpen,"opening items adds nothing to History");
    auto p=v.presentation;p.views={NamedView{"VP6 side",v.camera.dimension,v.camera.view}};v.setPresentation(p);
    check(item("views/VP6 side")!=nullptr,"saved view appears in the tree");

    // ---- context menu on an edge --------------------------------------------
    // An edge pixel chosen independently: the projected midpoint of a
    // published facet edge, accepted only where the click pick names it.
    const QRect cube=ViewCube::layout(v.rect()).cube.toAlignedRect().adjusted(-20,-20,20,20);
    auto edgePixel=[&](quint64 *id)->QPoint {
        for(const auto &f:v.snapshot().facets)for(int i=0;i<3;++i) {
            if(!f.edgeId[i])continue;
            double mid[3];for(int k=0;k<3;++k)mid[k]=(f.point[i][k]+f.point[(i+1)%3][k])/2;
            QPointF at;if(!v.projectPoint(mid,&at))continue;
            const QPoint pixel=at.toPoint();
            if(!v.rect().adjusted(40,40,-40,-120).contains(pixel)||cube.contains(pixel))continue;
            const auto pick=v.pickAt(pixel);
            if(pick.hit&&pick.type==ElementKey::Edge&&pick.id==f.edgeId[i]){*id=pick.id;return pixel;}
        }
        return QPoint(-1,-1);
    };
    quint64 edgeId=0;const QPoint edge=edgePixel(&edgeId);
    check(edge.x()>=0,"an edge pixel found from published geometry");
    QStringList offered;QString expected,sent,origin;bool refineEnabled=false;int selectedType=-1;
    const auto beforeRefine=history();
    QTimer::singleShot(0,&shell,[&] {
        wait([&]{return shell.contextMenu&&shell.contextMenu->isVisible();},10000);
        auto menu=shell.contextMenu.data();if(!menu)return;
        for(auto a:menu->actions())if(!a->isSeparator())offered<<a->text();
        auto refine=menu->findChild<QAction *>("context_mesh.refine_selected");
        refineEnabled=refine&&wait([&]{return refine->isEnabled();},20000);
        selectedType=shell.selection.type;
        // The Mesh panel's own preview of what its scoped Refine sends.
        if(auto preview=shell.findChild<QLabel *>("meshSelectedPreview"))
            for(const auto &line:preview->text().split('\n'))if(line.startsWith("refine "))expected=line;
        if(refine&&refineEnabled){menu->setActiveAction(refine);QTest::keyClick(menu,Qt::Key_Return);}
        else menu->close();
    });
    QTest::mouseClick(&v,Qt::RightButton,Qt::NoModifier,edge);
    check(settle(),"engine ready after the context action");
    // D-269 can append a separate saved state after the scoped edit.
    // Count the edit once and allow only that specific follow-up command.
    if(history()>beforeRefine) {
        const auto &edit=shell.historyRecords.at(beforeRefine);
        sent=edit.command; origin=edit.origin;
    }
    const bool saved=history()==beforeRefine+2 && shell.historyRecords.last().origin=="History state" &&
                     shell.historyRecords.last().command.startsWith("dump ");
    log<<"edge context menu: "<<offered.join(" | ")<<'\n'<<"panel preview "<<expected<<" sent "<<sent<<" origin "<<origin<<'\n';
    check(selectedType==ElementKey::Edge,"right click selected the edge through the click path");
    for(const auto &want:{"Inspect","Zoom to","Refine","Equiangulate","Delete","Dissolve","Set fixed","Unset fixed","Set colour...","Pop"})
        check(offered.contains(want),QString("edge menu offers %1").arg(want));
    check(refineEnabled,"Refine enabled once the engine confirms the selection");
    check(!expected.isEmpty()&&sent==expected&&origin=="Mesh refine (selection)"&&(history()==beforeRefine+1 || saved),
          "context Refine sends exactly the Mesh panel's scoped Refine command");

    // ---- stale selection after load ------------------------------------------
    quint64 staleId=0;const QPoint again=edgePixel(&staleId);
    QString disabledWhy,refusal,panelLabel;bool refusedRun=true;qsizetype beforeStale=0;bool enabledBefore=false,reloaded=false;
    QTimer::singleShot(0,&shell,[&] {
        wait([&]{return shell.contextMenu&&shell.contextMenu->isVisible();},10000);
        auto menu=shell.contextMenu.data();if(!menu)return;
        auto refine=menu->findChild<QAction *>("context_mesh.refine_selected");
        enabledBefore=refine&&wait([&]{return refine->isEnabled();},20000);
        reloaded=load("fe/mound.fe");
        wait([&]{return refine&&!refine->isEnabled();},5000);
        if(refine&&!refine->isEnabled())disabledWhy=refine->toolTip();
        beforeStale=history();
        // Choosing it anyway goes through the panel's own refusal.
        const auto lines=shell.transcript->toPlainText().count('\n');
        refusedRun=shell.runElementContextAction("mesh.refine_selected");
        const auto text=shell.transcript->toPlainText().split('\n');
        if(text.size()>lines)refusal=text.mid(lines).join('\n').trimmed();
        if(auto label=shell.findChild<QLabel *>("meshSelectionLabel"))panelLabel=label->text();
        menu->close();
    });
    QTest::mouseClick(&v,Qt::RightButton,Qt::NoModifier,again);
    QString why;shell.meshSelectionSelector(&why);
    log<<"stale tooltip "<<disabledWhy<<"\nstale refusal "<<refusal<<"\nmesh panel "<<panelLabel<<'\n';
    check(enabledBefore&&reloaded,"context action enabled before a load");
    // T4 (FIX-091): the open menu retires its items with its own reason; the
    // action itself, run anyway, is refused with the Mesh panel's reason.
    check(disabledWhy=="another model was loaded after the menu opened",
          "after load the open menu retires the action because another model was loaded");
    check(!refusedRun&&history()==beforeStale&&!why.isEmpty()&&
          refusal.contains("[Selection-scoped mesh operation not sent: "+why+"]")&&panelLabel.endsWith(why),
          "after load the old selection's action is refused with the Mesh panel's reason");
    check(item("model")&&item("model")->text(0).contains("mound.fe")&&value("parameters/angle")=="90","tree follows the reloaded model");
    const auto typedFrom=engine.stateGeneration;
    check(run("load "+Actions::quoteString(QFileInfo("fe/mound.fe").absoluteFilePath()))&&
          wait([&]{return engine.stateGeneration!=typedFrom&&item("model")&&item("model")->text(0)=="Model";}),
          "a typed load is shown unnamed, never with a stale datafile name");

    // ---- empty-space menu -------------------------------------------------------
    QStringList emptyItems;
    QTimer::singleShot(0,&shell,[&] {
        wait([&]{return shell.contextMenu&&shell.contextMenu->isVisible();},10000);
        if(auto menu=shell.contextMenu.data()){for(auto a:menu->actions())if(!a->isSeparator())emptyItems<<a->text().remove('&');menu->close();}
    });
    QTest::mouseClick(&v,Qt::RightButton,Qt::NoModifier,QPoint(8,8));
    log<<"empty-space menu: "<<emptyItems.join(" | ")<<'\n';
    for(const auto &want:{"Standard views","Fit model","Home","Set current as Home","Save view...","Visual style","Perspective (display only)","Ground grid","Section plane","Copy viewport image"})
        check(emptyItems.contains(want),QString("empty-space menu offers %1").arg(want));

    // ---- hover ------------------------------------------------------------------
    // A capture of exactly what a left click hands the shell, at a pixel.
    auto clickPick=[&](QPoint pixel) {
        Viewport::Pick got;auto keep=v.picked;v.picked=[&](const Viewport::Pick &p){got=p;};
        QTest::mouseClick(&v,Qt::LeftButton,Qt::NoModifier,pixel);v.picked=keep;return got;
    };
    auto hoverAt=[&](QPoint pixel) {
        const auto samples=v.hoverMilliseconds.size();
        QMouseEvent move(QEvent::MouseMove,pixel,v.mapToGlobal(pixel),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(&v,&move);
        return wait([&]{return v.hoverMilliseconds.size()>samples;},3000);
    };
    auto same=[](const Viewport::Pick &a,const Viewport::Pick &b) {
        if(a.hit!=b.hit)return false;
        if(!a.hit)return true;
        return a.type==b.type&&a.id==b.id&&a.transformIndex==b.transformIndex&&a.synthetic==b.synthetic;
    };
    QVector<QPoint> samples;
    {
        const auto &facets=v.snapshot().facets;
        for(int i=0;i<facets.size()&&samples.size()<12;i+=qMax(1,int(facets.size()/12))) {
            const auto &f=facets[i];
            const int corner=samples.size()%3;
            double at[3];
            for(int k=0;k<3;++k)at[k]=samples.size()%2?(f.point[0][k]+f.point[1][k]+f.point[2][k])/3:f.point[corner][k];
            QPointF pixel;if(v.projectPoint(at,&pixel)&&v.rect().adjusted(4,4,-4,-4).contains(pixel.toPoint())&&!cube.contains(pixel.toPoint()))samples<<pixel.toPoint();
        }
        for(int gx=1;samples.size()<16&&gx<=4;++gx)samples<<QPoint(v.width()*gx/5,v.height()/2);
        for(const QPoint corner:{QPoint(12,v.height()/2),QPoint(v.width()/2,12),QPoint(12,v.height()-12),QPoint(v.width()/3,v.height()-12)})
            if(samples.size()<20)samples<<corner;
    }
    check(settle()&&wait([&]{return v.hasSnapshot()&&engine.geometryGeneration==engine.stateGeneration;}),
          "engine settled and current geometry shown before hover sampling");
    log<<"before hover: buttons "<<int(QGuiApplication::mouseButtons())<<" active "<<v.hoverActive()<<" dragging "<<v.navigation.isDragging()
       <<" popup "<<(QApplication::activePopupWidget()!=nullptr)<<'\n';
    int agree=0,hits=0;
    for(const auto &pixel:samples) {
        const bool hovered=hoverAt(pixel);
        const auto hover=v.hover,direct=v.pickAt(pixel);
        const auto clicked=clickPick(pixel);
        // A click on a synthetic primitive selects nothing and a hover on one
        // marks nothing; both compare as "no element".
        auto element=[](Viewport::Pick p){if(p.synthetic)p=Viewport::Pick();return p;};
        const bool ok=hovered&&same(hover,element(direct))&&same(hover,element(clicked));
        agree+=ok;hits+=hover.hit;
        auto words=[](const Viewport::Pick &p){return p.hit?elementTypeWord(p.type)+" "+QString::number(p.id)+(p.synthetic?" synthetic":""):QString("miss");};
        log<<"hover "<<pixel.x()<<","<<pixel.y()<<" "<<words(hover)<<(ok?" equal":" DIFFERENT")
           <<(ok?QString():" (hover updated "+QString(hovered?"yes":"no")+", pickAt "+words(direct)+", click "+words(clicked)+")")<<'\n';
    }
    check(samples.size()==20&&agree==20,QString("hover equals the click pickAt at 20 sampled pixels (%1 equal, %2 hits)").arg(agree).arg(hits));
    check(hits>=8&&hits<20,"samples include elements and empty space");
    check(hoverAt(edge)&&v.hover.hit&&v.renderEvidence().hoverSegments()>0,"hovered element drawn in the hover token");
    check(wait([&]{return !v.property("hoverTip").toString().isEmpty();},3000)&&v.property("hoverTip").toString()==v.hoverText(v.hover)&&
          v.property("hoverTip").toString().startsWith(elementTypeWord(v.hover.type)+" "),"tooltip after 400 ms names the element");
    log<<"tooltip "<<v.property("hoverTip").toString()<<'\n';
    QTest::mousePress(&v,Qt::LeftButton,Qt::NoModifier,edge);
    QMouseEvent drag(QEvent::MouseMove,edge+QPoint(30,10),v.mapToGlobal(edge+QPoint(30,10)),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(&v,&drag);
    check(!v.hover.hit&&!v.hoverActive(),"hover off while dragging");
    QTest::mouseRelease(&v,Qt::LeftButton,Qt::NoModifier,edge+QPoint(30,10));
    check(settle(),"orbit gesture committed");

    // ---- hover timing on the 98304-facet fixture --------------------------------
    check(load("fe/cube.fe")&&run("'r'; 'r'; 'r'; 'r'; 'r'; 'r'")&&counts("facets")=="98304","98304 facet fixture");
    const auto geometry=engine.geometrySnapshots;
    check(run("showq")&&wait([&]{return engine.geometrySnapshots>geometry&&v.hasSnapshot();}),"98304 facet fixture displayed");
    check(value("elements/facets")=="98304","tree shows 98304 facets");
    log<<"large fixture snapshot facets "<<v.snapshot().facets.size()<<" edges "<<v.snapshot().edges.size()<<'\n';
    v.hoverMilliseconds.clear();
    int largeAgree=0,largeSamples=0;
    for(int i=0;i<60;++i) {
        const QPoint pixel(v.width()*(5+(i*37)%90)/100,v.height()*(5+(i*53)%90)/100);
        if(!hoverAt(pixel))continue;
        if(i%6==0){++largeSamples;largeAgree+=same(v.hover,[&]{auto p=v.pickAt(pixel);if(p.synthetic)p=Viewport::Pick();return p;}());}
    }
    auto times=v.hoverMilliseconds;std::sort(times.begin(),times.end());
    const double median=times.isEmpty()?INFINITY:(times.size()%2?times[times.size()/2]:(times[times.size()/2-1]+times[times.size()/2])/2);
    log<<"hover pickAt samples "<<times.size()<<" median ms "<<median<<" min "<<(times.isEmpty()?0:times.first())<<" max "<<(times.isEmpty()?0:times.last())<<'\n';
    check(times.size()>=50,"at least 50 timed hover picks on the large fixture");
    check(largeSamples>0&&largeAgree==largeSamples,"large-fixture hover equals pickAt");
    check(median<=8.0,QString("hover median %1 ms <= 8 ms at 98304 facets").arg(median,0,'f',3));

    log<<"RESULT "<<(passed?"PASS":"FAIL")<<" "<<count<<" checks\n";
    return passed?0:1;
}
