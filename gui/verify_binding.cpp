// 21b gate: authoring identity and runtime binding.
//
// Through the real Program and Author docks and the real engine:
//   1. the V14 program (planning/gui/validation/V14-native/cli/v14.cmd,
//      written before 21b) opens with 16 of 18 AuthorIds, as V14 measured;
//      Format writes the for loop's initializer and increment ids on its
//      header comment, and the saved text reopens with all 18 AuthorIds;
//   2. an unambiguous text edit keeps every block's AuthorId; an ambiguous
//      one (two assignments become three) gives new AuthorIds and the Program
//      dock names the changed blocks; a repeated `// @author` comment is
//      named too; a repeated comment in model text is named in the Author dock;
//   3. Apply of the V14 blank-document cube binds 8/12/6/1 author elements to
//      the engine elements made from them (the load splits each square facet
//      into 4 triangles around a new centre vertex, so 6 author facets name 24
//      engine facets), and every bound edge and facet has the engine vertices
//      its author vertices are bound to;
//   4. author facet 3, selected with the keyboard in the facet table, selects
//      and highlights one engine facet made from it, and the engine's own
//      foreach over the facets with original 3 prints exactly the author
//      facet's vertex numbers;
//   5. `g 5` keeps the binding; `r` invalidates it and the dock says so; a
//      second Apply binds again and a reload invalidates it;
//   6. a datafile whose labels the load renumbers (1 3 7 / 2 5 9 / 4) binds
//      by `original`, not by ordinal;
//   7. the dock's Element identity manual button names doc/elements.htm#original.
#include "authoring/editordocument.h"
#include "authoring/programsource.h"
#include "engine.h"
#include "programs.h"
#include "shell.h"
#include "viewport.h"

#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QTableWidget>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>
#include <algorithm>

using namespace Authoring;

int verifyBinding(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
{
    Q_UNUSED(engineExecutable);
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
    auto readPath=[&](const QString &path) {
        QFile file(QDir::isAbsolutePath(path)?path:root.filePath(path));
        return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
    };
    auto writePath=[&](const QString &path,const QByteArray &bytes) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(bytes)==bytes.size();
    };
    auto evidence=[&](const QString &name) { return QDir(directory).absoluteFilePath(name); };
    auto finished=[&](int record,int timeout=180000) {
        return wait([&] {
            return record>=0 && record<shell.historyRecords.size() &&
                   shell.historyRecords[record].outcome!="sent" && active.ready && !active.busy();
        },timeout);
    };
    auto type=[&](const QString &command) {
        shell.input->setFocus();
        shell.input->setText(command);
        const int before=int(shell.historyRecords.size());
        QTest::keyClick(shell.input,Qt::Key_Return);
        return int(shell.historyRecords.size())>before?before:-1;
    };
    using State=Shell::AuthorBinding::State;
    auto settled=[&] {
        return wait([&] {
            const auto s=shell.authorBinding.state;
            return (s==State::Bound || s==State::Invalid) && active.ready && !shell.elementQueryInFlight;
        },120000);
    };

    check(readPath("planning/gui/validation/V14-native/checks.txt").contains("RESULT PASS"),
          "prerequisite: the V14 gate evidence records RESULT PASS");
    check(readPath("planning/gui/validation/21a-native/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21a gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    shell.autosaveEnabled=false;
    shell.checkpointRoot=evidence("checkpoints");
    shell.confirmDiscard=[&](const QString &) { return true; };
    for(const auto &sub: {"in","out"}) { QDir(evidence(sub)).removeRecursively(); QDir().mkpath(evidence(sub)); }

    // ---- 1. the V14 program: 16 of 18 before, 18 of 18 after -----------------------------------------
    auto *panel=shell.programPanel;
    auto &editor=panel->editor;
    auto ids=[&] { QStringList l; for(const auto &row: editor.program().rows()) l<<row.statement->authorId; return l; };
    auto slotNames=[&] { QStringList l; for(const auto &row: editor.program().rows()) l<<row.slot; return l; };
    {
        const auto v14Path=root.filePath("planning/gui/validation/V14-native/cli/v14.cmd");
        const auto v14=readPath(v14Path);
        QString why;
        const bool opened=panel->openCommandFile(v14Path,&why);
        const auto before=ids();
        const auto slotList=slotNames();
        int commented=0;
        for(const auto &id: before) if(v14.contains(id.toUtf8())) ++commented;
        log<<"v14 program: opened "<<opened<<' '<<why<<" blocks "<<before.size()<<" ids from comments "<<commented<<'\n';
        check(opened && before.size()==18 && commented==16 && slotList.count("init")==1 && slotList.count("step")==1,
              QString("the V14 program as V14 saved it opens with %1 of %2 AuthorIds from its comments (its for "
                      "header names only the loop)").arg(commented).arg(before.size()));
        const bool formatted=panel->formatText(&why);
        const auto formattedIds=ids();
        const auto text=editor.source();
        const auto init=before.value(slotList.indexOf("init")),step=before.value(slotList.indexOf("step"));
        const bool headerNames=QString::fromUtf8(text).contains(QRegularExpression(
            "for \\( kk := 1 ; kk <= 2 ; kk \\+= 1 \\) \\{  // @author [0-9a-f-]{36} init "+init+" step "+step));
        check(formatted && formattedIds==before && headerNames,
              "Format keeps every AuthorId and writes the initializer and increment ids on the for header comment");
        const auto saved=evidence("out/v14-21b.cmd");
        QFile::remove(saved);
        const bool exported=panel->exportCommandFile(saved,&why) && readPath(saved)==text;
        const auto program=editor.program();
        const bool reopened=panel->openCommandFile(saved,&why);
        const auto after=ids();
        int kept=0;
        for(int i=0;i<qMin(after.size(),formattedIds.size());++i) kept+=after[i]==formattedIds[i];
        QString difference;
        const bool same=sameProgram(program,editor.program(),&difference);
        log<<"v14 program reload: exported "<<exported<<" reopened "<<reopened<<" kept "<<kept<<'/'<<formattedIds.size()
           <<" same "<<same<<' '<<difference<<'\n';
        check(exported && reopened && same && after.size()==18 && kept==18,
              QString("the saved V14 program reopens as the same program with %1 of %2 AuthorIds, the for loop's "
                      "initializer and increment included").arg(kept).arg(formattedIds.size()));

        // A repeated comment is named, not reused.
        const auto steps=after.value(0);
        const auto typed=QString::fromUtf8(editor.source())+"steps += 100  // @author "+steps+"\n";
        panel->sourceView->setPlainText(typed);
        const bool applied=panel->applyText(&why);
        const auto status=panel->status->text();
        const auto added=ids().value(ids().size()-1);
        log<<"repeated comment: "<<status<<'\n';
        check(applied && ids().value(0)==steps && added!=steps && status.contains("Identity changed") &&
              status.contains("repeats "+steps),
              "a repeated // @author comment keeps the first block's AuthorId, gives the copy a new one and the "
              "Program dock names it: "+status.section("Identity changed",1).left(160));
    }

    // ---- 2. ambiguous and unambiguous program re-imports -------------------------------------------
    {
        const auto plain=evidence("in/identity.cmd");
        writePath(plain,"xx := 1\nyy := 2\nprint xx\n");
        QString why;
        const bool opened=panel->openCommandFile(plain,&why);
        const auto before=ids();
        panel->sourceView->setPlainText("xx := 9\nyy := 2\nprint xx\n");
        const bool edited=panel->applyText(&why);
        const auto afterEdit=ids();
        const auto quiet=panel->status->text();
        check(opened && edited && before.size()==3 && afterEdit==before && !quiet.contains("Identity changed"),
              "an unambiguous text edit (one assignment's value) keeps all 3 AuthorIds and reports no identity change");
        panel->sourceView->setPlainText("xx := 5\nyy := 6\nzz := 7\nprint xx\n");
        const bool ambiguousApplied=panel->applyText(&why);
        const auto afterAmbiguous=ids();
        const auto status=panel->status->text();
        const QSet<QString> old{before[0],before[1]};
        bool fresh=afterAmbiguous.size()==4;
        for(int i=0;i<3 && fresh;++i) fresh=!old.contains(afterAmbiguous[i]);
        log<<"ambiguous: "<<status<<'\n';
        check(ambiguousApplied && fresh && afterAmbiguous.value(3)==before[2] &&
              status.contains("Identity changed") && status.contains("block(s) 1, 2 against 3") &&
              status.contains("blocks 1, 2, 3 get new AuthorIds"),
              "two assignments edited into three is ambiguous: they get new AuthorIds, `print xx` keeps its own, and "
              "the Program dock names the changed blocks");
    }

    // ---- 3. Apply binds the V14 blank-document cube ------------------------------------------------
    auto *mode=shell.findChild<QComboBox *>("workspaceMode");
    mode->setCurrentIndex(1);
    auto *author=shell.authorDocument;
    auto *apply=shell.findChild<QPushButton *>("authorApply");
    auto *bindingLabel=shell.findChild<QLabel *>("authorBinding");
    auto *status=shell.findChild<QLabel *>("authorStatus");
    auto *facetTable=shell.authorFacetTable;
    auto applyAndBind=[&](const QString &tag) {
        const auto generation=active.stateGeneration;
        const bool enabled=wait([&] { return apply->isEnabled(); },30000);
        click(apply);
        const bool loaded=wait([&] { return !shell.authorValidation && active.stateGeneration>generation &&
                                            active.ready && shell.modelOrigin==Shell::ModelOrigin::Author; },120000);
        const bool done=loaded && settled();
        log<<tag<<": enabled "<<enabled<<" loaded "<<loaded<<" binding "<<bindingLabel->text()<<'\n';
        return enabled && loaded && done && shell.authorBinding.state==State::Bound;
    };
    const auto cubePath=root.filePath("planning/gui/validation/V14-native/v14-model-final.fe");
    QString why;
    const bool opened1=shell.openAuthorModel(cubePath,&why);
    check(opened1,"Open .fe of the V14 blank-document cube: "+why);
    check(bindingLabel && bindingLabel->text().startsWith("Not bound"),
          "before Apply the dock says the author elements are not bound: "+(bindingLabel?bindingLabel->text():QString()));
    const bool bound=applyAndBind("apply");
    check(bound && bindingLabel->text().contains("8 of 8 vertices, 12 of 12 edges, 6 of 6 facets (24 engine facets), "
                                                "1 of 1 bodies; edge ends agree 12 of 12, facet vertices 6 of 6"),
          "Apply binds 8 of 8 vertices, 12 of 12 edges, 6 of 6 facets (24 engine triangles) and 1 of 1 body, and "
          "every bound edge and facet has the engine vertices its author vertices are bound to: "+bindingLabel->text());
    check(shell.authorBinding.generation==active.stateGeneration &&
          shell.authorBinding.documentId==author->model().authorId,
          "the binding names the document and the generation the Apply load made");

    // ---- 4. author facet 3 with the keyboard --------------------------------------------------------
    const auto &facets=author->model().facets;
    const int row=[&] { for(int i=0;i<facets.size();++i) if(facets[i].sourceLabel=="3") return i; return -1; }();
    shell.authorVertexTable->clearSelection(); shell.authorEdgeTable->clearSelection();
    shell.authorBodyTable->clearSelection(); facetTable->clearSelection();
    facetTable->setFocus();
    QTest::keyClick(facetTable,Qt::Key_Home,Qt::ControlModifier);
    for(int i=0;i<row;++i) QTest::keyClick(facetTable,Qt::Key_Down);
    const auto facetId=row>=0?facets[row].authorId:QString();
    const auto engineFacets=shell.authorBinding.byAuthor.value(facetId);
    const auto entry=engineFacets.value(0);
    const bool confirmed=wait([&] {
        return shell.selection.type==ElementKey::Facet && shell.selection.packedId==entry.packedId &&
               !shell.selectionStale && !shell.selectionEntry.isEmpty();
    });
    const auto selectedText=status->text();
    QSet<quint64> expected,boundVertices;
    for(const auto &vertex: shell.authorBinding.facetVertices.value(facetId))
        expected.insert(shell.authorBinding.byAuthor.value(vertex).value(0).packedId);
    for(const auto &entries: shell.authorBinding.byAuthor)
        for(const auto &e: entries) if(e.type==ElementKey::Vertex) boundVertices.insert(e.packedId);
    int corners=0,authorCorners=0,foreign=0;
    for(const auto &corner: shell.selectionEntry.value("corners").toArray()) {
        const auto id=corner.toObject().value("vertex").toObject().value("id").toString().toULongLong();
        ++corners;
        if(expected.contains(id)) ++authorCorners; else if(boundVertices.contains(id)) ++foreign;
    }
    log<<"facet 3: row "<<row<<" engine facets "<<engineFacets.size()<<" packed "<<entry.packedId<<" ordinal "
       <<shell.selection.ordinal<<" corners "<<corners<<" of the author facet "<<authorCorners<<" other author vertices "
       <<foreign<<"\nselection "<<shell.selectionSummary()<<"\nstatus "<<selectedText<<'\n';
    check(row>=0 && engineFacets.size()==4 && confirmed && corners==3 && authorCorners==2 && foreign==0 &&
          shell.viewport->highlightType()==ElementKey::Facet &&
          selectedText.contains("the engine made 4 facets from this author element"),
          "author facet 3, selected with Ctrl+Home and Down in the facet table, selects and highlights the first of "
          "the 4 engine triangles made from it (two of its corners are author facet 3's vertices, the third is the "
          "centre the load added), and the dock names all 4: "+selectedText);
    // The engine's own account of that facet's vertices, by their datafile numbers.
    QStringList authorLabels;
    {
        QHash<QString,QString> labelOf;
        for(const auto &vertex: author->model().vertices) labelOf.insert(vertex.authorId,vertex.sourceLabel);
        for(const auto &vertex: shell.authorBinding.facetVertices.value(facetId)) authorLabels<<labelOf.value(vertex);
        authorLabels.sort();
    }
    const auto start=active.stdoutBytes.size();
    finished(type(QString("foreach facet ff where ff.original == %1 do foreach ff.vertex vv where vv.original > 0 do "
                          "printf \"21b fv %d\\n\", vv.original").arg(row>=0?facets[row].sourceLabel:QString("0"))));
    wait([&] { return active.stdoutBytes.mid(start).count("21b fv")>=8; },10000);
    QStringList engineLabels;
    static const QRegularExpression fv("21b fv (\\d+)");
    for(auto it=fv.globalMatch(QString::fromUtf8(active.stdoutBytes.mid(start)));it.hasNext();)
        engineLabels<<it.next().captured(1);
    engineLabels.removeDuplicates();
    engineLabels.sort();
    log<<"facet 3 vertices: author "<<authorLabels.join(' ')<<" engine "<<engineLabels.join(' ')<<'\n';
    check(!authorLabels.isEmpty() && engineLabels==authorLabels,
          "the engine's foreach over the facets whose original is 3 prints exactly the author facet's vertex "
          "numbers ("+engineLabels.join(' ')+"; the centre vertices have no original)");

    // ---- 5. what keeps and what retires the binding -------------------------------------------------
    finished(type("g 5"));
    wait([&] { return active.ready; });
    QTest::qWait(200);
    check(shell.authorBinding.state==State::Bound,"`g 5` moves vertices, not topology: the binding stays bound");
    finished(type("r"));
    wait([&] { return shell.authorBinding.state==State::Invalid; },20000);
    check(shell.authorBinding.state==State::Invalid && bindingLabel->text().startsWith("Binding invalid") &&
          bindingLabel->text().contains("topology changed"),
          "`r` invalidates the whole binding and the dock says so: "+bindingLabel->text());
    QString refusal;
    check(!shell.selectAuthorElement(facetId,&refusal) && refusal.startsWith("Binding invalid"),
          "an author selection after `r` selects nothing in the simulation and says why");
    const bool rebound=applyAndBind("apply again");
    check(rebound,"a second Apply binds again: "+bindingLabel->text());
    const bool reloaded=shell.openModel(root.filePath("fe/cube.fe")) &&
          wait([&] { return shell.authorBinding.state==State::Invalid; },60000) &&
          bindingLabel->text().contains("the model was replaced");
    check(reloaded,"loading another datafile invalidates the binding and the dock says so: "+bindingLabel->text());
    wait([&] { return active.ready; });

    // ---- 6. a renumbered datafile binds by original ------------------------------------------------
    {
        const auto gap=evidence("in/renumbered.fe");
        writePath(gap,"// 21b: labels the load renumbers\nvertices\n1 0 0 0\n3 1 0 0\n7 1 1 0\n"
                      "edges\n2 1 3\n5 3 7\n9 7 1\nfaces\n4 2 5 9\n");
        const bool opened2=shell.openAuthorModel(gap,&why);
        check(opened2,"Open .fe of a datafile labelled 1 3 7 / 2 5 9 / 4: "+why);
        const bool renumbered=applyAndBind("renumbered");
        const auto &model=author->model();
        const auto seven=shell.authorBinding.byAuthor.value(model.vertices.value(2).authorId).value(0);
        const auto nine=shell.authorBinding.byAuthor.value(model.edges.value(2).authorId).value(0);
        log<<"renumbered: vertex 7 ordinal "<<seven.ordinal<<" edge 9 ordinal "<<nine.ordinal<<'\n';
        check(renumbered && bindingLabel->text().contains("3 of 3 vertices, 3 of 3 edges, 1 of 1 facets") &&
              bindingLabel->text().contains("edge ends agree 3 of 3, facet vertices 1 of 1") &&
              seven.ordinal==3 && nine.ordinal==3,
              "the load renumbers vertex 7 and edge 9 to ordinal 3, and the binding still finds them by their "
              "datafile numbers: "+bindingLabel->text());
    }

    // ---- 7. the model text names an ambiguous identity ---------------------------------------------
    {
        const bool opened3=shell.openAuthorModel(cubePath,&why);
        check(opened3,"reopen the V14 cube for a model text edit: "+why);
        const auto text=QString::fromUtf8(author->source()).replace("\r\n","\n");
        const auto eight=author->model().vertices.value(7).authorId;
        const auto line="8  0  side  side  // @author "+eight+"\n";
        auto typed=text;
        typed.replace(line,line+"9  0  side  2*side  // @author "+eight+"\n");
        auto *pane=shell.findChild<QPlainTextEdit *>("authorSource");
        pane->setPlainText(typed);
        QString applyWhy;
        const bool applied=shell.applyAuthorText(&applyWhy);
        const auto shown=status->text();
        const auto &vertices=author->model().vertices;
        log<<"model repeated comment: applied "<<applied<<' '<<applyWhy<<" status "<<shown<<'\n';
        check(applied && typed!=text && vertices.size()==9 && vertices.value(7).authorId==eight &&
              vertices.value(8).authorId!=eight && shown.contains("Identity changed: vertex 9"),
              "model text with a repeated // @author comment keeps vertex 8's AuthorId, gives vertex 9 a new one and "
              "the Author dock names it");
    }

    // ---- help ----------------------------------------------------------------------------------------
    auto *help=shell.findChild<QPushButton *>("authorBindingManual");
    const auto url=help?help->property("manualUrl").toString():QString();
    check(help && help->isEnabled() && url.endsWith("elements.htm#original") &&
          QFileInfo::exists(QUrl(url).toLocalFile()) && readPath("doc/elements.htm").contains("name=\"original\""),
          "the Author dock's Element identity manual button opens doc/elements.htm#original: "+url);

    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
