#include "shell.h"
#include "engine.h"
#include "theme.h"
#include "fluid/limitsearchpanel.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QTableWidget>
#include <QTextStream>
#include <QtTest/QTest>

int verifyLimitSearch(Shell &shell,Engine &engine,const QString &directory)
{
    using namespace Fluid;
    QDir().mkpath(directory);
    QFile file(directory+"/checks.txt");
    if(!file.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&file);
    bool pass=true;
    auto check=[&](bool ok,QString text){log<<(ok?"PASS ":"FAIL ")<<text<<'\n';log.flush();pass&=ok;return ok;};
    QScopedValueRollback<bool> autosave(shell.autosaveEnabled,false);
    if(!check(QGuiApplication::platformName()=="windows"&&shell.viewport->isValid()&&!shell.viewport->renderer.toLower().contains("software"),"native hardware OpenGL"))return 1;
    log<<"renderer "<<shell.viewport->renderer<<" DPR "<<shell.devicePixelRatioF()<<" Qt "<<qVersion()<<'\n';
    shell.setProperty("limitSearchDirectory",QDir(directory).absolutePath());
    shell.resize(1440,900);
    // G-2 pilot inputs, independent of the approved illustrative screens.
    auto d = FluidDesign::empty(); d.units.system = "dimensionless"; d.fluids[0].density = "1"; d.fluids[1].density = "0"; d.fluids[1].tension = "1";
    d.gravity.enabled = true; d.gravity.bond = "0"; d.gravity.direction = {"0", "0", "-1"}; d.acceleration.model = "both"; d.acceleration.omega = "2";
    d.mesh.targetLength = "0.4"; d.study.refinements = 1; d.study.iterations = 2000; d.study.tolerance = "1e-7"; d.study.convergenceIterations = 5000;
    Feature tank; tank.id = "tank"; tank.name = "Tank"; tank.kind = FeatureKind::DomedTank; tank.role = Role::Wall; tank.dims = {{"radius", "1"}, {"length", "0"}, {"low_aspect", "1"}, {"high_aspect", "1"}, {"wall", "0"}};
    Feature gas; gas.id = "gas"; gas.name = "Gas"; gas.kind = FeatureKind::Sphere; gas.role = Role::Gas; gas.fluid = d.fluids[1].id; gas.dims = {{"radius", "0.4"}};
    d.features={tank,gas};
    shell.applyDesignEdit(d,"G-2 signed load");
    shell.runDesignAction("design.limit_search");
    QTest::qWait(600);
    auto capture=[&](QString screen) {
        for(auto scheme:{Theme::Scheme::Dark,Theme::Scheme::Light}) {
            Theme::setOverride(scheme);
            Theme::apply(*qApp);
            QTest::qWait(250);
            auto name=screen+(scheme==Theme::Scheme::Dark?"-dark":"-light");
            auto image=shell.grab();
            check(image.save(directory+"/"+name+".png")&&image.size()==QSize(1440,900),name+" client capture");
        }
    };
    auto set=[&](QString key,QString value){
        if(auto e=shell.findChild<QLineEdit *>("limit_"+key))e->setText(value);
        else check(false,"missing "+key);
    };
    auto button=[&](QString name){return shell.findChild<QPushButton *>(name);};
    if(!check(button("limitRun")&&button("limitRun")->isVisible(),"Study opens Limit search"))return 1;
    set("lower","-1");set("upper","1");set("width","0.0625");set("plane","nan");set("tolerance","0.001");
    QTest::qWait(450);
    check(!button("limitRun")->isEnabled(),"nonfinite plane rejected");
    set("plane","0.413");
    QTest::qWait(450);
    capture("01");
    auto revision=engine.stateRevision;
    auto run=[&](bool captureLive){
        QTest::qWait(400);
        auto b=button("limitRun");
        if(!check(b&&b->isEnabled(),"valid job enabled"))return QJsonObject{};
        b->click();
        if(captureLive)capture("02");
        QElapsedTimer clock;clock.start();
        while(clock.elapsed()<1200000&&limitSearchEvidence(shell).isEmpty())QTest::qWait(100);
        auto result=limitSearchEvidence(shell);
        log<<"job "<<result["state"].toString()<<" "<<result["reason"].toString()<<" "<<result["error"].toString()<<'\n';
        return result;
    };
    auto result=run(true);
    QFile output(directory+"/g2.json");
    if(output.open(QIODevice::WriteOnly))output.write(QJsonDocument(result).toJson());
    auto b=result["bracket"].toObject();
    if(!check(result["qualified"].toBool()&&b["lower"].toString().toDouble()==0.375&&b["upper"].toString().toDouble()==0.4375,"G-2 crossing"))return 1;
    auto camera=shell.viewport->camera.view;
    shell.viewport->orbit(90,30);
    QTest::qWait(300);
    check(camera!=shell.viewport->camera.view,"camera actually moved");
    set("lower",b["lower"].toString());set("upper",b["upper"].toString());
    auto repeat=run(false);
    auto extent=[](QJsonObject r,QString value){
        for(auto v:r["probes"].toArray())if(v.toObject()["bond"].toString()==value)return v.toObject()["extreme"].toString();
        return QString();
    };
    for(auto key:{"lower","upper"}) {
        auto value=b[key].toString();
        auto z=extent(result,value);
        check(!z.isEmpty()&&extent(repeat,value)==z,"fresh model-frame extreme unchanged after orbit at Bo "+value);
    }
    QTest::qWait(400);
    if(!check(button("limitReview")&&button("limitReview")->isVisible(),"Review available"))return 1;
    button("limitReview")->click();
    QTest::qWait(800);
    if(auto reload=button("limitReload"))reload->click();
    auto status=shell.findChild<QLabel *>("limitVerification");
    check(status&&status->text().contains("verified"),"reload and verify immutable input and command hashes");
    for(auto key:{"lower","upper"}) {
        auto link=button(QString("limit_")+key+"_run");
        auto table=shell.findChild<QTableWidget *>("limitProbes");
        if(!check(link&&link->isVisible()&&link->isEnabled()&&table,"linked run available"))continue;
        link->click();
        check(table->currentRow()>=0&&table->item(table->currentRow(),1)->text()==b[key].toString(),"select "+QString(key));
    }
    capture("03");
    check(engine.stateRevision==revision,"no live model revision change");
    return pass?0:1;
}
