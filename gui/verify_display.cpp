// Phase 17 acceptance: real Qt window, real GPU context, real isolated engine.
//
// What this gate is for: that the advanced display families reach the engine
// as its own commands, that the picture the GUI draws follows the engine's own
// published display state, that a transformation graphgen performed is not
// performed a second time here, and that a displayed copy of an element still
// selects that element.
#include "actions.h"
#include "verifysettle.h"
#include "engine.h"
#include "shell.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QOpenGLContext>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>
#include <QMap>
#include <QSet>
#include <cmath>

int verifyDisplay(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log << (ok?"PASS ":"FAIL ") << name << '\n'; log.flush(); passed &= ok;
    };
    auto wait=[&](auto condition) {
        QElapsedTimer timer; timer.start();
        while(!condition() && !engine.failed && timer.elapsed()<120000) QTest::qWait(20);
        return condition() && !engine.failed;
    };
    auto ready=[&] { return wait([&] { return engine.ready && !engine.busy(); }); };
    auto settle=[&] { QTest::qWait(150); ready(); QTest::qWait(80);
                      shell.viewport->repaint(); QTest::qWait(40); };
    auto open=[&](const QString &path) {
        const auto generation=engine.stateGeneration;
        return shell.openModel(QFileInfo(path).absoluteFilePath()) && ready() &&
            wait([&] { return engine.haveState && engine.stateGeneration>generation &&
                engine.stateValues.value("model_present").toBool(); });
    };
    auto typed=[&](const QString &command) {
        shell.input->setText(command); QTest::keyClick(shell.input,Qt::Key_Return);
        return ready();
    };
    auto display=[&] { return engine.stateValues.value("display").toObject(); };
    auto manifest=[&] { return engine.geometryManifest; };
    auto snapshot=[&]() -> const Snapshot & { return shell.viewport->snapshot(); };
    // Wait for a geometry snapshot newer than the one already drawn.
    auto redrawn=[&](quint64 before) {
        return wait([&] { return engine.geometrySnapshot>before; });
    };

    check(shell.isVisible() && shell.windowHandle()->isExposed(),
          "real window is exposed");
    check(shell.viewport->isValid() && shell.viewport->context() &&
          shell.viewport->context()->isValid(),"real OpenGL context is active");
    log << "renderer " << shell.viewport->renderer << '\n'
        << "gl version " << shell.viewport->version << '\n';

    // ---- 1. the engine publishes its display state -------------------------
    // Under load the window is up before the engine has read its startup model,
    // and Open refuses until then (FIX-148).
    log << "startup settled " << Verify::settled(shell,engine) << '\n';
    check(open("fe/cube.fe"),"soapfilm fixture loads"); settle();
    const auto block=display();
    const QStringList required={"clip_view","slice_view","clip_coeff","slice_coeff",
        "torus_display_mode","transforms","transform_count","transform_depth",
        "edges_shown","hidden_surface","facet_colors","shading","backcull",
        "interp_normals","thickness","labels","view_4d","smooth_graph",
        "bezier_basis","circular_arc_draw","string_curve_tolerance"};
    bool complete=!block.isEmpty();
    for(const auto &key : required) complete = complete && block.contains(key);
    check(complete,"the engine publishes a complete display block");
    check(shell.viewport->display().known,
          "the renderer is driven by the engine's published display state");
    const auto revision=engine.stateRevision;
    const auto before=display();
    check(engine.queryState() && ready() && engine.stateRevision==revision,
          "querying display state is inert"); settle();
    check(display()==before,"the display block repeats exactly without redrawing");

    // ---- 2. every implemented control is a previewable registry entry ------
    QStringList displayIds;
    for(const auto &action : Actions::all())
        if(action.id.startsWith("display.")) displayIds << action.id;
    check(displayIds.size()>=30,
          QString("the registry carries the phase-17 display families (%1 entries)")
              .arg(displayIds.size()));
    const auto docRoot=Actions::documentationRoot();
    // 21ah1 adds a file picker whose empty default deliberately needs user
    // input. Exercise its preview with a real fixture, like a chosen file.
    const auto palettePath=QFileInfo(directory+"/preview.map").absoluteFilePath();
    QFile palette(palettePath);
    if(palette.open(QIODevice::WriteOnly)) { palette.write("1 0 0 1\n"); palette.close(); }
    bool previewable=true,documented=true;
    for(const auto &id : displayIds) {
        const auto *spec=Actions::find(id);
        QString error;
        auto values=Actions::defaults(*spec);
        for(const auto &parameter : spec->parameters)
            if(parameter.kind==ParamSpec::FilePath) values[parameter.id]=palettePath;
        const auto command=Actions::preview(*spec,values,&error);
        if(command.isEmpty() || !error.isEmpty()) { previewable=false; log
            << "no preview for " << id << ": " << error << '\n'; }
        if(Actions::manualPath(*spec,docRoot).isEmpty()) { documented=false; log
            << "no local manual page for " << id << '\n'; }
    }
    check(previewable,"every display control previews an exact Evolver command");
    check(documented,"every display control has a local manual target");
    log << "clip preview: " << Actions::preview(*Actions::find("display.clip_coeff"),
        {{"plane","1"},{"index","4"},{"value","0.35"}},nullptr) << '\n';
    log << "edges preview: " << Actions::preview(*Actions::find("display.edges"),{},nullptr) << '\n';

    // ---- 3. clipping happens once, in the engine ---------------------------
    const auto unclipped=snapshot().facets.size();
    quint64 mark=engine.geometrySnapshot;
    check(shell.runDisplayAction("display.clip_coeff",
          {{"plane","1"},{"index","1"},{"value","1"}},"acceptance") && ready(),
          "a clip-plane coefficient is set through the registry"); settle();
    check(shell.runDisplayAction("display.clip_coeff",
          {{"plane","1"},{"index","4"},{"value","0.5"}},"acceptance") && ready(),
          "the clip-plane constant is set through the registry"); settle();
    const auto clipRow=display().value("clip_coeff").toArray().at(0).toArray();
    check(clipRow.at(0).toString()=="1" && clipRow.at(3).toString()=="0.5",
          "the engine publishes the applied clip coefficients exactly");
    mark=engine.geometrySnapshot;
    check(shell.runDisplayAction("display.clip_view",{{"state","on"}},"acceptance") &&
          ready() && redrawn(mark),"clip_view is turned on through the registry"); settle();
    check(manifest().value("transforms_applied").toArray()
              .contains(QJsonValue("clip_view")),
          "the manifest says the engine already applied the clipping");
    // Every published point is on the visible side of x <= 0.5, and the
    // client has not clipped anything itself: if it had, the primitive count
    // would fall again on a second decode of the same bytes.
    double worst=-1;
    for(const auto &f : snapshot().facets)
        for(int i=0;i<3;++i) worst=qMax(worst,f.point[i][0]-0.5);
    log << "greatest excursion past the clip plane: " << worst << '\n';
    check(worst<=1e-9,"every published point is on the engine's visible side");
    const auto clipped=snapshot().facets.size();
    log << "facets " << unclipped << " -> " << clipped << " under clip_view\n";
    check(clipped>0 && clipped!=unclipped,"clipping changed what the engine published");
    shell.renderGeometry();
    check(int(snapshot().facets.size())==clipped,
          "re-consuming the same snapshot clips nothing a second time");
    // Clipped geometry introduces cut corners with no source vertex. They must
    // not become editable identities.
    int synthetic=0;
    for(const auto &f : snapshot().facets)
        for(int i=0;i<3;++i) if(!f.vertexId[i]) ++synthetic;
    log << "synthetic clipped corners: " << synthetic << '\n';
    if(synthetic>0) {
        Viewport::Pick pick; pick.hit=true; pick.type=ElementKey::Vertex;
        pick.id=0; pick.synthetic=true;
        shell.selectFromPick(pick);
        check(!shell.selection.isSet(),
              "a synthetic clipped point cannot be selected as an engine element");
    } else {
        log << "note: this fixture produced no synthetic clipped corner\n";
    }
    mark=engine.geometrySnapshot;
    check(shell.runDisplayAction("display.clip_view",{{"state","off"}},"acceptance") &&
          ready(),"clip_view is turned off again"); settle();

    // ---- 4. slicing -------------------------------------------------------
    check(shell.runDisplayAction("display.slice_coeff",
          {{"index","1"},{"value","1"}},"acceptance") && ready() &&
          shell.runDisplayAction("display.slice_coeff",
          {{"index","4"},{"value","0.5"}},"acceptance") && ready(),
          "slice coefficients are set through the registry"); settle();
    mark=engine.geometrySnapshot;
    check(shell.runDisplayAction("display.slice_view",{{"state","on"}},"acceptance") &&
          ready() && redrawn(mark),"slice_view is turned on through the registry"); settle();
    check(manifest().value("transforms_applied").toArray()
              .contains(QJsonValue("slice_view")),
          "the manifest says the engine already took the cross-section");
    check(display().value("slice_view").toBool(),
          "the engine publishes slice_view as applied");
    check(shell.runDisplayAction("display.slice_view",{{"state","off"}},"acceptance") &&
          ready(),"slice_view is turned off again"); settle();

    // ---- 5. labels --------------------------------------------------------
    check(display().value("labels").toString()!="id","labels start off");
    mark=engine.geometrySnapshot;
    check(shell.runDisplayAction("display.labels",{{"state","on"}},"acceptance") &&
          ready(),"element-number labels are turned on through the registry"); settle();
    check(display().value("labels").toString()=="id",
          "the engine publishes labelflag as element-id labels");
    shell.viewport->repaint(); QTest::qWait(60);
    const auto texts=shell.viewport->labelTexts();
    log << "labels drawn: " << texts.size() << '\n';
    check(!texts.isEmpty(),"the renderer draws the labels the engine asked for");
    const auto counts=engine.stateValues.value("counts").toObject();
    const int facetCount=counts.value("facets").toString().toInt();
    bool inRange=true;
    for(const auto &text : texts) {
        bool numeric=false; const int value=text.toInt(&numeric);
        if(!numeric || value<1) inRange=false;
    }
    check(inRange && texts.contains(QString::number(facetCount)),
          "label text is the interpreter's own 1-based element index");
    check(shell.runDisplayAction("display.labels",{{"state","off"}},"acceptance") &&
          ready(),"labels are turned off again"); settle();
    shell.viewport->repaint(); QTest::qWait(60);
    check(shell.viewport->paintedLabels()==0,
          "turning labels off removes them from the picture");

    // ---- 6. oriented front and back colours -------------------------------
    check(open("fe/phelanc.fe"),"the oriented two-sided fixture loads"); settle();
    int twoSided=0;
    for(const auto &f : snapshot().facets)
        if(f.backColor!=f.color && f.backColor!=EvolverDisplay::clear) ++twoSided;
    log << "facets with a distinct back colour: " << twoSided << '\n';
    check(twoSided>0,"the engine publishes distinct front and back facet colours");
    shell.viewport->repaint(); QTest::qWait(60);
    const int painted=shell.viewport->paintedTriangles();
    const int visible=[&] {
        int n=0;
        for(const auto &f : snapshot().facets)
            if(f.color!=EvolverDisplay::clear && f.color!=EvolverDisplay::unshown) ++n;
        return n;
    }();
    log << "painted triangles " << painted << " for " << visible
        << " visible facets, " << twoSided << " of them two-sided\n";
    check(painted==visible+twoSided,
          "a two-sided facet is painted once per side, in its own colour");
    mark=engine.geometrySnapshot;
    check(shell.runDisplayAction("display.facet_colors",{{"state","off"}},"acceptance") &&
          ready(),"facet_colors is turned off through the registry"); settle();
    check(!shell.viewport->display().facetColors,
          "the renderer follows the engine's facet_colors setting");
    check(shell.runDisplayAction("display.facet_colors",{{"state","on"}},"acceptance") &&
          ready(),"facet_colors is turned on again"); settle();
    check(shell.runDisplayAction("display.backcull",{{"state","on"}},"acceptance") &&
          ready(),"backcull is turned on through the registry"); settle();
    check(display().value("backcull").toBool() && shell.viewport->display().backcull,
          "the renderer follows the engine's backcull setting");
    check(shell.runDisplayAction("display.backcull",{{"state","off"}},"acceptance") &&
          ready(),"backcull is turned off again"); settle();

    // ---- 7. periodic and symmetry copies, expanded once -------------------
    const int plain=int(snapshot().facets.size());
    mark=engine.geometrySnapshot;
    check(typed("transform_depth := 2; transforms on") && redrawn(mark),
          "view transforms are generated and shown"); settle();
    check(manifest().value("transforms_shown").toBool() &&
          manifest().value("transforms_applied").toArray()
              .contains(QJsonValue("view_transform_copies")),
          "the manifest says the engine already expanded the copies");
    const int expanded=int(snapshot().facets.size());
    const int copies=manifest().value("transform_count").toString().toInt();
    log << "facets " << plain << " -> " << expanded << " for "
        << copies << " transforms\n";
    check(copies>1 && expanded>plain,"the engine published the expanded copies");
    check(expanded%plain==0 && expanded/plain<=copies,
          "the copies were expanded exactly once, not once per pass");
    QSet<int> indices;
    for(const auto &f : snapshot().facets) indices.insert(f.transformIndex);
    log << "distinct transform indices: " << indices.size() << '\n';
    check(indices.size()>1,"copies carry distinct view_transforms[] indices");

    // Picking the original and a displayed copy of the same facet must answer
    // with the same engine element and with each copy's own index. Copies
    // overlap on screen, so a pick lands on whichever copy is nearest at that
    // pixel; the scan below takes the pairs the picture actually offers.
    QMap<quint64,QSet<int>> drawnCopies;
    for(const auto &f : snapshot().facets)
        if(f.facetId) drawnCopies[f.facetId].insert(f.transformIndex);
    int sharedSources=0;
    for(auto it=drawnCopies.constBegin();it!=drawnCopies.constEnd();++it)
        if(it.value().size()>1) ++sharedSources;
    log << "source facets drawn as more than one copy: " << sharedSources << '\n';
    check(sharedSources>0,"the same source facet reaches the display more than once");

    // Pick at the centroid of each drawn primitive in a bounded sample. Every
    // pick must answer with a primitive the engine actually published - its
    // own source element and its own copy index - and across the sample one
    // source facet must be reached through more than one copy.
    auto pickCentroid=[&](const Snapshot::Facet &f) {
        double at[3];
        for(int k=0;k<3;++k) at[k]=(f.point[0][k]+f.point[1][k]+f.point[2][k])/3;
        QPointF pixel;
        if(!shell.viewport->projectPoint(at,&pixel)) return Viewport::Pick();
        return shell.viewport->pickAt(pixel.toPoint());
    };
    QSet<quint64> publishedFacets,publishedEdges,publishedVertices;
    QSet<QString> publishedFacetCopies;
    for(const auto &f : snapshot().facets) {
        publishedFacets.insert(f.facetId);
        publishedFacetCopies.insert(QString::number(f.facetId)+"@"+
                                    QString::number(f.transformIndex));
        for(int i=0;i<3;++i) {
            publishedEdges.insert(f.edgeId[i]);
            publishedVertices.insert(f.vertexId[i]);
        }
    }
    for(const auto &e : snapshot().edges) {
        publishedEdges.insert(e.edgeId);
        for(int i=0;i<2;++i) publishedVertices.insert(e.vertexId[i]);
    }
    QMap<quint64,QSet<int>> pickedCopies;
    int picks=0,hits=0;
    bool everyPickPublished=true;
    Viewport::Pick lastCopyPick;
    for(const auto &f : snapshot().facets) {
        if(++picks>400) break;
        const auto pick=pickCentroid(f);
        if(!pick.hit) continue;
        ++hits;
        const bool published=
            pick.type==ElementKey::Facet ? publishedFacets.contains(pick.id) :
            pick.type==ElementKey::Edge ? publishedEdges.contains(pick.id) :
            publishedVertices.contains(pick.id);
        if(!published) everyPickPublished=false;
        if(pick.type==ElementKey::Facet) {
            if(!publishedFacetCopies.contains(QString::number(pick.id)+"@"+
                    QString::number(pick.transformIndex))) everyPickPublished=false;
            pickedCopies[pick.id].insert(pick.transformIndex);
            if(pick.transformIndex>0) lastCopyPick=pick;
        }
    }
    quint64 reachedTwice=0;
    for(auto it=pickedCopies.constBegin();it!=pickedCopies.constEnd();++it)
        if(it.value().size()>1) reachedTwice=it.key();
    log << picks << " sample picks, " << hits << " hits, "
        << pickedCopies.size() << " distinct source facets picked; source "
        << reachedTwice << " reached through "
        << pickedCopies.value(reachedTwice).size() << " copy indices\n";
    check(everyPickPublished,"every pick answers with a published primitive's own "
                             "source element and copy index");
    check(reachedTwice!=0,
          "picking an original and a displayed copy both answer with the same "
          "source element, each reporting its own copy index");
    check(lastCopyPick.hit,"a transformed copy is reachable with the pointer");
    if(lastCopyPick.hit) {
        shell.selectFromPick(lastCopyPick); settle();
        check(shell.selection.packedId==lastCopyPick.id &&
              shell.selection.transformIndex==lastCopyPick.transformIndex,
              "selecting a copy selects the source element and records the copy");
    }
    check(typed("transforms off") && ready(),"view transforms are hidden again"); settle();

    // ---- 8. periodic wrapping on a torus model ----------------------------
    check(open("fe/twointor.fe"),"the periodic fixture loads"); settle();
    check(manifest().value("transforms_applied").toArray()
              .contains(QJsonValue("torus_wrap")),
          "the manifest says the engine already wrapped the torus");
    const auto caps=engine.stateValues.value("capabilities").toObject();
    check(caps.value("torus").toBool(),"the engine publishes the torus capability");
    auto torusApply=shell.findChild<QPushButton *>("displayTorusApply");
    check(torusApply && torusApply->isEnabled(),
          "the periodic mode control is available for a periodic model");
    const int rawFacets=int(snapshot().facets.size());
    mark=engine.geometrySnapshot;
    check(shell.runDisplayAction("display.torus_mode",{{"mode","clipped_cells"}},
          "acceptance") && ready() && redrawn(mark),
          "the periodic display mode is changed through the registry"); settle();
    check(display().value("torus_display_mode").toString()=="clipped" &&
          manifest().value("torus_display_mode").toString()=="clipped",
          "state and geometry manifest agree on the applied periodic mode");
    log << "torus facets " << rawFacets << " -> " << snapshot().facets.size()
        << " in clipped mode\n";
    bool mapped=true;
    for(const auto &f : snapshot().facets) if(!f.facetId) mapped=false;
    check(mapped,"every wrapped primitive still names its source facet");

    // ---- 9. higher-order display ------------------------------------------
    check(open("fe/quad.fe"),"the curved fixture loads"); settle();
    const int linear=int(snapshot().facets.size());
    mark=engine.geometrySnapshot;
    check(typed("quadratic") && redrawn(mark),"the model is switched to quadratic");
    settle();
    const int curved=int(snapshot().facets.size());
    log << "facets " << linear << " -> " << curved << " tessellated\n";
    check(manifest().value("model_type").toString()=="quadratic" && curved>linear,
          "the engine tessellates the curved model for display");
    bool curvedMapped=true;
    for(const auto &f : snapshot().facets) if(!f.facetId) curvedMapped=false;
    check(curvedMapped,"every tessellated primitive still names its source facet");
    mark=engine.geometrySnapshot;
    check(shell.runDisplayAction("display.string_curve_tolerance",{{"value","20"}},
          "acceptance") && ready(),"the curved-edge tolerance is set through the registry");
    settle();
    check(display().value("string_curve_tolerance").toString()=="20",
          "the engine publishes the applied curved-edge tolerance");

    // ---- 10. unsupported capability is visible, not approximated ----------
    check(open("fe/cube.fe"),"the fixture reloads for the availability checks"); settle();
    auto modeButton=shell.findChild<QPushButton *>("displayTorusApply");
    check(modeButton && !modeButton->isEnabled(),
          "the periodic mode control is unavailable for a non-periodic model");
    check(modeButton->toolTip().contains("torus"),
          "the unavailable periodic control names the capability it needs");
    auto unsupported=shell.findChild<QLabel *>("displayUnsupported");
    check(unsupported && unsupported->text().contains("labelflag original") &&
          unsupported->text().contains("facetshow_flag"),
          "backend-only and unsupported display behavior is stated, not approximated");

    // ---- 11. visibility flips are the engine's own graphics command -------
    const bool edgesBefore=display().value("edges_shown").toBool();
    const auto previousObserver=engine.controlSent;
    QStringList submissions;
    engine.controlSent=[&](const QJsonObject &frame) {
        if(previousObserver) previousObserver(frame);
        const auto type=frame.value("message_type").toString();
        const auto text=frame.value("payload").toObject().value("text").toString();
        log << "request " << frame.value("request_id").toString() << ' ' << type << ' ' << text << '\n';
        if(type=="submit_input") submissions.append(text);
    };
    // Capture only the synchronous action. Event processing can submit other commands.
    auto toggleEdges=[&](QStringList &sent) {
        log << "action display.edges\n";
        const auto start=submissions.size();
        const bool accepted=shell.runDisplayAction("display.edges",{},"acceptance");
        sent=submissions.mid(start);
        return accepted && ready();
    };
    QStringList firstToggle,secondToggle;
    check(toggleEdges(firstToggle),
          "the edge-visibility graphics command is sent through the registry"); settle();
    check(display().value("edges_shown").toBool()!=edgesBefore,
          "the engine flipped its own edgeshow flag");
    check(shell.viewport->display().edgesShown==display().value("edges_shown").toBool(),
          "the renderer follows the engine's edge-visibility flag");
    log << "after first toggle: " << shell.lastDispatched << '\n';
    check(toggleEdges(secondToggle),
          "the flip is undone with the same command"); settle();
    check(display().value("edges_shown").toBool()==edgesBefore,
          "the flag returned to the state the engine started in");
    log << "after second toggle: " << shell.lastDispatched << '\n';
    check(shell.viewport->display().edgesShown==edgesBefore,
          "the renderer restored the original edge visibility");
    const auto beforePrint=submissions.size();
    check(shell.dispatch("print 123","acceptance") && submissions.size()==beforePrint+1 &&
          submissions.last()=="print 123" && shell.lastDispatched=="print 123" && ready(),
          "an unrelated print replaces the latest dispatch");
    engine.controlSent=previousObserver;
    const QStringList expectedEdges={"show_trans \"e\""};
    check(firstToggle==expectedEdges && secondToggle==expectedEdges,
          "the control sent exactly the engine's own graphics command");

    // ---- 12. a value being edited survives the next snapshot --------------
    // renderDisplay refreshed every field from each published snapshot, so a
    // value typed before pressing its Apply was replaced, and Apply then sent
    // the engine's old value.
    auto thickness=shell.findChild<QLineEdit *>("displayThickness");
    auto depth=shell.findChild<QSpinBox *>("displayTransformDepth");
    check(thickness && depth,"the thickness and transform-depth fields exist");
    if(thickness && depth) {
        thickness->setFocus(); thickness->selectAll();
        QTest::keyClicks(thickness,"0.25");
        depth->setValue(depth->value()==3?4:3);
        const int wanted=depth->value();
        const auto revision=engine.stateRevision;
        check(typed("g 1") && wait([&] { return engine.stateRevision>revision; }),
              "a command publishes a new snapshot while the fields are edited"); settle();
        check(thickness->text()=="0.25" && thickness->isModified() && depth->value()==wanted,
              "edited display values are kept across a published snapshot");
        shell.findChild<QPushButton *>("displayThicknessApply")->click();
        check(ready() && std::abs(display().value("thickness").toString().toDouble()-0.25)<1e-12,
              "Apply sends the edited thickness, not the engine's old value"); settle();
        check(!thickness->isModified() &&
              std::abs(thickness->text().toDouble()-0.25)<1e-12,
              "after Apply the field follows the published value again");
        depth->setProperty("userEdited",false);
        check(typed("g 1"),"a further command completes"); settle();
        check(depth->value()==display().value("transform_depth").toString().toInt(),
              "an unedited field shows the published value");
    }

    log << (passed?"ALL PASS\n":"FAILURES\n");
    QFile transcript(directory+"/transcript.txt");
    if(transcript.open(QIODevice::WriteOnly|QIODevice::Text))
        QTextStream(&transcript) << shell.transcript->toPlainText();
    shell.grab().save(directory+"/01-display.png");
    QFile done(directory+"/done.txt");
    if(done.open(QIODevice::WriteOnly|QIODevice::Text))
        QTextStream(&done) << (passed?"pass\n":"fail\n");
    return passed?0:1;
}
