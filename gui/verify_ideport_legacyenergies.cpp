// 21q gravity-family gate: typed entry, import, canonical source and CLI energy.
// D-238 Task 34 (ide-port-legacy-energies): the Model settings fields became
// header lines typed in the Editor.
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/manualindex.h"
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

int verifyIdePortLegacyEnergies(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    // D-238 Task 34: the Model settings dock's gravity and legacy energy
    // fields became the same header lines typed in the Editor.
    auto *ws=IdePort::enter(shell);
    QString why;
    const auto cube=read("fe/cube.fe");
    const auto generated=evidence("cube-gravity-editor.fe");
    write(generated,cube);
    const int doc=IdePort::open(shell,generated,&why);
    check(ws && doc>=0 && IdePort::bytes(shell,doc)==cube,"cube source opens in the Editor "+why);
    const QString first=QString::fromUtf8(cube).replace("\r\n","\n").section('\n',0,0)+"\n";
    const bool gravity=doc>=0 && IdePort::patch(shell,doc,first,"gravity_constant 2\n"+first) && ws->save(doc,&why);
    const auto handwritten=evidence("cube-gravity-handwritten.fe");
    write(handwritten,QByteArray("gravity_constant 2\n")+cube);
    const auto gravityModel=SourceDocument::importRoot(read(generated),generated).document();
    check(gravity && gravityModel.settings.gravityConstant=="2","gravity_constant 2 typed in the Editor is a typed setting "+why);
    const auto restored=ModelDocument::deserialize(gravityModel.serialize(),nullptr);
    check(restored && restored->settings.gravityConstant=="2","gravity value survives author JSON");
    check(ws && ws->manualIndex().find("gravity_constant"),"gravity_constant has a manual topic in the Editor's index");
    check(close(energy("cube-handwritten",handwritten),energy("cube-editor",generated)),
          "the Editor's cube and the handwritten gravity declaration have equal load energy");
    const bool curvature=IdePort::patch(shell,doc,"gravity_constant 2\n",
                                        "gravity_constant 2\napproximate_curvature\nsquare_curvature 0.5\n") &&
                         ws->save(doc,&why);
    const auto widgetHandwritten=evidence("cube-curvature-handwritten.fe");
    write(widgetHandwritten,QByteArray("gravity_constant 2\napproximate_curvature\nsquare_curvature 0.5\n")+cube);
    const auto editorSource=read(generated);
    const auto editorImport=SourceDocument::importRoot(editorSource,generated);
    // fe/cube.fe may have CRLF newlines; the typed lines take the file's.
    check(curvature && QString::fromUtf8(editorSource).replace("\r\n","\n")==
                       QString::fromUtf8(read(widgetHandwritten)).replace("\r\n","\n"),
          "approximate_curvature and square_curvature 0.5 typed in the Editor give the handwritten file "+why);
    const auto energies=ModelDocument::deserialize(editorImport.document().serialize(),nullptr);
    check(energies && energies->settings.legacyEnergies==editorImport.document().settings.legacyEnergies,
          "legacy energies survive author JSON");
    check(editorImport.currentTextValid() && regions(editorImport)==0 &&
          editorImport.document().settings.legacyEnergies.contains("approximate_curvature") &&
          editorImport.document().settings.legacyEnergies.value("square_curvature")=="0.5",
          "the Editor's curvature source reloads with typed declarations");
    const double cliEnergy=energy("cube-curvature-handwritten",widgetHandwritten);
    check(close(energy("cube-curvature-editor",generated),cliEnergy),
          "the Editor's and the handwritten curvature cube energies agree within 1e-10");
    {
        QString printed;
        const bool ran=IdePort::apply(shell,generated,120000,&why) &&
                       IdePort::runText(shell,"printf \"21q energy %.17g\\n\", total_energy\n",60000,&printed,&why);
        static const QRegularExpression value("21q energy ([-0-9.eE+]+)");
        const auto m=value.match(printed);
        check(ran && m.hasMatch() && close(m.captured(1).toDouble(),cliEnergy),
              "Apply in the session gives the CLI's load energy within 1e-10 ("+m.captured(1)+") "+why);
    }
    {
        QStringList missing;
        for(const auto &item:cases) if(!ws->manualIndex().find(item.keyword)) missing<<item.keyword;
        for(const auto &word: {"wulff","approximate_curvature"}) if(!ws->manualIndex().find(word)) missing<<word;
        check(missing.isEmpty(),"every legacy energy keyword has a manual topic in the Editor's index"+
              (missing.isEmpty()?QString():": missing "+missing.join(", ")));
    }
    if(auto *e=ws?ws->editorAt(doc):nullptr) e->setModified(false);
    IdePort::leave(shell);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
