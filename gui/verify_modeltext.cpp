// 21a gate: Author model open, save and text/visual synchronization.
//
// Through the real Author dock and real engines, for fe/cube.fe, fe/cat.fe
// and the V14 blank-document model (the generated file V14 saved):
//   1. Open .fe keeps the file's text exactly and is the saved baseline;
//   2. a coordinate is edited in the vertex table and a parameter in the
//      Declarations dock (cube.fe has none: its body volume in the Author
//      dock); each rewrites only its own token and keeps every AuthorId;
//   3. an invalid widget edit and an invalid typed text are refused, the
//      typed text is kept and the model is unchanged;
//   4. Save .fe writes exactly the edited text; a change another program
//      makes to the saved file is detected, and a save over it asks first;
//   5. the author document (JSON) reopens with the same text and AuthorIds;
//      the saved .fe reopens with the same text (and, for a generated model,
//      its AuthorIds from the `// @author` comments);
//   6. Apply of the reopened model and the plain CLI on the saved file print
//      the same energies (exact strings), before and after g 10;
//   7. Apply text and Format are Author history entries that undo exactly.
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "declarations.h"
#include "engine.h"
#include "shell.h"

#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTableWidget>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>
#include <algorithm>

using namespace Authoring;

namespace {

// Every AuthorId of a model document, in a fixed order.
QStringList allIds(const ModelDocument &document)
{
    QStringList ids{document.authorId};
    for(const auto &item:document.parameters) ids<<item.authorId;
    for(const auto &item:document.constraints) ids<<item.authorId;
    for(const auto &item:document.boundaries) ids<<item.authorId;
    for(const auto &item:document.methodInstances) ids<<item.authorId;
    for(const auto &item:document.quantities) ids<<item.authorId;
    for(const auto &item:document.vertices) ids<<item.authorId;
    for(const auto &item:document.edges) ids<<item.authorId;
    for(const auto &item:document.facets) ids<<item.authorId;
    for(const auto &item:document.bodies) ids<<item.authorId;
    return ids;
}

// The lines a 21a session prints, as the engine printed them.
QStringList markedLines(const QByteArray &bytes)
{
    QStringList lines;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        if(line.startsWith("21a ")) lines<<line;
    }
    return lines;
}

struct Case {
    QString name, source;
    int row, column; QString coordinate;        // vertex table cell and its new text
    QString parameter, parameterValue;          // empty: edit the first body's volume instead
    QString volume;
};

}

int verifyModelText(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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

    check(readPath("planning/gui/validation/V14-native/checks.txt").contains("RESULT PASS"),
          "prerequisite: the V14 gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    shell.autosaveEnabled=false;
    shell.checkpointRoot=evidence("checkpoints");
    QStringList asked; bool consent=true;
    shell.confirmDiscard=[&](const QString &what) { asked<<what; return consent; };
    for(const auto &sub: {"in","out","cli"}) { QDir(evidence(sub)).removeRecursively(); QDir().mkpath(evidence(sub)); }
    auto *mode=shell.findChild<QComboBox *>("workspaceMode");
    mode->setCurrentIndex(1);
    auto *author=shell.authorDocument;
    auto *pane=shell.findChild<QPlainTextEdit *>("authorSource");
    auto *textState=shell.findChild<QLabel *>("authorTextState");
    auto *status=shell.findChild<QLabel *>("authorStatus");
    auto *vertexTable=shell.findChild<QTableWidget *>("authorVertexTable");
    auto *bodyTable=shell.findChild<QTableWidget *>("authorBodyTable");
    auto *volume=shell.findChild<QLineEdit *>("authorBodyVolume");
    auto *parameterName=shell.findChild<QLineEdit *>("declParameterName");
    auto *parameterValue=shell.findChild<QLineEdit *>("declParameterValue");
    auto *setParameter=shell.findChild<QPushButton *>("declSetParameter");
    auto *applyText=shell.findChild<QPushButton *>("authorApplyText");
    auto *discardText=shell.findChild<QPushButton *>("authorDiscardText");
    auto *format=shell.findChild<QPushButton *>("authorFormat");
    auto *apply=shell.findChild<QPushButton *>("authorApply");
    auto *manual=shell.findChild<QPushButton *>("authorManual");
    check(author && pane && textState && status && vertexTable && bodyTable && volume && parameterName &&
          parameterValue && setParameter && applyText && discardText && format && apply && manual &&
          shell.findChild<QPushButton *>("authorOpenModel") && shell.findChild<QPushButton *>("authorOpenDocument") &&
          shell.findChild<QPushButton *>("authorSaveDocument") && shell.findChild<QPushButton *>("authorSaveModel"),
          "the Author dock has Open .fe, Open/Save author document, Save model .fe, the model text pane with "
          "Apply text / Discard / Format, and a Datafile manual link");
    const auto manualUrl=manual?manual->property("manualUrl").toString():QString();
    const auto manualFile=QUrl(manualUrl).toLocalFile();
    check(manual && manual->isEnabled() && manualFile.endsWith("/datafile.htm") && QFileInfo(manualFile).isFile(),
          "help: the Datafile manual button opens the local doc/datafile.htm ("+manualUrl+")");
    auto paneText=[&] { return pane->toPlainText(); };
    auto lf=[](const QByteArray &bytes) { return QString::fromUtf8(bytes).replace("\r\n","\n"); };

    const QList<Case> cases={
        {"cube","fe/cube.fe",0,1,"0.125",{},{},"1.25"},
        {"cat","fe/cat.fe",0,1,"0.05","RMAX","1.55",{}},
        {"v14-blank","planning/gui/validation/V14-native/v14-model-final.fe",6,3,"side*1.25","side","1.1",{}},
    };
    for(const auto &item:cases) {
        const QString tag=item.name+": ";
        const auto original=readPath(item.source);
        const auto input=evidence("in/"+item.name+".fe");
        writePath(input,original);
        consent=true;

        // ---- 1. open ----------------------------------------------------------------
        QString why;
        const bool opened=shell.openAuthorModel(input,&why);
        QTest::qWait(20);
        const auto regions=author->sourceOnlyRegions();
        QStringList regionRows;
        for(const auto &region:regions) if(!regionRows.contains(region.coverageId)) regionRows<<region.coverageId;
        log<<tag<<"opened "<<opened<<' '<<why<<"; V/E/F/B "<<author->model().vertices.size()<<'/'
           <<author->model().edges.size()<<'/'<<author->model().facets.size()<<'/'<<author->model().bodies.size()
           <<"; source-only regions "<<regions.size()<<" ("<<regionRows.join(", ")<<")\n";
        check(opened && author->source()==original && paneText()==lf(original) && author->textPreserved() &&
              !author->isDirty() && author->historyActions()==QStringList{"Open "+item.name+".fe"} &&
              !author->model().vertices.isEmpty(),
              tag+"Open .fe keeps the file's exact bytes in the model text pane, fills the tables, is the saved "
                  "baseline and starts the Author history with one Open entry");
        const auto idsOpened=allIds(author->model());
        const auto importedLinks=SourceDocument::importRoot(original,{},&author->model());

        // ---- 2. widget edits --------------------------------------------------------
        struct Span { qsizetype begin,end; QByteArray text; };
        QVector<Span> spans;
        const auto &vertex=author->model().vertices[item.row];
        const auto coordinateRole=QString(vertex.properties.boundary.isEmpty()?"coordinate:":"boundary_parameter:")+
                                  QString::number(item.column-1);
        for(const auto &link:importedLinks.links(vertex.authorId))
            if(link.role==coordinateRole) spans.append({link.byteBegin,link.byteEnd,item.coordinate.toUtf8()});
        const auto before=author->source();
        vertexTable->item(item.row,item.column)->setText(item.coordinate);
        QTest::qWait(20);
        const auto afterCoordinate=author->source();
        check(author->model().vertices[item.row].coordinates.value(item.column-1)==item.coordinate &&
              afterCoordinate!=before && allIds(author->model())==idsOpened && author->textPreserved(),
              tag+"a vertex-table edit sets vertex "+vertex.sourceLabel+" "+coordinateRole+" to "+item.coordinate+
                  " as one Author entry; every AuthorId is kept");
        if(!item.parameter.isEmpty()) {
            const Parameter *parameter=nullptr;
            for(const auto &p:author->model().parameters) if(p.name==item.parameter) parameter=&p;
            if(parameter) for(const auto &link:importedLinks.links(parameter->authorId))
                if(link.role=="value") spans.append({link.byteBegin,link.byteEnd,item.parameterValue.toUtf8()});
            parameterName->setText(item.parameter); parameterValue->setText(item.parameterValue);
            click(setParameter);
            bool set=false;
            for(const auto &p:author->model().parameters) set|=p.name==item.parameter && p.value==item.parameterValue;
            check(set && allIds(author->model())==idsOpened,
                  tag+"the Declarations dock sets parameter "+item.parameter+" = "+item.parameterValue+
                      "; every AuthorId is kept");
        } else {
            const auto &body=author->model().bodies[0];
            for(const auto &link:importedLinks.links(body.authorId))
                if(link.role=="volume") spans.append({link.byteBegin,link.byteEnd,item.volume.toUtf8()});
            bodyTable->selectRow(0);
            volume->setText(item.volume);
            volume->setFocus();
            QTest::keyClick(volume,Qt::Key_Return);
            QTest::qWait(20);
            check(author->model().bodies[0].targetVolume.value_or(QString())==item.volume &&
                  allIds(author->model())==idsOpened,
                  tag+"(no parameter in this file) the Author dock's body volume field sets body 1 volume "+
                      item.volume+"; every AuthorId is kept");
        }
        std::sort(spans.begin(),spans.end(),[](const Span &a,const Span &b) { return a.begin>b.begin; });
        QByteArray expected=original;
        for(const auto &span:spans) expected.replace(span.begin,span.end-span.begin,span.text);
        const auto edited=author->source();
        check(spans.size()==2 && edited==expected && paneText()==lf(expected) && author->isDirty() &&
              author->historySize()==3,
              tag+"the kept text differs from the file only in the two edited tokens (every other byte identical); "
                  "the pane shows it; two Author entries after Open");
        writePath(evidence("out/"+item.name+"-edited.fe"),edited);

        // ---- 3. invalid edits -------------------------------------------------------
        const auto modelBefore=author->model().toJson();
        vertexTable->item(item.row,item.column)->setText("1 +");
        QTest::qWait(20);
        check(author->source()==edited && author->model().toJson()==modelBefore &&
              status->text().startsWith("Refused:"),
              tag+"an invalid table edit (1 +) is refused with a reason and changes nothing: "+
                  status->text().section('.',0,0));
        auto typed=paneText();
        const auto at=typed.indexOf(QRegularExpression("^vertices",QRegularExpression::MultilineOption|
                                                        QRegularExpression::CaseInsensitiveOption));
        const auto lineEnd=typed.indexOf('\n',at);
        typed.insert(lineEnd+1,"99  1 2\n");
        pane->setPlainText(typed);
        QTest::qWait(20);
        const bool enabled=applyText->isEnabled();
        click(applyText);
        check(at>=0 && enabled && paneText()==typed && author->source()==edited &&
              author->model().toJson()==modelBefore && textState->text().startsWith("Text not valid") &&
              status->text().startsWith("Text not applied"),
              tag+"an invalid typed text (vertex 99 with two coordinates) is refused on Apply text, stays in the "
                  "pane exactly as typed, and the editors keep the last valid model: "+textState->text());
        click(discardText);
        check(paneText()==lf(edited) && !applyText->isEnabled(),
              tag+"Discard text edits restores the pane to the model's text");

        // ---- 4. save and external change --------------------------------------------
        const auto saved=evidence("out/"+item.name+".fe");
        QFile::remove(saved);
        check(shell.saveAuthorModel(saved,&why) && readPath(saved)==edited && !author->isDirty(),
              tag+"Save model .fe writes exactly the edited text and is the new baseline");
        writePath(saved,edited+"\n// changed by another program\n");
        shell.renderAuthor();
        const bool detected=shell.authorFileChangedOnDisk() && textState->text().contains("changed on disk");
        vertexTable->item(item.row,item.column)->setText(item.coordinate+"0");
        QTest::qWait(20);
        consent=false; asked.clear();
        const bool refused=!shell.saveAuthorModel(saved,&why);
        check(detected && refused && asked.size()==1 && asked[0].contains("changed on disk") &&
              readPath(saved).endsWith("// changed by another program\n"),
              tag+"a change another program made to the saved file is shown in the text state, and a save over "
                  "it asks first; declined, the file keeps the external change ("+why+")");
        consent=true;
        auto *compare=shell.findChild<QPushButton *>("authorCompare");
        const auto held=author->source();
        const bool compareEnabled=compare && compare->isEnabled();
        click(compare);
        const auto disk=readPath(saved);
        check(compareEnabled && paneText()==lf(disk) && author->source()==held && applyText->isEnabled(),
              tag+"Compare with disk shows the changed file in the text pane as typed text; the document is "
                  "unchanged until Apply text");
        click(discardText);
        check(paneText()==lf(held) && author->source()==held,tag+"Discard keeps the document (Keep)");
        author->undo();
        shell.renderAuthor();
        check(shell.saveAuthorModel(saved,&why) && readPath(saved)==edited && asked.size()==2,
              tag+"after undoing the extra edit and consenting, Save writes the edited text over it");
        const auto json=evidence("out/"+item.name+".evmodel.json");
        QFile::remove(json);
        const auto idsSaved=allIds(author->model());
        check(shell.saveAuthorDocument(json,&why) && readPath(json).contains("\"source\""),
              tag+"Save author document writes the versioned JSON with the kept text");

        // ---- 5. reopen --------------------------------------------------------------
        author->newEmpty();
        why.clear();
        check(shell.openAuthorDocument(json,&why) && author->source()==edited && allIds(author->model())==idsSaved &&
              author->textPreserved() && !author->isDirty(),
              tag+"Open author document restores the exact edited text and all "+QString::number(idsSaved.size())+
                  " AuthorIds "+why);
        author->newEmpty();
        const bool reopened=shell.openAuthorModel(saved,&why);
        const auto idsReopened=allIds(author->model());
        int kept=0;
        for(int i=0;i<qMin(idsSaved.size(),idsReopened.size());++i) kept+=idsSaved[i]==idsReopened[i];
        const bool annotated=QString::fromUtf8(edited).contains("// @author ");
        log<<tag<<"reopen .fe: AuthorIds kept "<<kept<<'/'<<idsSaved.size()<<(annotated?" (annotated)":"")<<'\n';
        check(reopened && author->source()==edited && paneText()==lf(edited) &&
              (!annotated || kept==idsSaved.size()),
              tag+"Open .fe of the saved file shows the same bytes"+
                  (annotated?QString("; its // @author comments restore all %1 AuthorIds").arg(kept):
                   QString("; a plain datafile carries no AuthorIds (the author document does)")));

        // ---- 6. apply and CLI -------------------------------------------------------
        const auto generation=active.stateGeneration;
        const bool applyEnabled=apply->isEnabled();
        click(apply);
        const bool applied=wait([&] { return !shell.authorValidation && active.stateGeneration>generation &&
                                             active.ready && shell.modelOrigin==Shell::ModelOrigin::Author; },120000);
        check(applyEnabled && applied &&
              QFileInfo(shell.loadedModelPath).absoluteFilePath()==QFileInfo(saved).absoluteFilePath(),
              tag+"Apply validates the reopened model in a disposable engine and loads the saved file itself");
        const QStringList script={"printf \"21a load %.15g\\n\", total_energy","g 10",
                                  "printf \"21a g10 %.15g\\n\", total_energy"};
        const auto start=active.stdoutBytes.size();
        bool typedOk=true;
        for(const auto &command:script) typedOk&=finished(type(command));
        wait([&] { return active.stdoutBytes.mid(start).contains("21a g10"); },10000);
        const auto guiLines=markedLines(active.stdoutBytes.mid(start));
        QProcess cli;
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("EVOLVERPATH",QDir::toNativeSeparators(root.filePath("fe"))+";"+
                                         QDir::toNativeSeparators(root.filePath("doc")));
        cli.setProcessEnvironment(environment);
        cli.setWorkingDirectory(evidence("out"));
        cli.setProgram(root.filePath("bin/evolver.exe"));
        cli.setArguments({"-p1",QFileInfo(saved).fileName()});
        cli.start();
        cli.write((script.join('\n')+"\nq\nq\n").toUtf8());
        cli.closeWriteChannel();
        cli.waitForFinished(180000);
        const auto out=cli.readAllStandardOutput();
        writePath(evidence("cli/"+item.name+"-cli.txt"),out);
        const auto cliLines=markedLines(out);
        log<<tag<<"GUI: "<<guiLines.join(" | ")<<"\n"<<tag<<"CLI: "<<cliLines.join(" | ")<<'\n';
        check(typedOk && guiLines.size()==2 && cliLines==guiLines,
              tag+"the applied model and the plain CLI (-p1) on the saved file print the same energy strings "
                  "at load and after g 10: "+guiLines.join(" | "));
    }

    // ---- 7. Apply text and Format are history entries (cube) ------------------------------
    {
        QString why;
        author->newEmpty();
        shell.openAuthorModel(evidence("in/cube.fe"),&why);
        const auto opened=author->source();
        // The pane shows lines; Apply text keeps the file's own newlines.
        const auto bytesOf=[&](const QString &text) {
            auto bytes=text.toUtf8();
            if(opened.contains("\r\n")) bytes.replace("\n","\r\n");
            return bytes;
        };
        auto typed=paneText();
        typed=typed.left(typed.indexOf(QRegularExpression("^read",QRegularExpression::MultilineOption)));
        typed.replace("2  1.0 0.0 0.0","2  1.0 0.0 0.0625");
        pane->setPlainText(typed);
        QTest::qWait(20);
        click(applyText);
        const bool textApplied=author->historyActions().value(1)=="Edit model text" &&
            author->sourceOnlyRegions().isEmpty() && author->model().vertices[1].coordinates[2]=="0.0625" &&
            author->source()==bytesOf(typed);
        check(textApplied && format->isEnabled(),
              "cube: Apply text of a typed edit (vertex 2 z, the read section removed) is one Author entry; the "
              "tables show the new coordinate and Format becomes available (no source-only text left)");
        const auto ids=allIds(author->model());
        click(format);
        check(author->historyActions().value(2)=="Format model text" && !author->textPreserved() &&
              author->source()==author->model().emitCanonical().source && allIds(author->model())==ids &&
              paneText()==lf(author->source()),
              "cube: Format replaces the text with the generated form as one Author entry; AuthorIds kept");
        author->undo(); shell.renderAuthor();
        const bool undoFormat=author->source()==bytesOf(typed) && author->textPreserved();
        author->undo(); shell.renderAuthor();
        check(undoFormat && author->source()==opened && paneText()==lf(opened) &&
              author->model().vertices[1].coordinates[2]=="0.0",
              "cube: Author Undo restores the typed text, then the opened file's text and its coordinate");
        author->redo(); author->redo(); shell.renderAuthor();
        check(!author->textPreserved() && author->source()==author->model().emitCanonical().source,
              "cube: Author Redo reapplies Apply text and Format");
        // Reload replaces the document with the changed file as a new baseline.
        shell.openAuthorModel(evidence("out/cube.fe"),&why);
        writePath(evidence("out/cube.fe"),readPath(evidence("out/cube.fe"))+"\n// changed again\n");
        shell.renderAuthor();
        auto *reload=shell.findChild<QPushButton *>("authorReload");
        const bool reloadEnabled=reload->isEnabled();
        click(reload);
        check(reloadEnabled && author->source()==readPath(evidence("out/cube.fe")) &&
              author->historyActions()==QStringList{"Open cube.fe"} && !author->isDirty() &&
              !shell.authorFileChangedOnDisk() && !reload->isEnabled(),
              "cube: Reload from disk replaces the document with the changed file as a new baseline");
        pane->setPlainText(paneText()+"\n");
        QTest::qWait(20);
        const bool blocked=!shell.findChild<QPushButton *>("authorSaveModel")->isEnabled() &&
                           !shell.findChild<QPushButton *>("authorSaveDocument")->isEnabled();
        click(discardText);
        check(blocked && shell.findChild<QPushButton *>("authorSaveModel")->isEnabled(),
              "cube: while typed text is pending, Save model .fe and Save author document wait for Apply or Discard");
        // 21c: a structural gesture on kept text with source-only regions is a
        // preserving patch (21a refused it); Format is still refused there.
        shell.openAuthorModel(evidence("in/cube.fe"),&why);
        const auto openedCube=author->source();
        const auto size=author->historySize();
        const bool placed=!author->addVertex({"2","2","2"}).isEmpty() && author->historySize()==size+1 &&
                          author->textPreserved() && author->sourceOnlyRegions().isEmpty() && author->keptSource().size()==1;
        const auto newline=QByteArray(openedCube.contains("\r\n")?"\r\n":"\n");
        auto expected=openedCube;
        expected.replace("8  0.0 1.0 1.0"+newline,"8  0.0 1.0 1.0"+newline+"9  2  2  2"+newline);
        why.clear();
        const bool formatRefused=!author->formatText(&why) && author->historySize()==size+1;
        check(placed && author->source()==expected && formatRefused,
              "cube: Place vertex on kept text with a read section inserts one line after vertex 8 and keeps the "
              "read section (21c patch; 21a refused it); Format is refused ("+why+")");
    }

    check(active.ready,"the active simulation is ready at the end");
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
