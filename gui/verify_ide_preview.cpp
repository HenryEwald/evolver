#include "verify_workspacecommon.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"

#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QScopedValueRollback>
#include <QTextStream>
#include <algorithm>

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
    check(wait([&] { return shell.authorBinding.state==Binding::Bound && view->isValid() &&
                            view->paintedTriangles()>0; }),
          "bound source IDs and painted the OpenGL preview");
    check(!bindingRequests.isEmpty() && std::none_of(engine.records.cbegin(),engine.records.cend(),
        [&](const QString &record) {
            if(!record.contains("\"element_page\"")) return false;
            const auto json=QJsonDocument::fromJson(record.toUtf8()).object();
            return bindingRequests.contains(json.value("request_id").toString());
        }),"background binding pages stay out of the bounded event history");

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
        check(segments()>0 && editor->previewCaption().contains("text differs"),
              "editing a vertex keeps its highlight on the last loaded mesh");
        const int line=ed->caretLine();
        const int start=ed->text(line).indexOf(u'1');
        ed->setSelection(line,start,line,start+1);
        ed->replaceSelectedText("999");
        check(segments()==0,"an unapplied vertex number has no highlight");
    }

    editor->newDocument("vertices\n1 0 0 0\n");
    check(segments()==0 && view->labelTexts().isEmpty(),
          "a different source buffer clears highlights and source numbers");

    check(editor->openChosenFile(mound) && wait([&] { return loaded(mound) && activePath()==mound; }),
          "Editor Open loaded and selected the second model in the session");
    check(userSwitch(shell,2) && shell.designPath==mound &&
          shell.design.userText.contains("constraint 1"),
          "Editor Open updated the existing Design workspace");
    check(userSwitch(shell,1) && wait([&] { return shell.authorBinding.documentId==mound &&
                                                   shell.authorBinding.state==Binding::Bound; }),
          "the replacement model has its own source binding");
    if(auto *source=editor->currentEditor()) {
        const auto lines=source->text().split(u'\n');
        int declaration=-1;
        for(int i=0;i<lines.size();++i)
            if(lines[i].startsWith("constraint 1")) { declaration=i; break; }
        if(declaration>=0) source->setCursorPosition(declaration+1,0);
        QTest::qWait(35);
        check(declaration>=0 && segments()>0,"a constraint formula line highlights its assigned elements");
    }

    check(userSwitch(shell,2) && shell.openDesignFile(design,nullptr) && wait([&] { return loaded(design); }),
          "Design Open loaded the third model in Evolve");
    check(shell.designPath==design && shell.design.userText.contains("boundary 1"),
          "Design adopted the newly loaded datafile");
    check(userSwitch(shell,1) && activePath()==design,
          "Design Open selected its source in Editor");
    if(check(wait([&] { return shell.authorBinding.state==Binding::Bound && !engine.busy(); }),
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
        check(shell.dispatch("refine edges","preview verification") &&
              wait([&] { return shell.authorBinding.state==Binding::Invalid; }) && segments()==0,
              "refinement retires the old binding and clears the highlight");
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
              activePath()==mound && shell.designPath==design && segments()==0,
              "a rejected load leaves both documents intact and clears the stale highlight");
    }
    return failures?1:0;
}
