// 21t1 gate: the torus display mode (raw_cells, clipped, connected) as a
// visual startup setting.
//
// The engine has these as commands only (src/evalmore.c RAW_CELLS_,
// CLIPPED_CELLS_, CONNECTED_CELLS_), so the Model settings dock writes the
// chosen mode as the first line of the read section.  fe/twointor.fe, which
// keeps a read program (gogo), is opened in the Author; each mode is chosen
// in the dock, previewed, and the saved text is run in a real engine beside
// an independently written file with the command typed after `read`.  Both
// engines publish the same display mode, geometry counts, toggle values and
// energies, before and after evolution.  The kept text is patched in place:
// adding, changing and clearing the mode touch only that line, and the read
// program stays byte-identical.
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "modelsettings.h"
#include "shell.h"

#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

using namespace Authoring;

int verifyTorusDisplay(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition,int timeout=60000) {
        QElapsedTimer elapsed; elapsed.start();
        while(!condition() && elapsed.elapsed()<timeout) QTest::qWait(20);
        return condition();
    };
    auto click=[&](QPushButton *button) { QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(10); };
    const QDir root(active.workingDirectory().isEmpty()?QDir::currentPath():active.workingDirectory());
    auto readFile=[&](const QString &path) {
        QFile file(QDir::isAbsolutePath(path)?path:root.filePath(path));
        return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
    };
    auto evidence=[&](const QString &name) { return QDir(directory).absoluteFilePath(name); };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile file(evidence(name));
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(bytes)==bytes.size();
    };

    check(readFile("planning/gui/validation/21t-periodic/checks.txt").contains("RESULT PASS"),
          "21t prerequisite gate recorded RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    // ---- 1. the engine words and the manual ------------------------------------------
    const auto lex=QString::fromLatin1(readFile("src/datafile.lex"));
    check(lex.contains("{\"clipped\",CLIPPED_CELLS_}") && lex.contains("{\"clipped_cells\",CLIPPED_CELLS_}") &&
          lex.contains("{\"raw_cells\",RAW_CELLS_}") && lex.contains("{\"connected\",CONNECTED_CELLS_}") &&
          lex.contains("{\"connected_cells\",CONNECTED_CELLS_}"),
          "src/datafile.lex spells the modes raw_cells, clipped/clipped_cells and connected/connected_cells");
    const QString twoPath=root.filePath("fe/twointor.fe");
    const auto original=readFile("fe/twointor.fe");
    const QByteArray eol=original.contains("\r\n")?"\r\n":"\n";   // the worktree may check out CRLF
    const QByteArray marker="\nread"+eol;
    const auto readAt=original.indexOf(marker);
    const auto program=original.mid(readAt+marker.size());
    check(readAt>0 && program.contains("gogo := {"),"fe/twointor.fe keeps a read program (gogo) after `read`");

    shell.setAuthorMode(true);
    auto *panel=shell.settingsPanel;
    auto &document=*shell.authorDocument;
    check(panel && panel->torusDisplay && panel->torusDisplay->count()==4 &&
          panel->torusDisplay->itemData(0).toString().isEmpty() &&
          panel->torusDisplay->itemData(1).toString()=="raw_cells" &&
          panel->torusDisplay->itemData(2).toString()=="clipped" &&
          panel->torusDisplay->itemData(3).toString()=="connected",
          "the Model settings dock offers the engine default and the three display modes as a choice");
    const auto *manual=panel?panel->findChild<QPushButton *>("settingsTorusDisplayManual"):nullptr;
    const QUrl manualUrl(manual?manual->property("manualUrl").toString():QString());
    const auto toggle=readFile(manualUrl.toLocalFile());
    check(manual && manual->isEnabled() && manualUrl.isLocalFile() && manualUrl.fileName()=="toggle.htm" &&
          toggle.contains("<a name=\"clipped\"></a>") && toggle.contains("<a name=\"raw_cells\"></a>") &&
          toggle.contains("<a name=\"connected\"></a>"),
          "the display mode manual link opens the local doc/toggle.htm, which documents all three modes");
    shell.settingsDock->raise();

    // ---- 2. open twointor in the Author; choose each mode -----------------------------
    QString why;
    shell.confirmDiscard=[](const QString &) { return true; };
    check(document.openSource(original,twoPath,&why) && document.textPreserved() &&
          document.model().settings.torusDisplay.isEmpty(),
          "twointor opens in the Author with its text kept and no startup display mode");
    shell.renderAuthor();
    QHash<QString,QByteArray> saved;
    const QStringList modes={"raw_cells","clipped","connected"};
    for(const auto &mode:modes) {
        const int cursor=document.historyCursor();
        panel->torusDisplay->setCurrentIndex(panel->torusDisplay->findData(mode));
        click(panel->applyPeriodic);
        const auto text=document.source();
        const auto expected=original.left(readAt+marker.size())+mode.toUtf8()+eol+program;
        check(document.model().settings.torusDisplay==mode && document.historyCursor()==cursor+1 &&
              panel->status->text().startsWith("Periodic settings applied") && text==expected,
              "choosing "+mode+" in the dock is one Author entry that writes `"+mode+
              "` as the first read-section line; every other byte, the gogo program included, is unchanged");
        check(panel->periodicDomain->text().contains("display starts in "+mode+" mode"),
              "the periodic summary states the "+mode+" startup display");
        const auto again=SourceDocument::importRoot(text,twoPath);
        QString linked;
        for(const auto &link:again.links(again.document().authorId))
            if(link.role=="torus_display") linked=QString::fromUtf8(text.mid(link.byteBegin,link.byteEnd-link.byteBegin));
        check(again.currentTextValid() && again.opaqueRegions().isEmpty() &&
              again.document().settings.torusDisplay==mode && linked==mode && again.readSection() &&
              again.readSection()->hasCode,
              "the saved "+mode+" text imports the mode as a linked model setting; the read section is still a program");
        const auto generation=active.stateGeneration;
        click(shell.findChild<QPushButton *>("authorPreview"));
        check(wait([&] { return shell.authorValidation==nullptr; }) &&
              shell.findChild<QLabel *>("authorStatus")->text().contains("accepted") &&
              active.stateGeneration==generation,
              mode+": Preview accepts the text in a disposable engine; the active simulation is unchanged");
        saved.insert(mode,text);
        check(save("twointor-"+mode+"-generated.fe",text),"generated "+mode+" text saved as evidence");
    }

    // ---- 3. saved startup state: Author JSON, canonical emission ------------------------
    {
        const auto json=document.serializeDocument();
        EditorDocument reopened;
        check(reopened.openDocument(json,&why) && reopened.model().settings.torusDisplay=="connected" &&
              reopened.source()==document.source(),
              "the saved author document reopens with the connected startup mode and the same text");
        const auto canonical=document.model().emitCanonical().source;
        check(canonical.endsWith("\nread\nconnected\n") &&
              SourceDocument::importRoot(canonical,"canonical.fe").document().settings.torusDisplay=="connected",
              "canonical emission writes the mode after `read` and imports it back");
    }

    // ---- 4. real engines: generated against handwritten ----------------------------------
    struct Observed { QString published,manifest,edges,facets,toggles,energyLoad,energyEvolved,afterRaw; };
    auto run=[&](const QString &name,const QString &path) {
        Observed seen;
        Engine engine(nullptr);
        engine.options={"-p1"};
        engine.launch(engineExecutable,path,root.absolutePath());
        const bool loaded=wait([&] { return (engine.ready && engine.haveState) || engine.failed || engine.finished; }) &&
            engine.ready && !engine.failed;
        if(!loaded) { log<<name<<" did not load\n"; return seen; }
        seen.published=engine.stateValues.value("display").toObject().value("torus_display_mode").toString();
        auto submit=[&](const QString &command) {
            const bool sent=engine.submit(command);
            QTest::qWait(1);
            return sent && wait([&] { return (engine.ready && !engine.busy()) || engine.failed || engine.finished; });
        };
        auto print=[&](const QString &tag,const QString &command) {
            const auto start=engine.stdoutBytes.size();
            if(!submit(command)) return QString();
            // The printed line, not an echo of the format string.
            const QRegularExpression line(QRegularExpression::escape(tag)+" ([^\\n%]*) END");
            auto match=[&] { return line.match(QString::fromUtf8(engine.stdoutBytes.mid(start))); };
            wait([&] { return match().hasMatch(); },30000);
            const auto found=match();
            return found.hasMatch()?found.captured(1).trimmed():QString();
        };
        seen.toggles=print("V21T1T","printf \"V21T1T raw %g clipped %g connected %g END\\n\", raw_cells, clipped, "
                                    "connected");
        seen.energyLoad=print("V21T1E","printf \"V21T1E %.17g END\\n\", total_energy");
        // `showq` draws through the headless display (src/nulgraph.c), which
        // captures the geometry snapshot published at the next boundary.
        const auto before=engine.geometrySnapshot;
        submit("showq");
        wait([&] { return engine.geometrySnapshot>before; },15000);
        seen.manifest=engine.geometryManifest.value("torus_display_mode").toString();
        seen.edges=engine.geometryManifest.value("edge_count").toString();
        seen.facets=engine.geometryManifest.value("facet_count").toString();
        submit("r");
        submit("g 5");
        seen.energyEvolved=print("V21T1G","printf \"V21T1G %.17g END\\n\", total_energy");
        submit("raw_cells");
        seen.afterRaw=print("V21T1R","printf \"V21T1R raw %g clipped %g connected %g END\\n\", raw_cells, clipped, "
                                     "connected");
        wait([&] { return engine.stateValues.value("display").toObject().value("torus_display_mode").toString()=="raw"; },
             10000);
        seen.afterRaw+=" published "+engine.stateValues.value("display").toObject().value("torus_display_mode").toString();
        engine.stop(); wait([&] { return engine.finished; },10000);
        log<<name<<" published "<<seen.published<<" manifest "<<seen.manifest<<" edges "<<seen.edges<<" facets "
           <<seen.facets<<" toggles "<<seen.toggles<<" energy_load "<<seen.energyLoad<<" energy_r_g5 "
           <<seen.energyEvolved<<" after_raw_cells "<<seen.afterRaw<<'\n';
        return seen;
    };
    const QHash<QString,QString> published={{"raw_cells","raw"},{"clipped","clipped"},{"connected","connected"}};
    const QHash<QString,QString> toggles={{"raw_cells","raw 1 clipped 0 connected 0"},
        {"clipped","raw 0 clipped 1 connected 0"},{"connected","raw 0 clipped 0 connected 1"}};
    const auto defaults=run("default",twoPath);
    QHash<QString,QString> facetsByMode;
    for(const auto &mode:modes) {
        // Written independently of the Author: the command typed after `read`.
        QByteArray hand=original;
        hand.replace(marker,marker+mode.toUtf8()+eol);
        check(save("twointor-"+mode+"-handwritten.fe",hand),"handwritten "+mode+" file saved as evidence");
        const auto g=run(mode+"-generated",evidence("twointor-"+mode+"-generated.fe"));
        const auto h=run(mode+"-handwritten",evidence("twointor-"+mode+"-handwritten.fe"));
        check(g.published==published.value(mode) && h.published==g.published &&
              g.manifest==g.published && h.manifest==h.published,
              mode+": both real engines publish torus_display_mode \""+published.value(mode)+
              "\" in their state and geometry snapshots");
        check(g.toggles==toggles.value(mode) && h.toggles==g.toggles,
              mode+": the engine toggles read "+toggles.value(mode)+" in both engines");
        check(!g.facets.isEmpty() && g.edges==h.edges && g.facets==h.facets,
              mode+": the rendered geometry has the same edge and facet counts in both engines ("+g.edges+" edges, "+
              g.facets+" facets)");
        check(!g.energyLoad.isEmpty() && g.energyLoad==h.energyLoad && g.energyLoad==defaults.energyLoad &&
              g.energyEvolved==h.energyEvolved && g.energyEvolved==defaults.energyEvolved &&
              g.energyEvolved!=g.energyLoad,
              mode+": load and r; g 5 energies print identically (%.17g) in both engines and equal the default display "
              "run: the mode is display state only");
        check(g.afterRaw==h.afterRaw && g.afterRaw.startsWith("raw 1 clipped 0 connected 0") &&
              g.afterRaw.endsWith("published raw"),
              mode+": a later raw_cells command overrides the startup mode the same way in both engines");
        facetsByMode.insert(mode,g.facets);
    }
    check(defaults.published=="default" && facetsByMode.value("clipped")!=facetsByMode.value("raw_cells") &&
          facetsByMode.value("connected")!=facetsByMode.value("raw_cells"),
          "without a mode the engine publishes \"default\"; clipped and connected draw different facet counts "
          "from raw_cells, so each mode is observed in the rendered result");

    // ---- 5. Apply to the active simulation --------------------------------------------
    {
        const auto generation=active.stateGeneration;
        click(shell.findChild<QPushButton *>("authorApply"));
        check(wait([&] { return shell.authorValidation==nullptr && active.stateGeneration>generation &&
                                active.ready && active.haveState; }) &&
              active.stateValues.value("display").toObject().value("torus_display_mode").toString()=="connected",
              "Apply loads the connected text into the active simulation, which publishes torus_display_mode "
              "\"connected\"");
    }

    // ---- 6. kept-text edits: change, clear; refusals ------------------------------------
    {
        panel->torusDisplay->setCurrentIndex(panel->torusDisplay->findData("clipped"));
        click(panel->applyPeriodic);
        check(document.source()==saved.value("clipped"),
              "changing connected to clipped rewrites only the mode word");
        panel->torusDisplay->setCurrentIndex(0);
        click(panel->applyPeriodic);
        check(document.source()==original && document.model().settings.torusDisplay.isEmpty(),
              "choosing the engine default removes the line; the text is byte-identical to fe/twointor.fe");
        QByteArray spelled=original;
        spelled.replace(marker,marker+"clipped_cells  // start clipped"+eol);
        const auto alias=SourceDocument::importRoot(spelled,twoPath);
        check(alias.currentTextValid() && alias.document().settings.torusDisplay=="clipped",
              "the clipped_cells spelling imports as the clipped mode");
        auto changed=alias.document(); changed.settings.torusDisplay="connected";
        const auto patched=SourceDocument::patchModel(spelled,alias.document(),changed,&why);
        check(patched && *patched==QByteArray(original).replace(marker,marker+"connected  // start clipped"+eol),
              "a kept spelling is patched word only, its comment kept");
        QByteArray later=original;
        later.replace(marker,marker+"r"+eol+"clipped"+eol);
        check(SourceDocument::importRoot(later,twoPath).document().settings.torusDisplay.isEmpty(),
              "a mode command after other read-section code stays part of the program, not a startup setting");
    }
    {
        QByteArray noBodies=original.left(original.indexOf("\nbodies"))+eol+eol+"read"+eol;
        EditorDocument bare;
        bare.openSource(noBodies,"nobodies.fe",nullptr);
        auto s=bare.model().settings; s.torusDisplay="connected";
        const int cursor=bare.historyCursor();
        why.clear();
        check(!bare.setModelSettings(s,&why) && why.contains("1234") && bare.historyCursor()==cursor,
              "connected on a model without bodies is refused like the engine (warning 1234 keeps the mode)");
        log<<"refusal connected without bodies: "<<why<<'\n';
        EditorDocument cube;
        cube.openSource(readFile("fe/cube.fe"),root.filePath("fe/cube.fe"),nullptr);
        auto c=cube.model().settings; c.torusDisplay="clipped";
        bool warned=false;
        auto model=cube.model(); model.settings=c;
        for(const auto &d:model.validate())
            warned|=d.code=="torus_display" && d.severity==Diagnostic::Warning && d.message.contains("1254");
        check(warned && cube.setModelSettings(c,&why),
              "clipped on a non-periodic model is accepted with the engine's no-effect warning 1254");
    }
    shell.confirmDiscard=nullptr;
    shell.settingsDock->raise();
    QTest::qWait(150);
    check(shell.settingsDock->grab().save(evidence("torus-display-settings.png")),
          "Model settings dock screenshot saved as evidence");
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
