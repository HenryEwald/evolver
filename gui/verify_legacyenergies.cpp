// 21q gravity-family gate: widget entry, import, canonical source and CLI energy.
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "modelsettings.h"
#include "shell.h"

#include <QDir>
#include <QDockWidget>
#include <QCheckBox>
#include <QFile>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

using namespace Authoring;

int verifyLegacyEnergies(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
{
    Q_UNUSED(engineExecutable);
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &message) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<message<<'\n'; log.flush(); passed&=ok;
    };
    const QDir root(active.workingDirectory().isEmpty()?QDir::currentPath():active.workingDirectory());
    auto evidence=[&](const QString &name) { return QDir(directory).absoluteFilePath(name); };
    auto read=[&](const QString &path) {
        QFile f(QDir::isAbsolutePath(path)?path:root.filePath(path));
        return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
    };
    auto write=[&](const QString &path,const QByteArray &bytes) {
        QFile f(path); return f.open(QIODevice::WriteOnly|QIODevice::Truncate) && f.write(bytes)==bytes.size();
    };
    auto energy=[&](const QString &name,const QString &path) {
        QProcess process;
        auto env=QProcessEnvironment::systemEnvironment();
        env.insert("EVOLVERPATH",QDir::toNativeSeparators(root.filePath("fe"))+";"+
                                  QDir::toNativeSeparators(root.filePath("doc")));
        process.setProcessEnvironment(env);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.setWorkingDirectory(root.absolutePath());
        process.start(root.filePath("bin/evolver.exe"),{"-p1",path});
        process.write("printf \"21q energy %.17g\\n\", total_energy\nq\nq\n");
        process.closeWriteChannel();
        if(!process.waitForFinished(30000)) { process.kill(); process.waitForFinished(5000); }
        const auto bytes=process.readAll();
        write(evidence(name+".txt"),bytes);
        static const QRegularExpression value("21q energy ([-+0-9.eE]+)");
        const auto match=value.match(QString::fromUtf8(bytes));
        return match.hasMatch()?match.captured(1).toDouble():qQNaN();
    };
    auto close=[&](double a,double b) { return qIsFinite(a) && qIsFinite(b) && qAbs(a-b)<=1e-10*qMax(1.0,qAbs(a)); };
    auto regions=[&](const SourceDocument &source) {
        int n=0; for(const auto &r:source.opaqueRegions()) if(r.coverageId=="data.legacy_energies") ++n;
        return n;
    };
    check(read("planning/gui/validation/21p-quantity-methods/checks.txt").contains("RESULT PASS"),
          "21p prerequisite gate recorded PASS");
    for(const auto &name:{"mound","column","addload_example"}) {
        const auto path=QString("fe/%1.fe").arg(name);
        const auto imported=SourceDocument::importRoot(read(path),root.filePath(path));
        check(imported.currentTextValid() && regions(imported)==0 &&
              !imported.document().settings.gravityConstant.isEmpty(),name+QString(" imports a typed gravity value"));
        // The files have macros and read sections; a preserving patch keeps
        // their declarations while changing only gravity's value.
        auto changed=imported.document(); changed.settings.gravityConstant="0.5";
        QString why;
        const auto patched=SourceDocument::patchModel(read(path),imported.document(),changed,&why);
        const auto generated=evidence(QString(name)+"-generated.fe");
        check(patched && write(generated,*patched),name+QString(" gravity value patches in kept source: ")+why);
        if(!patched) continue;
        const auto again=SourceDocument::importRoot(*patched,generated);
        check(again.currentTextValid() && regions(again)==0 &&
              again.document().settings.gravityConstant=="0.5",name+QString(" patched source imports typed"));
        auto handwritten=read(path);
        const auto old=QByteArray("gravity_constant ")+imported.document().settings.gravityConstant.toUtf8();
        check(handwritten.replace(old,"gravity_constant 0.5")!=read(path),
              name+QString(" handwritten gravity variant prepared"));
        check(*patched==handwritten,name+QString(" preserving patch changes only the gravity value bytes"));
        const auto reference=evidence(QString(name)+"-handwritten.fe");
        write(reference,handwritten);
        check(close(energy(QString(name)+"-handwritten",reference),
                    energy(QString(name)+"-generated",generated)),
              name+QString(" patched and handwritten load energy agree within 1e-10"));
    }
    {
        const auto original=read("fe/crystal.fe");
        const auto imported=SourceDocument::importRoot(original,root.filePath("fe/crystal.fe"));
        check(imported.currentTextValid() && regions(imported)==0 &&
              imported.document().settings.legacyEnergies.value("wulff")=="octa.wlf",
              "crystal imports Wulff as a typed file declaration");
        auto changed=imported.document(); changed.settings.legacyEnergies["wulff"]="OCTA.WLF";
        QString why;
        const auto patched=SourceDocument::patchModel(original,imported.document(),changed,&why);
        const auto generated=evidence("crystal-generated.fe"),reference=evidence("crystal-handwritten.fe");
        check(patched && write(generated,*patched) && *patched==QByteArray(original).replace("\"octa.wlf\"","\"OCTA.WLF\""),
              "Wulff patch keeps the crystal file and spelling around the path: "+why);
        write(reference,QByteArray(original).replace("\"octa.wlf\"","\"OCTA.WLF\""));
        if(patched) check(close(energy("crystal-handwritten",reference),energy("crystal-generated",generated)),
                          "patched and handwritten crystal have equal native load energy");
        const auto canonical=evidence("crystal-canonical.fe");
        write(canonical,imported.document().emitCanonical().source);
        check(close(energy("crystal-canonical",canonical),energy("crystal-original",root.filePath("fe/crystal.fe"))),
              "canonical and original crystal have equal native load energy");
    }
    {
        const auto aliased=QByteArray("squared_curvature 0.5\n")+read("fe/cube.fe");
        const auto imported=SourceDocument::importRoot(aliased,root.filePath("fe/cube.fe"));
        check(imported.currentTextValid() && regions(imported)==0 &&
              imported.document().settings.legacyEnergies.value("square_curvature")=="0.5",
              "squared_curvature alias imports through canonicalKeyword");
        auto changed=imported.document(); changed.settings.legacyEnergies["square_curvature"]="0.25";
        QString why;
        const auto patched=SourceDocument::patchModel(aliased,imported.document(),changed,&why);
        check(patched && patched->startsWith("squared_curvature 0.25\n"),
              "editing an aliased modulus keeps its source spelling: "+why);
    }
    {
        const auto obsolete=QByteArray("surface_energy 1\n")+read("fe/cube.fe");
        const auto path=evidence("surface-energy-refused.fe"); write(path,obsolete);
        energy("surface-energy-refused",path);
        const auto imported=SourceDocument::importRoot(obsolete,root.filePath("fe/cube.fe"));
        check(!imported.currentTextValid() && regions(imported)==0 &&
              read(evidence("surface-energy-refused.txt")).contains("DATAFILE ERROR 1702"),
              "surface_energy is an engine-refused obsolete declaration (1702), diagnosed by import");
        const auto knot=SourceDocument::importRoot(QByteArray("knot_energy 1\n")+read("fe/knotty.fe"),
                                                    root.filePath("fe/knotty.fe"));
        check(!knot.currentTextValid() && regions(knot)==0,
              "bare knot_energy is a named method, diagnosed as an invalid header declaration");
    }
    const struct { const char *keyword,*value,*fixture; } cases[]={
        {"approximate_curvature","","fe/cube.fe"},
        {"square_curvature","0.5","fe/cube.fe"},
        {"square_gaussian_curvature","0.5","fe/cube.fe"},
        {"mean_curvature_integral","0.5","fe/cube.fe"},
        {"gauss_curvature","0.5","fe/cube.fe"},
        {"conducting_knot_energy","0.5","fe/knotty.fe"},
        {"insulating_knot_energy","0.5","fe/knotty.fe"}};
    for(const auto &item:cases) {
        const QString keyword=item.keyword;
        const auto header=QByteArray(item.keyword)+(QByteArray(item.value).isEmpty()?QByteArray():" "+QByteArray(item.value))+"\n";
        const auto source=header+read(item.fixture);
        const auto imported=SourceDocument::importRoot(source,root.filePath(item.fixture));
        check(imported.currentTextValid() && regions(imported)==0 &&
              imported.document().settings.legacyEnergies.contains(keyword),
              keyword+" imports as a typed declaration");
        const auto generated=evidence(keyword+"-generated.fe"),reference=evidence(keyword+"-handwritten.fe");
        if(keyword.endsWith("knot_energy")) {
            auto changed=imported.document(); changed.settings.legacyEnergies[keyword]="0.25";
            QString why;
            const auto patched=SourceDocument::patchModel(source,imported.document(),changed,&why);
            check(patched && write(generated,*patched),keyword+" preserves the knot fixture while patching its modulus: "+why);
            write(reference,QByteArray(source).replace(header,QByteArray(item.keyword)+" 0.25\n"));
        } else {
            write(generated,imported.document().emitCanonical().source); write(reference,source);
        }
        check(close(energy(keyword+"-handwritten",reference),energy(keyword+"-generated",generated)),
              keyword+" canonical and handwritten load energies agree within 1e-10");
    }
    EditorDocument document;
    QString why;
    check(document.openSource(read("fe/cube.fe"),root.filePath("fe/cube.fe"),&why),
          "cube source opens in the Author document");
    auto *previous=shell.authorDocument;
    shell.authorDocument=&document;
    auto *panel=shell.settingsPanel;
    check(panel!=nullptr,"Model settings panel exists");
    if(panel) {
        panel->refresh();
        panel->gravityConstant->setText("2");
        QTest::mouseClick(panel->applyGravity,Qt::LeftButton);
        check(document.model().settings.gravityConstant=="2","gravity field applies as an Author entry");
        const auto restored=ModelDocument::deserialize(document.model().serialize(),nullptr);
        check(restored && restored->settings.gravityConstant=="2","gravity value survives author JSON");
        const auto url=panel->gravityManual->property("manualUrl").toString();
        check(!url.isEmpty() && QFile::exists(QUrl(url).toLocalFile()),"gravity Manual link reaches datafile.htm");
        const auto generated=evidence("cube-gravity-generated.fe");
        write(generated,document.model().emitCanonical().source);
        const auto handwritten=evidence("cube-gravity-handwritten.fe");
        write(handwritten,QByteArray("gravity_constant 2\n")+read("fe/cube.fe"));
        check(close(energy("cube-handwritten",handwritten),energy("cube-generated",generated)),
              "widget-generated cube and handwritten gravity declaration have equal load energy");
        panel->legacyEnergyFields["square_curvature"]->setText("0.5");
        panel->approximateCurvature->setChecked(true);
        QTest::mouseClick(panel->applyLegacyEnergies,Qt::LeftButton);
        check(document.model().settings.legacyEnergies.value("square_curvature")=="0.5" &&
              document.model().settings.legacyEnergies.contains("approximate_curvature"),
              "curvature fields apply as an Author entry");
        const auto energies=ModelDocument::deserialize(document.model().serialize(),nullptr);
        check(energies && energies->settings.legacyEnergies==document.model().settings.legacyEnergies,
              "legacy energies survive author JSON");
        const auto widgetSource=evidence("cube-curvature-widget.fe");
        write(widgetSource,document.source());
        const auto widgetHandwritten=evidence("cube-curvature-handwritten.fe");
        write(widgetHandwritten,QByteArray("gravity_constant 2\napproximate_curvature\nsquare_curvature 0.5\n")+
                                read("fe/cube.fe"));
        const auto widgetImport=SourceDocument::importRoot(document.source(),widgetSource);
        check(widgetImport.currentTextValid() && regions(widgetImport)==0 &&
              widgetImport.document().settings.legacyEnergies.contains("approximate_curvature") &&
              widgetImport.document().settings.legacyEnergies.value("square_curvature")=="0.5",
              "curvature widget source reloads with typed declarations");
        check(close(energy("cube-curvature-widget",widgetSource),
                    energy("cube-curvature-handwritten",widgetHandwritten)),
              "curvature widget and handwritten cube energies agree within 1e-10");
        const auto *manual=panel->findChild<QPushButton *>("settingsEnergyManual_wulff");
        check(manual && QFile::exists(QUrl(manual->property("manualUrl").toString()).toLocalFile()),
              "Wulff manual link reaches datafile.htm");
        bool manuals=true;
        for(const auto &item:cases) {
            if(QByteArray(item.keyword)=="approximate_curvature") continue;
            const auto button=panel->findChild<QPushButton *>(QString("settingsEnergyManual_")+item.keyword);
            manuals &= button && QFile::exists(QUrl(button->property("manualUrl").toString()).toLocalFile());
        }
        const auto approxManual=panel->findChild<QPushButton *>("settingsApproximateCurvatureManual");
        manuals &= approxManual && QFile::exists(QUrl(approxManual->property("manualUrl").toString()).toLocalFile());
        const auto obsoleteManual=panel->findChild<QPushButton *>("settingsSurfaceEnergyManual");
        manuals &= obsoleteManual && QFile::exists(QUrl(obsoleteManual->property("manualUrl").toString()).toLocalFile());
        check(manuals,"every legacy energy capability and field has a reachable local manual page");
    }
    shell.authorDocument=previous;
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
