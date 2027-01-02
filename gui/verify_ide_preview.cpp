#include "verify_inputguard.h"
#include "verify_workspacecommon.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/previewmodel.h"
#include "refreshprobe.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QScopedValueRollback>
#include <QTextStream>
#include <QTimer>
#include <algorithm>
#include <numeric>
#include <QMap>

namespace {
class EditorFirstPaint : public QObject {
public:
    EditorFirstPaint(Ide::EditorWorkspace &workspace,const QString &path,const QElapsedTimer &clock)
        : workspace(workspace),path(path),clock(clock) {}
    qint64 milliseconds=-1;

protected:
    bool eventFilter(QObject *object,QEvent *event) override
    {
        if(milliseconds<0 && event->type()==QEvent::Paint) {
            auto *editor=workspace.currentEditor();
            if(editor && object==editor->viewport() && !editor->isReadOnly() &&
               workspace.pathAt(workspace.currentIndex())==path)
                milliseconds=clock.elapsed();
        }
        return false;
    }

private:
    Ide::EditorWorkspace &workspace;
    QString path;
    const QElapsedTimer &clock;
};

// Latency audit section 2: every tool-tip change while a window is counted,
// and for the Editor ribbon and tab-row buttons, which refresh caused it.
class ToolTipChanges : public QObject {
public:
    int total=0;
    QMap<QString,int> ribbon,objects;
    void reset() { total=0; ribbon.clear(); objects.clear(); }
protected:
    bool eventFilter(QObject *object,QEvent *event) override
    {
        if(event->type()==QEvent::ToolTipChange) {
            ++total;
            const auto name=object->objectName();
            ++objects[(name.isEmpty()?QString::fromLatin1(object->metaObject()->className()):name)+
                      " <- "+(RefreshProbe::stack().isEmpty()?QString("(no probe)"):RefreshProbe::stack().last())];
            if(name.startsWith("ribbon_editor_") || name.startsWith("ideApply") || name.startsWith("ideOpenLive"))
                ++ribbon[RefreshProbe::stack().join(" > ")];
        }
        return false;
    }
};

QString refreshCounts(const QString &window,qint64 elapsedMs,const ToolTipChanges &tips)
{
    QString text=QString("Refresh counts, %1 (%2 ms): ").arg(window).arg(elapsedMs);
    QStringList names=RefreshProbe::counts().keys();
    names.sort();
    QStringList rows;
    for(const auto &name:names) {
        const auto c=RefreshProbe::counts().value(name);
        rows<<QString("%1 %2 in %3 ms").arg(name).arg(c.calls).arg(c.ns/1e6,0,'f',1);
    }
    text+=rows.isEmpty()?QString("none"):rows.join("; ");
    text+=QString("\n  tool-tip changes %1, Editor ribbon/tab-row %2").arg(tips.total)
          .arg(std::accumulate(tips.ribbon.cbegin(),tips.ribbon.cend(),0));
    for(auto it=tips.ribbon.cbegin();it!=tips.ribbon.cend();++it)
        text+=QString("\n    %1 from %2").arg(it.value()).arg(it.key().isEmpty()?QString("(no probe open)"):it.key());
    QList<QPair<int,QString>> top;
    for(auto it=tips.objects.cbegin();it!=tips.objects.cend();++it) top<<qMakePair(it.value(),it.key());
    std::sort(top.begin(),top.end(),[](const auto &a,const auto &b) { return a.first>b.first; });
    QStringList busiest;
    for(int i=0;i<top.size() && i<6;++i) busiest<<QString("%1 %2").arg(top[i].first).arg(top[i].second);
    if(!busiest.isEmpty()) text+="\n  most tool-tip changes: "+busiest.join("; ");
    return text;
}
}

int verifyIdeBindingLatency(Shell &shell,Engine &engine,const QString &directory)
{
    const QDir out(QDir(directory).absolutePath());
    if(!QDir().mkpath(out.path())) return 1;
    QFile report(out.filePath("checks.txt"));
    if(!report.open(QIODevice::WriteOnly|QIODevice::Text)) return 1;
    QTextStream log(&report);
    // Wait in a real event loop. QTest::qWait sleeps between event passes,
    // and on Windows that sleep rounds up to the 15.6 ms scheduler tick, so
    // every engine reply waited for it and the walk measured the wait.
    const auto wait=[&](auto done,int limit) {
        QElapsedTimer clock;
        clock.start();
        QEventLoop loop;
        QTimer poll;
        poll.setTimerType(Qt::PreciseTimer);
        QObject::connect(&poll,&QTimer::timeout,&loop,[&] {
            if(done() || engine.failed || engine.finished || clock.elapsed()>=limit) loop.quit();
        });
        poll.start(5);
        if(!done()) loop.exec();
        return done() && !engine.failed;
    };
    const QString path=out.filePath("plug.fe");
    ToolTipChanges tips;
    if(!QFile::copy("research/aae518-project5/submission/p5_AR1.5_th40_plug.fe",path) ||
       !wait([&] { return engine.ready; },12000)) {
        log<<"FAIL Project 5 fixture or startup model unavailable"<<Qt::endl;
        return 1;
    }
    shell.selectWorkspace(Shell::Workspace::Editor);
    QTest::qWait(400);
    if(!shell.editorWorkspace) return 1;
    auto &workspace=*shell.editorWorkspace;

    QElapsedTimer clock,lastHeartbeat;
    EditorFirstPaint paint(workspace,path,clock);
    qApp->installEventFilter(&paint);
    QVector<qint64> intervals;
    QStringList longIntervals;
    QTimer heartbeat;
    heartbeat.setTimerType(Qt::PreciseTimer);
    QObject::connect(&heartbeat,&QTimer::timeout,&heartbeat,[&] {
        const auto interval=lastHeartbeat.restart();
        if(interval>50) longIntervals<<QString("%1-%2").arg(clock.elapsed()-interval).arg(clock.elapsed());
        intervals.append(interval);
    });
    qint64 firstPageMs=-1,lastPageMs=-1;
    const auto observeSent=engine.controlSent;
    QScopedValueRollback keepSent(engine.controlSent);
    engine.controlSent=[&](const QJsonObject &frame) {
        if(observeSent) observeSent(frame);
        const auto elements=frame.value("payload").toObject().value("elements").toObject();
        if(firstPageMs<0 && elements.value("limit").toString()=="200") firstPageMs=clock.elapsed();
    };

    int states=0,geometry=0;
    qint64 stateNs=0,pageNs=0,rows=0;
    const auto publishState=engine.stateChanged;
    const auto publishGeometry=engine.geometryChanged;
    const auto deliverPage=engine.bindingPageReceived;
    QScopedValueRollback keepState(engine.stateChanged);
    QScopedValueRollback keepGeometry(engine.geometryChanged);
    QScopedValueRollback keepPage(engine.bindingPageReceived);
    engine.stateChanged=[&] {
        QElapsedTimer timer;
        timer.start();
        publishState();
        stateNs+=timer.nsecsElapsed();
        ++states;
    };
    engine.geometryChanged=[&] { ++geometry; publishGeometry(); };
    engine.bindingPageReceived=[&](const QJsonObject &page) {
        QElapsedTimer timer;
        timer.start();
        deliverPage(page);
        pageNs+=timer.nsecsElapsed();
        rows+=page.value("elements").toArray().size();
        lastPageMs=clock.elapsed();
    };

    using Binding=Shell::AuthorBinding::State;
    const auto generation=engine.stateGeneration;
    const auto pagesBefore=engine.bindingPages;
    qint64 readyMs=-1,indexMs=-1;
    RefreshProbe::reset();
    qApp->installEventFilter(&tips);
    clock.start();
    lastHeartbeat.start();
    heartbeat.start(10);
    const bool opened=workspace.openChosenFile(path);
    const auto openMs=clock.elapsed();
    const bool completed=opened && wait([&] {
        if(readyMs<0 && engine.ready && shell.treeDatafile==path) readyMs=clock.elapsed();
        const int document=workspace.indexOfPath(path);
        if(indexMs<0 && document>=0 && workspace.indexAt(document)) indexMs=clock.elapsed();
        const auto &binding=shell.authorBinding;
        return binding.documentId==path && binding.generation>generation &&
               (binding.state==Binding::Bound || binding.state==Binding::Invalid);
    },90000);
    const auto boundMs=clock.elapsed();
    heartbeat.stop();
    intervals.append(lastHeartbeat.elapsed());
    std::sort(intervals.begin(),intervals.end());
    const auto percentile=[&](int p) { return intervals[(intervals.size()-1)*p/100]; };
    qApp->removeEventFilter(&paint);
    const auto pages=engine.bindingPages-pagesBefore;
    log<<"Renderer "<<shell.viewport->renderer<<'\n'
       <<"Open return "<<openMs<<" ms, first editable paint "<<paint.milliseconds
       <<" ms, engine ready "<<readyMs<<" ms, index ready "<<indexMs<<" ms, binding "<<boundMs<<" ms\n"
       <<"Heartbeat p50/p95/p99/max "<<percentile(50)<<"/"<<percentile(95)<<"/"<<percentile(99)
       <<"/"<<intervals.last()<<" ms, over 50 ms "<<std::count_if(intervals.cbegin(),intervals.cend(),[](auto t) { return t>50; })
       <<", over 100 ms "<<std::count_if(intervals.cbegin(),intervals.cend(),[](auto t) { return t>100; })<<"\n"
       <<"Intervals over 50 ms (start-end ms) "<<(longIntervals.isEmpty()?QString("none"):longIntervals.join(", "))
       <<"; page walk "<<firstPageMs<<"-"<<lastPageMs<<" ms\n"
       <<"Binding pages "<<pages<<", rows "<<rows<<", rows/page "<<(pages?double(rows)/pages:0)
       <<", binding callbacks "<<pageNs/1e6<<" ms, state callbacks "<<states<<" in "<<stateNs/1e6
       <<" ms, geometry callbacks "<<geometry<<Qt::endl;
    log<<refreshCounts("shared Open to bound",boundMs,tips)<<Qt::endl;
    log<<shell.authorBindingText()<<Qt::endl;
    // Section 2 count windows, after the timing so they cannot change it.
    const auto idle=[&](const QString &window) {
        QElapsedTimer span;
        span.start();
        RefreshProbe::reset();
        tips.reset();
        wait([] { return false; },5000);
        log<<refreshCounts(window,span.elapsed(),tips)<<Qt::endl;
    };
    idle("five idle seconds in Editor");
    shell.selectWorkspace(Shell::Workspace::Evolve);
    QTest::qWait(400);
    idle("five idle seconds in Evolve");
    {
        QElapsedTimer span;
        span.start();
        RefreshProbe::reset();
        tips.reset();
        shell.input->setText("g 5");
        Q_EMIT shell.input->returnPressed();
        bool started=engine.busy() || !engine.ready;
        const bool finished=wait([&] {
            started|=engine.busy();
            return started && engine.ready && !engine.busy();
        },20000);
        log<<refreshCounts(QString("one typed command in Evolve, g 5, %1").arg(finished?"finished":"did not finish"),span.elapsed(),tips)<<Qt::endl;
    }
    // FIX-007: keys that Windows delivers to the route window run nothing.
    int foreign=0;
    {
        QElapsedTimer span;
        span.start();
        RefreshProbe::reset();
        tips.reset();
        VerifyInput::postF10(shell);
        wait([] { return false; },500);
        VerifyInput::postF10(shell);
        wait([] { return false; },500);
        foreign=RefreshProbe::counts().value("Shell::dispatch").calls;
        log<<refreshCounts("two F10 keys from Windows",span.elapsed(),tips)<<Qt::endl;
    }
    log<<(foreign==0?"PASS ":"FAIL ")<<"keys from the desktop run no command in the route"<<Qt::endl;
    qApp->removeEventFilter(&tips);
    const auto &binding=shell.authorBinding;
    const bool success=completed && binding.state==Binding::Bound &&
        binding.generation==engine.stateGeneration && binding.byAuthor.size()==7219 &&
        binding.vertexLabels.size()==1290 && binding.byAuthor.contains("body:1") &&
        binding.edgesChecked==3608 && binding.edgesAgree==3608 &&
        binding.facetsChecked==2320 && binding.facetsAgree==2320 && pages>0 && states<=3;
    log<<(success?"PASS ":"FAIL ")<<"Project 5 source counts, topology and dedicated page delivery"<<Qt::endl;
    return success && foreign==0?0:1;
}

int verifyIdePreview(Shell &shell,Engine &engine,const QString &directory)
{
    const QDir out(QDir(directory).absolutePath());
    if(!QDir().mkpath(out.path())) return 1;
    QFile report(out.filePath("checks.txt"));
    if(!report.open(QIODevice::WriteOnly|QIODevice::Text)) return 1;
    QTextStream log(&report);
    int failures=0;
    const auto check=[&](bool pass,const QString &what) {
        log<<(pass?"PASS ":"FAIL ")<<what<<Qt::endl;
        failures+=!pass;
        return pass;
    };
    const auto wait=[&](auto predicate) {
        QElapsedTimer timer;
        timer.start();
        while(!predicate() && timer.elapsed()<12000) QTest::qWait(20);
        return predicate();
    };
    QSet<QString> bindingRequests;
    QScopedValueRollback restoreObserver(engine.controlSent);
    engine.controlSent=[&](const QJsonObject &frame) {
        const auto elements=frame.value("payload").toObject().value("elements").toObject();
        if(elements.value("limit").toString()=="200")
            bindingRequests.insert(frame.value("request_id").toString());
    };
    QScopedValueRollback restorePageHandler(engine.bindingPageReceived);
    const auto deliverPage=engine.bindingPageReceived;
    int privatePages=0;
    bool preservedState=true,selectedWhilePaging=false,selectionQueriedFirst=false;
    engine.bindingPageReceived=[&](const QJsonObject &page) {
        const auto values=engine.stateValues;
        const auto revision=engine.stateRevision;
        const auto ordinaryPages=engine.elementPages;
        deliverPage(page);
        if(page.isEmpty()) return;
        ++privatePages;
        preservedState &= values==engine.stateValues && revision==engine.stateRevision &&
                          ordinaryPages==engine.elementPages;
    };
    const auto copy=[&](const QString &fixture,const QString &name) {
        const QString path=out.filePath(name);
        if(!QFile::copy(QDir::current().absoluteFilePath("fe/"+fixture),path)) return QString();
        return path;
    };
    const QString cube=copy("cube.fe","evolve-open.fe");
    QFile sparse(cube);
    if(sparse.open(QIODevice::ReadWrite)) {
        auto text=sparse.readAll();
        text.replace("\n8  0.0","\n80  0.0");
        text.replace("\n7   7 8","\n7   7 80");
        text.replace("\n8   8 5","\n8   80 5");
        text.replace("\n12  4 8","\n12  4 80");
        sparse.resize(0);
        sparse.seek(0);
        sparse.write(text);
        sparse.close();
    }
    const QString mound=copy("mound.fe","editor-open.fe");
    const QString design=copy("catbody.fe","design-open.fe");
    if(!check(!cube.isEmpty() && !mound.isEmpty() && !design.isEmpty(),"copied datafiles into the route directory"))
        return 1;

    using WorkspaceEvidence::userSwitch;
    using Binding=Shell::AuthorBinding::State;
    const auto loaded=[&](const QString &path) {
        return shell.treeDatafile==path && shell.treeDatafileGeneration==engine.stateGeneration &&
               engine.ready && !engine.busy();
    };
    if(!check(wait([&] { return engine.ready && !engine.busy(); }),"startup model at a ready boundary"))
        return 1;

    check(shell.openSharedDatafile(cube,"Open") && wait([&] { return loaded(cube); }),
          "Evolve Open loaded the first model");
    check(userSwitch(shell,1),"opened the Editor workspace");
    auto *editor=shell.editorWorkspace;
    auto *view=shell.editorPreview;
    if(!check(editor && view,"real Editor and preview controls are present")) return 1;
    const auto activePath=[&] { return editor->pathAt(editor->currentIndex()); };
    check(activePath()==cube,"Evolve Open selected its source in Editor");
    check(userSwitch(shell,2) && shell.designPath==cube && shell.design.userText.contains("gogo"),
          "Evolve Open populated the Design datafile");
    check(userSwitch(shell,1),"returned to Editor");
    // D-312: the preview's model is the text's own, from its background check.
    const auto modelled=[&] {
        const auto model=editor->previewModel(editor->currentIndex());
        return model && editor->previewCaption().startsWith("matches the text") && shell.editorModelShown==model;
    };
    check(wait([&] { return shell.authorBinding.state==Binding::Bound && modelled() && view->isValid() &&
                            view->paintedTriangles()>0; }),
          "bound source IDs and painted the OpenGL preview");
    check(engine.traceComplete() && !bindingRequests.isEmpty() && std::none_of(engine.records.cbegin(),engine.records.cend(),
        [&](const QString &record) {
            if(!record.contains("\"element_page\"")) return false;
            const auto json=QJsonDocument::fromJson(record.toUtf8()).object();
            return bindingRequests.contains(json.value("request_id").toString());
        }),"background binding pages stay out of the bounded event history");
    check(privatePages>0 && preservedState,"binding pages leave the ordinary state and page cache intact");

    const auto row=[&](const QString &key) {
        const bool moved=editor->moveCaretToElement(activePath(),key);
        QTest::qWait(35);   // Scintilla publishes the caret with its UI update.
        return moved;
    };
    const auto segments=[&] {
        view->grabFramebuffer();
        return view->paintedHighlightSegments();
    };
    check(row("vertex:1") && segments()>0 && view->highlightType()==ElementKey::Vertex,
          "a vertex row paints a vertex highlight");
    check(row("edge:1") && segments()>0 && view->highlightType()==ElementKey::Edge,
          "an edge row paints an edge highlight");
    const int facetEntries=shell.authorBinding.byAuthor.value("face:1").size();
    check(row("face:1") && facetEntries>1 && segments()>=3*facetEntries,
          "all rendered triangles from a split source facet highlight");
    const int facetSegments=segments();
    check(row("body:1") && segments()>facetSegments,
          "a body row highlights its surface facets");

    auto *numbers=view->parentWidget()->findChild<QCheckBox *>("idePreviewVertexNumbers");
    check(numbers && numbers->isChecked() && view->labelTexts().contains("80") && view->labelTexts().size()==8,
          "sparse source vertex numbers appear once per vertex and skip generated centers");
    check(view->grabFramebuffer().save(out.filePath("preview.png")),"saved the rendered preview capture");
    if(numbers) numbers->click();
    segments();
    check(view->labelTexts().isEmpty(),"turning off Vertex numbers removes the source labels");
    if(numbers) numbers->click();

    auto *ed=editor->currentEditor();
    if(ed && row("vertex:1")) {
        ed->insert(" ");
        check(segments()>0 && editor->previewCaption().startsWith("last valid text"),
              "editing a vertex keeps its highlight on the last valid model");
        const int line=ed->caretLine();
        const int start=ed->text(line).indexOf(u'1');
        ed->setSelection(line,start,line,start+1);
        ed->replaceSelectedText("999");
        check(segments()==0,"a vertex number the model does not have has no highlight");
        check(wait([&] { return editor->previewCaption().contains("rejected"); }) && view->paintedTriangles()>0,
              "text the engine rejects keeps the last valid model, and the caption says so");
    }

    editor->newDocument("vertices\n1 0 0 0\n");
    check(segments()==0 && view->labelTexts().isEmpty(),
          "a different source buffer clears highlights and source numbers");

    const auto trackRequests=engine.controlSent;
    bool sawNextRead=false;
    engine.controlSent=[&](const QJsonObject &frame) {
        trackRequests(frame);
        const auto elements=frame.value("payload").toObject().value("elements").toObject();
        if(elements.isEmpty()) return;
        if(!selectedWhilePaging && elements.value("limit").toString()=="200" &&
           shell.authorBinding.documentId==mound) {
            selectedWhilePaging=engine.bindingPagePending();
            shell.requestElementPage(ElementKey::Vertex,0);
        } else if(selectedWhilePaging && !sawNextRead) {
            sawNextRead=true;
            selectionQueriedFirst=elements.value("limit").toString()!="200";
        }
    };
    check(editor->openChosenFile(mound) && wait([&] { return loaded(mound) && activePath()==mound; }),
          "Editor Open loaded and selected the second model in the session");
    check(userSwitch(shell,2) && shell.designPath==mound &&
          shell.design.userText.contains("constraint 1"),
          "Editor Open updated the existing Design workspace");
    check(userSwitch(shell,1) && wait([&] { return shell.authorBinding.documentId==mound &&
                                                   shell.authorBinding.state==Binding::Bound; }),
          "the replacement model has its own source binding");
    check(wait(modelled),"the second document has its own preview model");
    engine.controlSent=trackRequests;
    check(selectedWhilePaging && selectionQueriedFirst,"a browser read queued during binding goes before the next binding page");
    auto *dirtyCube=editor->editorAt(editor->indexOfPath(cube));
    check(dirtyCube && dirtyCube->isModified() && dirtyCube->text().contains("999"),
          "opening another model during the Editor session preserves the dirty source tab");
    if(auto *source=editor->currentEditor()) {
        const auto lines=source->text().split(u'\n');
        int declaration=-1;
        for(int i=0;i<lines.size();++i)
            if(lines[i].startsWith("constraint 1")) { declaration=i; break; }
        if(declaration>=0) source->setCursorPosition(declaration+1,0);
        QTest::qWait(35);
        check(declaration>=0 && segments()>0,"a constraint formula line highlights its assigned elements");
        // D-312: the other declarations, and the way back from the picture.
        check(row("macro:WALLT") && segments()>0,"a macro's line highlights the elements that use it");
        check(row("parameter:angle") && segments()>0,"a parameter's line highlights the elements that depend on it");
        const auto model=editor->previewModel(editor->currentIndex());
        if(!model) return 1;                   // already reported above
        const auto at=model->primary("vertex:1");
        const auto here=[&] { QTest::qWait(35); return editor->previewElementKey(); };
        row("vertex:7");
        QStringList visited;
        const auto keys=model->keysOf(at.first,at.second);
        for(int i=0;i<=keys.size();++i) { shell.pickInEditorPreview(at.first,at.second); visited<<here(); }
        check(keys.size()>=3 && keys[0]=="vertex:1" && keys[1]=="constraint:1" && visited==keys+QStringList{keys[0]},
              "repeated clicks visit the vertex row, then its declarations: "+visited.join(", "));
        // The right-click menu on a real pixel lists the same targets.
        QPoint pixel(-1,-1); QStringList expected;
        for(int y=6;y<view->height() && pixel.x()<0;y+=5)
            for(int x=6;x<view->width() && pixel.x()<0;x+=5)
                if(const auto p=view->pickAt(QPoint(x,y)); p.hit && p.id)
                    if(const auto k=model->keysOf(p.type,p.id); k.size()>=2) { pixel=QPoint(x,y); expected=k; }
        QStringList titles; QString reached;
        editor->showMenu=[&](const QPoint &,QMenu *menu) {
            for(auto *a:menu->actions()) if(a->text().startsWith("Go to ")) titles<<a->text();
            if(titles.size()>=2) menu->actions().at(1)->trigger();
        };
        if(pixel.x()>=0) { view->contextRequested(pixel,view->mapToGlobal(pixel)); reached=here(); }
        editor->showMenu=nullptr;
        check(titles.size()==expected.size() && !expected.isEmpty() && reached==expected.value(1),
              "the right-click menu lists and opens an element's declarations: "+titles.join(" | "));
    }

    check(userSwitch(shell,2) && shell.openDesignFile(design,nullptr) && wait([&] { return loaded(design); }),
          "Design Open loaded the third model in Evolve");
    check(shell.designPath==design && shell.design.userText.contains("boundary 1"),
          "Design adopted the newly loaded datafile");
    check(userSwitch(shell,1) && activePath()==design,
          "Design Open selected its source in Editor");
    if(check(wait([&] { return shell.authorBinding.state==Binding::Bound && !engine.busy() && modelled(); }),
             "the third model bound before testing topology changes")) {
        check(row("vertex:1") && segments()>0,"the replacement preview highlights the new model");
        if(auto *source=editor->currentEditor()) {
            const auto lines=source->text().split(u'\n');
            int declaration=-1;
            for(int i=0;i<lines.size();++i)
                if(lines[i].startsWith("boundary 1")) { declaration=i; break; }
            if(declaration>=0) source->setCursorPosition(declaration+1,0);
            QTest::qWait(35);
            check(declaration>=0 && segments()>0,"a boundary formula line highlights its assigned elements");
        }
        segments();
        const auto unevolved=shell.editorModelShown;
        const int triangles=view->paintedTriangles();
        check(shell.dispatch("refine edges","preview verification") &&
              wait([&] { return shell.authorBinding.state==Binding::Invalid; }) && segments()>0 &&
              shell.editorModelShown==unevolved && view->paintedTriangles()==triangles,
              "refining the session leaves the un-evolved preview and its highlight alone");
    }

    auto changed=shell.design;
    changed.name="Unsaved Design";
    shell.applyDesignEdit(changed,"Verification edit");
    check(shell.openSharedDatafile(mound,"Open") && wait([&] { return loaded(mound); }) &&
          shell.designPath==design && shell.design.name==changed.name && !shell.designUndo.isClean(),
          "a shared load preserves unsaved Design work");
    shell.designUndo.undo();

    const QString invalid=out.filePath("invalid.fe");
    QFile rejected(invalid);
    if(check(rejected.open(QIODevice::WriteOnly),"created an invalid load fixture")) {
        rejected.write("This is an invalid Surface Evolver datafile.\n");
        rejected.close();
        check(shell.openSharedDatafile(invalid,"Open") &&
              wait([&] { return !engine.busy() && !shell.treeNamePending; }) &&
              activePath()==mound && shell.designPath==design && modelled(),
              "a rejected load leaves both documents and the preview intact");
    }

    const auto interruptBinding=[&](const QString &path,const std::function<bool()> &interrupt,
                                    const std::function<bool()> &settled) {
        bool queued=false,interrupted=false;
        QTimer action;
        action.setSingleShot(true);
        QObject::connect(&action,&QTimer::timeout,&action,[&] {
            if(shell.authorBinding.documentId==path && shell.authorBinding.state==Binding::Paging)
                interrupted=interrupt();
        });
        QScopedValueRollback restore(engine.controlSent);
        engine.controlSent=[&](const QJsonObject &frame) {
            trackRequests(frame);
            if(!queued && engine.bindingPagePending() && shell.authorBinding.documentId==path) {
                const auto elements=frame.value("payload").toObject().value("elements").toObject();
                if(elements.value("limit").toString()!="200") return;
                queued=true;
                action.start(0);
            }
        };
        return !path.isEmpty() && wait([&] { return engine.ready || engine.inputContext()=="file_name"; }) &&
               editor->openChosenFile(path) &&
               wait([&] { return interrupted && settled(); }) && !engine.failed;
    };
    const auto refine=copy("cube.fe","refine-during-binding.fe");
    check(interruptBinding(refine,[&] { return shell.dispatch("refine edges","preview verification"); },
        [&] { return engine.ready && shell.authorBinding.state==Binding::Invalid &&
                     shell.authorBinding.reason.contains("topology changed") && !engine.bindingPagePending(); }),
        "refinement during paging invalidates the walk at the new topology");

    const auto reload=copy("cube.fe","reload-during-binding.fe");
    check(interruptBinding(reload,[&] { return editor->openChosenFile(mound); },
        [&] { return loaded(mound) && shell.authorBinding.documentId==mound &&
                     shell.authorBinding.state==Binding::Bound; }),
        "reload during paging binds only the replacement generation");

    const auto closing=copy("cube.fe","close-during-binding.fe");
    check(interruptBinding(closing,[&] { return editor->closeDocument(editor->indexOfPath(closing)); },
        [&] { return editor->indexOfPath(closing)<0 && shell.authorBinding.state==Binding::Bound &&
                     !engine.bindingPagePending() && view->highlightType()==ElementKey::None; }),
        "closing the source tab during paging does not apply highlights to another tab");
    return failures?1:0;
}
