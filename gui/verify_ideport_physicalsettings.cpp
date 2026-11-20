// 21r: physical header settings and read-only identity metadata, on the CLI.
// Through the Editor (D-238 Task 34, ide-port-physical-settings; the Model
// settings panel is removed): a setting typed in the Editor and applied.
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/manualindex.h"
#include "shell.h"

#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

using namespace Authoring;

int verifyIdePortPhysicalSettings(Shell &shell,Engine &active,const QString &,const QString &directory)
{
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
    auto native=[&](const QString &name,const QByteArray &source) {
        const auto input=evidence(name+".fe"),dump=evidence(name+".dmp");
        if(!write(input,source)) return QByteArray();
        QProcess process;
        auto env=QProcessEnvironment::systemEnvironment();
        env.insert("EVOLVERPATH",QDir::toNativeSeparators(root.filePath("fe"))+";"+
                                  QDir::toNativeSeparators(root.filePath("doc")));
        process.setProcessEnvironment(env);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.setWorkingDirectory(root.absolutePath());
        process.start(root.filePath("bin/evolver.exe"),{"-p1",input});
        process.write(("printf \"21r energy %.17g\\n\", total_energy\n"+
                       QByteArray("dump \"")+QDir::fromNativeSeparators(dump).toUtf8()+"\"\nq\nq\n"));
        process.closeWriteChannel();
        if(!process.waitForFinished(30000)) { process.kill(); process.waitForFinished(5000); }
        const auto output=process.readAll();
        write(evidence(name+"-stdout.txt"),output);
        return output.contains("21r energy ")?read(dump):QByteArray();
    };
    auto energy=[&](const QString &name) {
        static const QRegularExpression number("21r energy ([-+0-9.eE]+)");
        const auto match=number.match(QString::fromUtf8(read(evidence(name+"-stdout.txt"))));
        return match.hasMatch()?match.captured(1).toDouble():qQNaN();
    };
    auto sameEnergy=[&](const QString &left,const QString &right) {
        const double a=energy(left),b=energy(right);
        return qIsFinite(a) && qIsFinite(b) && qAbs(a-b)<=1e-10*qMax(1.0,qAbs(a));
    };
    auto regions=[&](const SourceDocument &source) {
        int n=0; for(const auto &region:source.opaqueRegions())
            if(region.coverageId=="data.physical_settings" || region.coverageId=="data.identity_metadata") ++n;
        return n;
    };
    check(read("planning/gui/validation/21q-all/checks.txt").contains("RESULT PASS"),
          "21q prerequisite gate recorded PASS");
    const auto tank=read("fe/tankex.fe");
    const auto imported=SourceDocument::importRoot(tank,root.filePath("fe/tankex.fe"));
    check(imported.currentTextValid() && regions(imported)==0 &&
          imported.document().settings.physicalSettings.value("gap_constant")=="1",
          "tankex spring_constant imports as the typed gap constant without a source-only region");
    auto changed=imported.document(); changed.settings.physicalSettings["gap_constant"]="0.75";
    QString why;
    const auto patched=SourceDocument::patchModel(tank,imported.document(),changed,&why);
    const auto handwritten=QByteArray(tank).replace("SPRING_CONSTANT 1  //","SPRING_CONSTANT 0.75  //");
    check(patched && *patched==handwritten,"tankex preserves spring_constant spelling and patches only its value: "+why);
    if(patched) {
        const auto again=SourceDocument::importRoot(*patched,root.filePath("fe/tankex.fe"));
        check(again.currentTextValid() && regions(again)==0 &&
              again.document().settings.physicalSettings.value("gap_constant")=="0.75",
              "patched tankex reads back the same typed constant");
        const auto generatedDump=native("tankex-generated",*patched);
        const auto handwrittenDump=native("tankex-handwritten",handwritten);
        check(!generatedDump.isEmpty() && !handwrittenDump.isEmpty() &&
              generatedDump.contains("GAP_CONSTANT: 0.75") &&
              handwrittenDump.contains("GAP_CONSTANT: 0.75") &&
              sameEnergy("tankex-generated","tankex-handwritten"),
              "generated and handwritten tankex read back 0.75 with energy within 1e-10");
    }
    const auto cube=read("fe/cube.fe");
    const struct { const char *line,*key,*value,*dump; } cases[]={
        {"temperature 0.2","temperature","0.2","TEMPERATURE: 0.2"},
        {"merit_factor 0.8","merit_factor","0.8","MERIT_FACTOR: 0.8"},
        {"gap_constant 0.75","gap_constant","0.75","GAP_CONSTANT: 0.75"},
        {"homothety 1.5","homothety","1.5","HOMOTHETY 1.5"},
        {"mobility 2","mobility","2","MOBILITY"},
        {"normal_curvature","normal_curvature","","NORMAL_CURVATURE"},
        {"boundary_curvature","boundary_curvature","","BOUNDARY_CURVATURE"}};
    for(const auto &item:cases) {
        const auto source=QByteArray(item.line)+"\n"+cube;
        const auto sourceDoc=SourceDocument::importRoot(source,root.filePath("fe/cube.fe"));
        check(sourceDoc.currentTextValid() && regions(sourceDoc)==0 &&
              sourceDoc.document().settings.physicalSettings.contains(item.key) &&
              sourceDoc.document().settings.physicalSettings.value(item.key)==item.value,
              QString(item.key)+" imports into its typed field");
        const auto generated=sourceDoc.document().emitCanonical().source;
        const auto dump=native(QString(item.key)+"-generated",generated);
        const auto reference=native(QString(item.key)+"-handwritten",source);
        check(!dump.isEmpty() && !reference.isEmpty() && dump.contains(item.dump) &&
              reference.contains(item.dump) &&
              sameEnergy(QString(item.key)+"-generated",QString(item.key)+"-handwritten"),
              QString(item.key)+" reads back from generated and handwritten source within 1e-10 energy");
    }
    const auto tensorSource=QByteArray("mobility_tensor\n2 0 0\n0 3 0\n0 0 4\n")+cube;
    const auto tensor=SourceDocument::importRoot(tensorSource,root.filePath("fe/cube.fe"));
    check(tensor.currentTextValid() && regions(tensor)==0 &&
          tensor.document().settings.mobilityTensor.size()==3 &&
          tensor.document().settings.mobilityTensor[1][1]=="3","mobility_tensor imports as a 3 by 3 formula grid");
    const auto tensorDump=native("tensor-generated",tensor.document().emitCanonical().source);
    const auto tensorReference=native("tensor-handwritten",tensorSource);
    check(!tensorDump.isEmpty() && !tensorReference.isEmpty() &&
          tensorDump.contains("MOBILITY_TENSOR") && tensorDump.contains("2 0 0") &&
          tensorDump.contains("0 3 0") && tensorDump.contains("0 0 4") &&
          tensorReference.contains("MOBILITY_TENSOR") && tensorReference.contains("2 0 0") &&
          tensorReference.contains("0 3 0") && tensorReference.contains("0 0 4") &&
          sameEnergy("tensor-generated","tensor-handwritten"),
          "tensor generated and handwritten source read back all nine values in the real engine");

    // D-238 Task 34: the Model settings panel is removed; the temperature
    // line is typed in the Editor on a copy of the cube and applied (F5).
    shell.autosaveEnabled=false;
    shell.confirmDiscard=[](const QString &) { return true; };
    auto *ws=IdePort::enter(shell);
    const auto cubeCopy=evidence("cube.fe");
    write(cubeCopy,cube);
    QString openWhy;
    const int doc=IdePort::open(shell,cubeCopy,&openWhy);
    check(ws && doc>=0 && IdePort::bytes(shell,doc)==cube,"cube opens in the Editor with its exact bytes "+openWhy);
    if(doc>=0) {
        Ide::FeEditor *ed=ws->editorAt(doc);
        const bool typed=ed && ed->applyTextEdits({Ide::TextEdit{0,0,"temperature 0.2\n"}});
        const auto text=IdePort::bytes(shell,doc);
        const auto model=SourceDocument::importRoot(text,cubeCopy).document();
        const QByteArray eol=cube.contains("\r\n")?"\r\n":"\n";
        check(typed && text=="temperature 0.2"+eol+cube && model.settings.physicalSettings.value("temperature")=="0.2",
              "temperature 0.2 typed in the Editor is one line above the cube and imports into its typed field");
        const auto roundtrip=ModelDocument::deserialize(model.serialize(),nullptr);
        check(roundtrip && roundtrip->settings.physicalSettings==model.settings.physicalSettings,
              "physical values survive Author JSON");
        const bool applied=ws->save(doc,&openWhy) && IdePort::apply(shell,cubeCopy,60000,&openWhy);
        QString printed;
        const bool ran=applied && IdePort::runText(shell,"printf \"21r energy %.17g\n\", total_energy\n",60000,&printed,&openWhy);
        native("temperature-editor",text);
        static const QRegularExpression number("21r energy ([-+0-9.eE]+)");
        const auto m=number.match(printed);
        check(ran && m.hasMatch() && qAbs(m.captured(1).toDouble()-energy("temperature-editor"))<=1e-10*qMax(1.0,qAbs(energy("temperature-editor"))),
              "the Editor applies the text in the session, whose energy equals the CLI's within 1e-10 "+openWhy);
        QStringList missing;
        for(const auto &item:cases) if(!ws->manualIndex().find(item.key)) missing<<item.key;
        if(!ws->manualIndex().find("mobility_tensor")) missing<<"mobility_tensor";
        check(missing.isEmpty(),"each physical setting has a topic in the Editor's manual index (missing: "+missing.join(", ")+")");
    }
    const auto identity=SourceDocument::importRoot(QByteArray("evolver_version \"2.30\"\ntotal_time 3\n")+cube,
                                                   root.filePath("fe/cube.fe"));
    check(identity.currentTextValid() && regions(identity)==0 &&
          identity.document().settings.identityMetadata.value("total_time")=="3",
          "identity header values import as read-only metadata");
    if(ws) {
        QStringList missing;
        for(const auto &name:{"evolver_version","phasefile","total_time","phase","parameter_1",
                              "actual_volume","lagrange_multiplier","content_rank"})
            if(!ws->manualIndex().find(name)) missing<<name;
        log<<"identity words without a manual topic: "<<missing.join(", ")<<'\n';
        // The manual never names content_rank; the old link checked only that
        // datafile.htm exists. Its topic is the constraint declaration
        // section, which describes content integrands.
        check(missing==QStringList{"content_rank"} && ws->manualIndex().topic("datafile.htm","constraint decl"),
              "every identity metadata word but content_rank (absent from the manual) has a topic in the Editor's "
              "manual index; content_rank has the constraint declaration section");
    }
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
