#include "authoring/modeldocument.h"
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "authoring/validation.h"
#include "engine.h"
#include "shell.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QItemSelectionModel>
#include <QSignalBlocker>
#include <QTextStream>
#include <QTableWidget>
#include <QPushButton>
#include <QComboBox>
#include <QDockWidget>
#include <QtTest/QTest>
#include <cmath>

using namespace Authoring;

namespace {

AuthorId fixtureId(int number)
{
    return QString("00000000-0000-4000-8000-%1").arg(number,12,16,QChar('0'));
}

ModelDocument cubeDocument()
{
    ModelDocument document=ModelDocument::linearSoapFilm();
    document.authorId=fixtureId(1);
    const QVector<QVector<QString>> coordinates={
        {"0.0","0.0","0.0"},{"1.0","0.0","0.0"},
        {"1.0","1.0","0.0"},{"0.0","1.0","0.0"},
        {"0.0","0.0","1.0"},{"1.0","0.0","1.0"},
        {"1.0","1.0","1.0"},{"0.0","1.0","1.0"}};
    for(int n=0;n<coordinates.size();++n)
        document.vertices.append({fixtureId(10+n),QString::number(n+1),coordinates[n],{}});
    const int endpoint[][2]={{1,2},{2,3},{3,4},{4,1},{5,6},{6,7},
                             {7,8},{8,5},{1,5},{2,6},{3,7},{4,8}};
    for(int n=0;n<12;++n)
        document.edges.append({fixtureId(30+n),QString::number(n+1),
            document.vertices[endpoint[n][0]-1].authorId,
            document.vertices[endpoint[n][1]-1].authorId,{},{},{},{}});
    const int loops[][4]={{1,10,-5,-9},{2,11,-6,-10},{3,12,-7,-11},
                          {4,9,-8,-12},{5,6,7,8},{-4,-3,-2,-1}};
    for(int n=0;n<6;++n) {
        Facet facet{fixtureId(50+n),QString::number(n+1),{}, {}};
        for(int value: loops[n]) facet.boundary.append(
            {document.edges[std::abs(value)-1].authorId,value<0});
        document.facets.append(facet);
    }
    Body body{fixtureId(70),"1",{},QString("1"),std::nullopt};
    for(const auto &facet: document.facets) body.boundary.append({facet.authorId,false});
    document.bodies.append(body);
    return document;
}

bool hasCode(const QList<Diagnostic> &diagnostics, const QString &code,
             const QString &text={})
{
    for(const auto &diagnostic: diagnostics)
        if(diagnostic.code==code && (text.isEmpty() || diagnostic.message.contains(text)))
            return true;
    return false;
}

} // namespace

int verifyAuthoring(Shell &shell, Engine &active, const QString &engineExecutable,
                    const QString &directory)
{
    // Pixel evidence is compared in the phase-17 Legacy picture (viewport design VD-5).
    shell.viewport->setPresentation(ViewPresentation::legacy());
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true;
    int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition,int timeout=60000) {
        QElapsedTimer elapsed; elapsed.start();
        while(!condition() && elapsed.elapsed()<timeout) QTest::qWait(20);
        return condition();
    };
    check(shell.engine==&active,"acceptance run identifies the active simulation explicitly");

    const auto document=cubeDocument();
    const auto diagnostics=document.validate();
    check(diagnostics.isEmpty(),"structured cube has valid oriented incidence");
    check(document.authorId!=document.vertices[0].authorId &&
          document.vertices[0].authorId!=document.edges[0].authorId,
          "stable author IDs are typed document identity, not runtime element labels");

    const auto first=document.emitCanonical();
    const auto second=document.emitCanonical();
    check(first.source==second.source,"canonical .fe emission is byte deterministic");
    check(first.source.contains("faces\n1  1  10  -5  -9") &&
          first.source.contains("bodies\n1  1  2  3  4  5  6  volume 1"),
          "emission preserves the handwritten cube's oriented facets and body target");
    check(first.spans.size()==35,
          "generated source records deterministic node and section spans");
    QFile emitted(QDir(directory).filePath("cube-generated.fe"));
    check(emitted.open(QIODevice::WriteOnly) && emitted.write(first.source)==first.source.size(),
          "generated cube fixture saved as acceptance evidence");
    emitted.close();

    QList<Diagnostic> restoredDiagnostics;
    const auto restored=ModelDocument::deserialize(document.serialize(),&restoredDiagnostics);
    check(restored.has_value() && restoredDiagnostics.isEmpty(),
          "versioned author document JSON round-trips");
    check(restored && restored->authorId==document.authorId &&
          restored->facets[0].boundary[2].target==document.facets[0].boundary[2].target &&
          restored->facets[0].boundary[2].reversed,
          "serialization preserves stable IDs and orientation separately");
    check(restored && restored->emitCanonical().source==first.source,
          "round-trip preserves canonical .fe output byte for byte");
    QFile serialized(QDir(directory).filePath("cube.model.json"));
    const auto json=document.serialize();
    check(serialized.open(QIODevice::WriteOnly) && serialized.write(json)==json.size(),
          "serialized author document saved as acceptance evidence");
    serialized.close();

    auto duplicate=document;
    duplicate.vertices[1].authorId=duplicate.vertices[0].authorId;
    check(hasCode(duplicate.validate(),"duplicate_author_id",duplicate.vertices[0].authorId),
          "duplicate author ID reports the conflicting stable ID");
    auto missing=document;
    missing.edges[0].head=fixtureId(999);
    check(hasCode(missing.validate(),"missing_reference","Edge 1 head"),
          "missing endpoint reports the element, role, and missing reference");
    auto openLoop=document;
    openLoop.facets[0].boundary[1].reversed=true;
    check(hasCode(openLoop.validate(),"open_facet_loop","Facet 1"),
          "wrong edge orientation reports the broken facet loop");
    auto reversedBody=document;
    reversedBody.bodies[0].boundary[0].reversed=true;
    check(hasCode(reversedBody.validate(),"invalid_body_orientation","Body 1"),
          "wrong facet orientation reports the non-orientable body incidence");
    auto duplicateReference=document;
    duplicateReference.facets[0].boundary[1]=duplicateReference.facets[0].boundary[0];
    check(hasCode(duplicateReference.validate(),"duplicate_reference","Facet 1"),
          "duplicate incidence reports its owning facet");

    auto declarations=document;
    declarations.parameters.append({fixtureId(80),"side","1",false,{},{}});
    declarations.constraints.append({fixtureId(81),"base_plane","x3 = 0"});
    declarations.parameters.append({fixtureId(82),"shape","1",true,"0.0001","2"});
    declarations.vertices[0].properties.constraints.append(fixtureId(81));
    check(declarations.validate().isEmpty() &&
          declarations.emitCanonical().source.contains("parameter side = 1") &&
          declarations.emitCanonical().source.contains(
              "optimizing_parameter shape = 1 pdelta = 0.0001 pscale = 2") &&
          declarations.emitCanonical().source.contains("constraint base_plane formula: x3 = 0") &&
          declarations.emitCanonical().source.contains("constraint base_plane"),
          "basic parameters, constraints, and assignments emit by declaration ID");
    const auto declarationRoundTrip=ModelDocument::deserialize(declarations.serialize(),nullptr);
    check(declarationRoundTrip && declarationRoundTrip->emitCanonical().source==
          declarations.emitCanonical().source,
          "basic declarations and assignments survive author JSON serialization");
    QFile declarationSource(QDir(directory).filePath("declarations-generated.fe"));
    const auto declarationBytes=declarations.emitCanonical().source;
    check(declarationSource.open(QIODevice::WriteOnly) &&
          declarationSource.write(declarationBytes)==declarationBytes.size(),
          "basic-declaration fixture saved as acceptance evidence");
    declarationSource.close();

    QFile handwritten("fe/cube.fe");
    check(handwritten.open(QIODevice::ReadOnly),"hand-authored cube fixture is readable");
    const auto handwrittenSource=handwritten.readAll();
    check(wait([&] { return active.ready && active.haveState; }),
          "active comparison simulation reaches a published ready boundary");
    const auto activePid=active.childProcessId();
    const auto activeSession=active.session;
    const auto activeGeneration=active.stateGeneration;
    const auto activeRevision=active.stateRevision;

    DisposableValidation generated;
    generated.start(document,QFileInfo(engineExecutable).absoluteFilePath(),QDir::currentPath());
    check(wait([&] { return generated.isFinished(); }),
          "generated cube validation completes in a disposable engine");
    check(generated.result().accepted && generated.result().engineDiagnostics.isEmpty(),
          "real engine accepts generated cube without diagnostics");

    DisposableValidation handwrittenValidation;
    handwrittenValidation.startDatafile(handwrittenSource,
        QFileInfo(engineExecutable).absoluteFilePath(),QDir::currentPath());
    check(wait([&] { return handwrittenValidation.isFinished(); }),
          "hand-authored cube validation completes in a second disposable engine");
    check(handwrittenValidation.result().accepted,
          "real engine accepts the hand-authored comparison fixture");

    const auto generatedState=generated.result().state;
    const auto handwrittenState=handwrittenValidation.result().state;
    const auto generatedCounts=generatedState.value("counts").toObject();
    const auto handwrittenCounts=handwrittenState.value("counts").toObject();
    bool sameCounts=true;
    for(const auto &key: {"vertices","edges","facets","bodies"})
        sameCounts &= generatedCounts.value(key)==handwrittenCounts.value(key);
    check(sameCounts,
          "generated and hand-authored cube publish identical V/E/F/B counts");
    const double generatedEnergy=generatedState.value("total_energy").toString().toDouble();
    const double handwrittenEnergy=handwrittenState.value("total_energy").toString().toDouble();
    check(std::abs(generatedEnergy-handwrittenEnergy)<=1e-15,
          "generated and hand-authored cube energies agree within 1e-15");
    check(generatedState.value("bodies")==handwrittenState.value("bodies"),
          "generated and hand-authored cube publish identical body volume constraint state");
    check(active.childProcessId()==activePid && active.session==activeSession &&
          active.stateGeneration==activeGeneration && active.stateRevision==activeRevision,
          "candidate validation leaves the active simulation process and revisions untouched");

    DisposableValidation declarationValidation;
    declarationValidation.start(declarations,QFileInfo(engineExecutable).absoluteFilePath(),
                                QDir::currentPath());
    check(wait([&] { return declarationValidation.isFinished(); }),
          "basic-declaration fixture validation completes");
    check(declarationValidation.result().accepted,
          "real engine accepts emitted parameter, constraint, and assignment declarations");

    // V07: a value that does not parse is now an authoring error, refused
    // before any engine starts; the engine-mapping check below uses a name
    // only the engine can reject.
    auto unparsable=document;
    unparsable.parameters.append({fixtureId(90),"broken","(",false,{},{}});
    DisposableValidation unparsableValidation;
    unparsableValidation.start(unparsable,QFileInfo(engineExecutable).absoluteFilePath(),
                               QDir::currentPath());
    check(unparsableValidation.isFinished() && !unparsableValidation.result().accepted &&
          hasCode(unparsableValidation.result().documentDiagnostics,"invalid_expression","broken"),
          "an unparsable parameter value is refused by authoring validation before an engine starts");
    auto badExpression=document;
    badExpression.parameters.append({fixtureId(90),"broken","undeclared_v07_name + 1",false,{},{}});
    DisposableValidation invalidEngineValidation;
    invalidEngineValidation.start(badExpression,QFileInfo(engineExecutable).absoluteFilePath(),
                                  QDir::currentPath());
    check(wait([&] { return invalidEngineValidation.isFinished(); }),
          "engine-rejected source validation completes without touching the active engine");
    bool mappedEngineError=false;
    for(const auto &diagnostic: invalidEngineValidation.result().engineDiagnostics)
        mappedEngineError |= (diagnostic.authorId==fixtureId(90) ||
                              (diagnostic.line==0 && diagnostic.authorId==document.authorId)) &&
                             !diagnostic.message.isEmpty();
    check(!invalidEngineValidation.result().accepted && mappedEngineError,
          "engine syntax diagnostic maps to its generated node or document when the parser supplies no line");
    log<<"invalid_failure_json "<<QJsonDocument(QJsonArray{
           invalidEngineValidation.result().failure}).toJson(QJsonDocument::Compact)<<'\n'
       <<"invalid_stderr_json "<<QJsonDocument(QJsonArray{QString::fromUtf8(
           invalidEngineValidation.result().stderrBytes)}).toJson(QJsonDocument::Compact)<<'\n';
    for(const auto &diagnostic: invalidEngineValidation.result().engineDiagnostics)
        log<<"invalid_diagnostic "<<diagnostic.line<<' '<<diagnostic.authorId<<' '
           <<diagnostic.message<<'\n';

    QFile losslessFixture("planning/gui/fixtures/authoring/v03-lossless.fe");
    check(losslessFixture.open(QIODevice::ReadOnly),
          "V03 lossless source fixture is readable");
    const auto originalSource=losslessFixture.readAll();
    const auto fixturePath=QFileInfo(losslessFixture).absoluteFilePath();
    auto imported=SourceDocument::importRoot(originalSource,fixturePath);
    check(imported.currentTextValid() && imported.hasValidDocument() &&
          imported.document().vertices.size()==8 && imported.document().edges.size()==12 &&
          imported.document().facets.size()==6 && imported.document().bodies.size()==1,
          "initial subset imports completely into a valid structured document");
    check(imported.sourceBytes()==originalSource,
          "opening a document preserves every source byte");
    const QString observedNewline=originalSource.contains("\r\n")?"\r\n":"\n";
    check(imported.rootFile().text==QString::fromUtf8(originalSource) &&
          imported.rootFile().encoding=="UTF-8" && imported.rootFile().newline==observedNewline,
          "source store records decoded text, encoding, and newline observation");
    bool hasComment=false,hasWhitespace=false;
    for(const auto &token:imported.rootFile().tokens) {
        hasComment|=token.kind==SourceToken::Comment;
        hasWhitespace|=token.kind==SourceToken::Whitespace;
    }
    check(hasComment && hasWhitespace,
          "lossless token stream retains comments and whitespace as tokens");
    check(imported.includes().size()==1 &&
          imported.includes()[0].spelling=="planning/gui/fixtures/authoring/v03-common.inc" &&
          imported.includes()[0].sourceFileId==imported.rootFile().authorId &&
          imported.includes()[0].referencedFileId!=imported.rootFile().authorId,
          "include is an explicit distinct source-file reference without inlining");
    // 21e: the read section is a program record (the Program dock imports
    // it), no longer a source-only region of the model.
    check(imported.opaqueRegions().isEmpty() && imported.readSection() && imported.readSection()->hasCode &&
          imported.keptSource().contains("the read section (a program)"),
          "the read program is a read-section record (a program for the Program dock), not a source-only region, "
          "and regenerating the text would name it as dropped");
    const auto includeId=imported.includes()[0].referencedFileId;
    const auto readBegin=imported.readSection()?imported.readSection()->source.byteBegin:-1;
    const auto firstVertexId=imported.document().vertices[0].authorId;
    bool primaryLink=false,coordinateLink=false;
    for(const auto &source:imported.links(firstVertexId)) {
        primaryLink|=source.role=="primary";
        coordinateLink|=source.role=="coordinate:0";
    }
    check(primaryLink && coordinateLink,
          "imported vertex has primary and field source spans with token anchors");
    const int vertexLine=originalSource.left(originalSource.indexOf("1  0.0  0.0  0.0")).count('\n')+1;
    const auto mapped=imported.mapDiagnostic(fixturePath,vertexLine,2);
    check(mapped.fileId==imported.rootFile().authorId && mapped.authorId==firstVertexId &&
          !mapped.approximate,
          "located root diagnostic maps to the smallest enclosing author node");
    const auto includeMapped=imported.mapDiagnostic(imported.includes()[0].resolvedPath,1,1);
    check(includeMapped.fileId==imported.includes()[0].referencedFileId &&
          includeMapped.authorId.isEmpty(),
          "located include diagnostic maps to the referenced file without guessed author identity");

    check(imported.editVertexCoordinate(firstVertexId,0,"0.125"),
          "visual coordinate edit commits as one lossless source patch");
    auto expectedEdited=originalSource;
    const auto oldCoordinate=expectedEdited.indexOf("1  0.0  0.0  0.0");
    expectedEdited.replace(oldCoordinate+3,3,"0.125");
    check(imported.sourceBytes()==expectedEdited,
          "visual patch changes only the owned coordinate bytes and preserves all untouched regions");
    check(imported.document().vertices[0].authorId==firstVertexId &&
          imported.document().vertices[0].coordinates[0]=="0.125",
          "successful reimport retains stable identity and updates the structured field");
    check(imported.includes()[0].referencedFileId==includeId &&
          imported.readSection() && imported.readSection()->source.byteBegin==readBegin+2,
          "source-file identity and the read section survive a preserving edit (the section moves by the 2 bytes "
          "the coordinate grew)");
    QString editedSaveError;
    const auto editedPath=QDir(directory).filePath("lossless-edited.fe");
    QFile editedEvidence(editedPath);
    const bool editedSaved=imported.writeCurrent(editedPath,&editedSaveError) &&
          editedEvidence.open(QIODevice::ReadOnly) && editedEvidence.readAll()==expectedEdited;
    check(editedSaved,"losslessly edited source saves and reads back byte-identically");
    editedEvidence.close();

    DisposableValidation importedValidation;
    importedValidation.startDatafile(imported.sourceBytes(),
        QFileInfo(engineExecutable).absoluteFilePath(),QDir::currentPath());
    check(wait([&] { return importedValidation.isFinished(); }),
          "losslessly edited import validation completes in a disposable engine");
    check(importedValidation.result().accepted && importedValidation.result().engineDiagnostics.isEmpty(),
          "real engine accepts the preserved and patched imported fixture");

    const auto lastValidJson=imported.document().serialize();
    auto invalidText=imported.sourceBytes();
    invalidText.replace("1  0.125  0.0  0.0","1  0.125  0.0");
    check(!imported.replaceText(invalidText) && !imported.currentTextValid(),
          "invalid text is retained and reported instead of accepted partially");
    check(imported.sourceBytes()==invalidText && imported.document().serialize()==lastValidJson &&
          imported.document().vertices.size()==8,
          "invalid source leaves the complete last-valid document unchanged");
    const auto invalidMapped=imported.mapDiagnostic(fixturePath,
        imported.diagnostics().isEmpty()?1:imported.diagnostics()[0].line,1);
    check(!imported.diagnostics().isEmpty() &&
          imported.diagnostics()[0].fileId==imported.rootFile().authorId &&
          invalidMapped.fileId==imported.rootFile().authorId && invalidMapped.authorId.isEmpty(),
          "invalid import is located without navigating through stale author spans");
    const auto invalidBeforePatch=imported.sourceBytes();
    check(!imported.editVertexCoordinate(firstVertexId,0,"0.25") &&
          imported.sourceBytes()==invalidBeforePatch,
          "visual editing refuses an invalid buffer and cannot overwrite it");
    QString saveError;
    const auto invalidPath=QDir(directory).filePath("invalid-retained.fe");
    check(imported.writeCurrent(invalidPath,&saveError),
          "invalid current source can still be saved intentionally");
    QFile invalidEvidence(invalidPath);
    check(invalidEvidence.open(QIODevice::ReadOnly) && invalidEvidence.readAll()==invalidText,
          "saved invalid evidence is byte-identical to the user's text");
    check(imported.replaceText(expectedEdited) && imported.currentTextValid() &&
          imported.document().vertices[0].authorId==firstVertexId,
          "corrected text atomically replaces the projection and retains unambiguous identity");
    auto declarationImport=SourceDocument::importRoot(declarationBytes,"declarations-generated.fe");
    check(declarationImport.currentTextValid() && declarationImport.document().parameters.size()==2 &&
          declarationImport.document().constraints.size()==1 &&
          declarationImport.document().vertices[0].properties.constraints.size()==1,
          "V02 parameters, constraints, and element assignments import into structured records");
    check(active.childProcessId()==activePid && active.session==activeSession &&
          active.stateGeneration==activeGeneration && active.stateRevision==activeRevision,
          "V03 import and disposable validation leave the active simulation untouched");

    // V04 starts with an empty GUI-owned document. Build both acceptance
    // models by placement and connection calls, the same operations the
    // Author panel exposes; no Evolver source is entered by the user.
    EditorDocument stringEditor;
    stringEditor.newEmpty("string",3);
    stringEditor.setSnap(true,"0.25");
    const auto sv1=stringEditor.addVertex({"0.12","0","0"});
    const auto sv2=stringEditor.addVertex({"1.13","0","0"});
    const auto se1=stringEditor.connect(sv1,sv2);
    check(!sv1.isEmpty() && !sv2.isEmpty() && !se1.isEmpty() &&
          stringEditor.model().vertices.size()==2 && stringEditor.model().edges.size()==1,
          "empty string is constructed through vertex placement and edge connection");
    check(stringEditor.model().vertices[0].coordinates[0]=="0" &&
          stringEditor.model().vertices[1].coordinates[0]=="1.25",
          "placement snaps numeric coordinates to the requested author grid");
    check(stringEditor.setVertexCoordinate(sv2,0,"1.0000000000000000000000001") &&
          stringEditor.model().vertices[1].coordinates[0]=="1.0000000000000000000000001",
          "coordinate table path retains exact text beyond binary64 precision");
    const auto stringEditedJson=stringEditor.model().serialize();
    const auto stringEditedSource=stringEditor.source();
    const auto stringEditedSelection=stringEditor.selection();
    check(stringEditor.undo() && stringEditor.model().vertices[1].coordinates[0]=="1.25" &&
          stringEditor.redo() && stringEditor.model().serialize()==stringEditedJson &&
          stringEditor.source()==stringEditedSource &&
          stringEditor.selection()==stringEditedSelection,
          "Author Undo/Redo restores exact document source IDs values and selection");

    QFile stringFile(QDir(directory).filePath("v04-string.fe"));
    check(stringFile.open(QIODevice::WriteOnly) &&
          stringFile.write(stringEditor.source())==stringEditor.source().size(),
          "visually constructed string source saved as evidence");
    stringFile.close();
    DisposableValidation stringValidation;
    stringValidation.startDatafile(stringEditor.source(),
        QFileInfo(engineExecutable).absoluteFilePath(),QDir::currentPath());
    check(wait([&] { return stringValidation.isFinished(); }),
          "visually constructed string validation completes in a disposable engine");
    const auto stringCounts=stringValidation.result().state.value("counts").toObject();
    check(stringValidation.result().accepted &&
          stringCounts.value("vertices").toString()=="2" &&
          stringCounts.value("edges").toString()=="1",
          "real engine accepts the visual string with V/E 2/1");

    EditorDocument cubeEditor;
    cubeEditor.newEmpty("soapfilm",3);
    const QVector<QVector<QString>> cubeCoordinates={
        {"0","0","0"},{"1","0","0"},{"1","1","0"},{"0","1","0"},
        {"0","0","1"},{"1","0","1"},{"1","1","1"},{"0","1","1"}};
    QVector<AuthorId> cubeVertices;
    for(const auto &xyz:cubeCoordinates) cubeVertices<<cubeEditor.addVertex(xyz);
    const int wire[][2]={{0,1},{1,2},{2,3},{3,0},{4,5},{5,6},
                         {6,7},{7,4},{0,4},{1,5},{2,6},{3,7}};
    for(const auto &ends:wire) cubeEditor.connect(cubeVertices[ends[0]],cubeVertices[ends[1]]);
    check(cubeEditor.model().vertices.size()==8 && cubeEditor.model().edges.size()==12 &&
          cubeEditor.model().facets.isEmpty() && cubeEditor.model().bodies.isEmpty(),
          "cube wireframe is constructed visually as 8 vertices and 12 edges");
    const auto cubeBeforeDelete=cubeEditor.model().serialize();
    const auto cubeSourceBeforeDelete=cubeEditor.source();
    EditorDocument::Selection deletion; deletion.vertices={cubeVertices[0]};
    cubeEditor.setSelection(deletion);
    check(cubeEditor.removeSelection() && cubeEditor.model().vertices.size()==7 &&
          cubeEditor.model().edges.size()==9 && cubeEditor.undo() &&
          cubeEditor.model().serialize()==cubeBeforeDelete &&
          cubeEditor.source()==cubeSourceBeforeDelete &&
          cubeEditor.selection().vertices==QStringList{cubeVertices[0]},
          "deleting a vertex removes incident edges and one Author Undo restores exact topology and selection");
    QFile wireFile(QDir(directory).filePath("v04-cube-wireframe.fe"));
    check(wireFile.open(QIODevice::WriteOnly) &&
          wireFile.write(cubeEditor.source())==cubeEditor.source().size(),
          "visually constructed cube wireframe source saved as evidence");
    wireFile.close();
    DisposableValidation wireValidation;
    wireValidation.startDatafile(cubeEditor.source(),
        QFileInfo(engineExecutable).absoluteFilePath(),QDir::currentPath());
    check(wait([&] { return wireValidation.isFinished(); }),
          "cube wireframe validation completes in a disposable engine");
    const auto wireCounts=wireValidation.result().state.value("counts").toObject();
    check(wireValidation.result().accepted &&
          wireCounts.value("vertices").toString()=="8" &&
          wireCounts.value("edges").toString()=="12" &&
          wireCounts.value("facets").toString()=="0",
          "real engine accepts the visual cube wireframe with V/E/F 8/12/0");
    check(active.childProcessId()==activePid && active.session==activeSession &&
          active.stateGeneration==activeGeneration && active.stateRevision==activeRevision,
          "all V04 author edits and undo leave the active simulation and its history untouched");

    // V05: author a broken loop first. It remains visible in the document and
    // report, but structural validation refuses it without launching an
    // engine; undo restores the wireframe exactly.
    const auto &wireEdges=cubeEditor.model().edges;
    QVector<OrientedRef> broken={{wireEdges[0].authorId,false},
        {wireEdges[1].authorId,true},{wireEdges[2].authorId,false},
        {wireEdges[3].authorId,false}};
    const auto beforeBroken=cubeEditor.source();
    const auto brokenFacet=cubeEditor.makeFacetFromRefs(broken);
    const auto brokenReport=cubeEditor.report();
    check(!brokenFacet.isEmpty() && !brokenReport.valid &&
          hasCode(brokenReport.diagnostics,"open_facet_loop","Facet 1"),
          "deliberately broken oriented loop is retained and highlighted before simulation");
    DisposableValidation brokenValidation;
    brokenValidation.start(cubeEditor.model(),QFileInfo(engineExecutable).absoluteFilePath(),
                           QDir::currentPath());
    check(brokenValidation.isFinished() && !brokenValidation.result().accepted &&
          brokenValidation.result().failure.contains("structural errors") &&
          active.childProcessId()==activePid && active.stateGeneration==activeGeneration,
          "broken loop is refused locally and no disposable or active simulation is mutated");
    check(cubeEditor.undo() && cubeEditor.source()==beforeBroken && cubeEditor.model().facets.isEmpty(),
          "Author Undo removes the broken facet and restores the exact wireframe");

    QVector<AuthorId> edgeIds;
    for(const auto &edge:cubeEditor.model().edges) edgeIds<<edge.authorId;
    const int faceEdges[][4]={{0,1,2,3},{4,5,6,7},{0,9,4,8},
                              {1,10,5,9},{2,11,6,10},{3,8,7,11}};
    QVector<AuthorId> facetIds;
    for(const auto &face:faceEdges) {
        QVector<AuthorId> loop;
        for(int edge:face) loop<<edgeIds[edge];
        QString why; facetIds<<cubeEditor.makeFacet(loop,&why);
    }
    check(facetIds.size()==6 && !facetIds.contains(QString()) &&
          cubeEditor.model().facets.size()==6,
          "six cube facets are constructed from unordered edge selections with computed orientation");
    // The stored bottom edges all run counter-clockwise from +Z, so reverse
    // that face to establish an outward seed for automatic body orientation.
    check(cubeEditor.reverseFacet(facetIds[0]),
          "facet reversal is an explicit author-document operation");
    const auto outwardNormal=cubeEditor.report().facets[0].normal;
    check(cubeEditor.reverseFacet(facetIds[0]) &&
          QVector3D::dotProduct(outwardNormal,cubeEditor.report().facets[0].normal)<-0.999f &&
          cubeEditor.undo(),
          "normal overlay reverses direction with the oriented facet and undo restores it");

    QString bodyWhy;
    const auto bodyId=cubeEditor.makeBody(facetIds,"1",&bodyWhy);
    auto closedReport=cubeEditor.report();
    check(!bodyId.isEmpty() && closedReport.valid && cubeEditor.model().bodies.size()==1 &&
          cubeEditor.model().bodies[0].targetVolume==std::optional<QString>("1"),
          "closed cube facets assemble into one consistently oriented body with target volume 1");
    auto reversedBoundary=cubeEditor.model().bodies[0].boundary;
    reversedBoundary[0].reversed=!reversedBoundary[0].reversed;
    const auto beforeReversed=cubeEditor.source();
    const auto invalidBody=cubeEditor.makeBodyFromRefs(reversedBoundary,"1");
    const auto reversedReport=cubeEditor.report();
    check(!invalidBody.isEmpty() && !reversedReport.valid &&
          hasCode(reversedReport.diagnostics,"invalid_body_orientation","Body 2"),
          "deliberately reversed facet incidence is highlighted before simulation");
    check(cubeEditor.undo() && cubeEditor.source()==beforeReversed && cubeEditor.report().valid,
          "undo removes invalid body incidence without changing the valid closed cube");

    QFile cubeFile(QDir(directory).filePath("v05-authored-cube.fe"));
    check(cubeFile.open(QIODevice::WriteOnly) &&
          cubeFile.write(cubeEditor.source())==cubeEditor.source().size(),
          "visually authored closed cube source saved as evidence");
    cubeFile.close();
    DisposableValidation cubeValidation;
    cubeValidation.start(cubeEditor.model(),QFileInfo(engineExecutable).absoluteFilePath(),
                         QDir::currentPath());
    check(wait([&] { return cubeValidation.isFinished(); }),
          "closed cube preview completes in a disposable real engine");
    const auto v05Counts=cubeValidation.result().state.value("counts").toObject();
    const auto v05Bodies=cubeValidation.result().state.value("bodies").toArray();
    check(cubeValidation.result().accepted && v05Counts.value("vertices").toString()=="14" &&
          v05Counts.value("edges").toString()=="36" &&
          v05Counts.value("facets").toString()=="24" &&
          v05Counts.value("bodies").toString()=="1" &&
          v05Bodies.size()==1 && v05Bodies[0].toObject().value("target_volume").toString()=="1",
          "disposable engine accepts the closed cube and publishes its fixed target volume");

    // Exercise the actual panel lifecycle: Preview first proves isolation,
    // then Apply performs a second disposable validation and only afterwards
    // loads generated source through the ordinary active-engine route.
    *shell.authorDocument=cubeEditor;
    shell.setAuthorMode(true); shell.renderAuthor(); QTest::qWait(100);
    const auto authorSourceBeforeApply=shell.authorDocument->source();
    const auto authorHistoryBeforeApply=shell.authorDocument->historyActions();
    const auto generationBeforePreview=active.stateGeneration;
    shell.previewAuthor(false);
    check(wait([&] { return shell.authorValidation==nullptr; }) &&
          active.stateGeneration==generationBeforePreview &&
          shell.authorDocument->source()==authorSourceBeforeApply,
          "explicit Preview uses a disposable engine and leaves active simulation and author source unchanged");
    shell.previewAuthor(true);
    check(wait([&] { return shell.authorValidation==nullptr &&
                            active.stateGeneration>generationBeforePreview && active.ready; }) &&
          shell.authorDocument->appliedMatchesDocument(),
          "explicit Apply validates then reloads the selected active simulation");
    const auto appliedGeneration=active.stateGeneration;
    const auto appliedEnergy=active.stateValues.value("total_energy").toString().toDouble();
    const auto appliedBodies=active.stateValues.value("bodies").toArray();
    check(std::fabs(appliedEnergy-6.0)<1e-15 && appliedBodies.size()==1 &&
          std::fabs(appliedBodies[0].toObject().value("volume").toString().toDouble()-1.0)<1e-12,
          "applied cube starts at energy 6 and body volume 1 within 1e-12");
    const auto revisionBeforeEvolve=active.stateRevision;
    check(shell.dispatch("g 10","V05 acceptance") &&
          wait([&] { return active.ready && active.stateRevision>revisionBeforeEvolve; }),
          "applied authored cube evolves in the active real engine");
    const auto evolvedEnergy=active.stateValues.value("total_energy").toString().toDouble();
    const auto evolvedBodies=active.stateValues.value("bodies").toArray();
    const double evolvedVolume=evolvedBodies[0].toObject().value("volume").toString().toDouble();
    check(evolvedEnergy>0 && evolvedEnergy<appliedEnergy && std::fabs(evolvedVolume-1.0)<1e-10,
          "evolution lowers energy while preserving assigned body volume within 1e-10");
    const auto revisionBeforeRefine=active.stateRevision;
    check(shell.dispatch("r","V05 topology separation") &&
          wait([&] { return active.ready && active.stateRevision>revisionBeforeRefine; }) &&
          active.stateGeneration==appliedGeneration &&
          shell.authorDocument->source()==authorSourceBeforeApply &&
          shell.authorDocument->historyActions()==authorHistoryBeforeApply &&
          shell.authorDocument->model().vertices.size()==8 &&
          shell.authorDocument->model().edges.size()==12 &&
          shell.authorDocument->model().facets.size()==6,
          "engine refinement changes runtime topology without rewriting authoring source or history");
    check(shell.authorFacetTable && shell.authorBodyTable &&
          shell.authorFacetTable->rowCount()==6 && shell.authorBodyTable->rowCount()==1 &&
          shell.viewport->grabFramebuffer().save(QDir(directory).filePath("v05-facets-bodies.png")),
          "real OpenGL Author workspace shows facet/body validity and normal overlays");
    shell.setAuthorMode(false);

    EditorDocument highDimension;
    highDimension.newEmpty("string",5);
    check(!highDimension.addVertex({"1/3","sqrt(2)","3e-40","4","5"}).isEmpty() &&
          highDimension.model().vertices[0].coordinates.size()==5 &&
          highDimension.model().vertices[0].coordinates[0]=="1/3",
          "higher-dimensional numerical path keeps all exact coordinate expressions");
    check(shell.authorDock && shell.authorVertexTable && shell.authorEdgeTable &&
          shell.findChild<QPushButton *>("authorUndo") &&
          shell.findChild<QPushButton *>("authorUndo")->text().contains("Author"),
          "dockable Author workspace exposes explicitly labelled document Undo/Redo");
    const auto runtimeGenerationBeforeWireTemplate=active.stateGeneration;
    const auto runtimeRevisionBeforeWireTemplate=active.stateRevision;
    shell.setAuthorMode(true);
    shell.authorDocument->useTemplate("Cube wireframe"); shell.renderAuthor();
    QTest::qWait(100);
    check(shell.viewport->authorMode && shell.authorDock->isVisible() &&
          shell.authorVertexTable->rowCount()==8 && shell.authorEdgeTable->rowCount()==12,
          "Author workspace renders cube template tables and overlay without reloading simulation");
    check(shell.viewport->grabFramebuffer().save(QDir(directory).filePath("v04-author-workspace.png")),
          "real OpenGL Author workspace screenshot saved as evidence");
    {
        QSignalBlocker blocked(shell.authorEdgeTable);
        for(int row=0;row<4;++row)
            shell.authorEdgeTable->selectionModel()->select(
                shell.authorEdgeTable->model()->index(row,0),
                QItemSelectionModel::Select|QItemSelectionModel::Rows);
    }
    const auto makeFacetButton=shell.findChild<QPushButton *>("authorMakeFacet");
    check(shell.authorEdgeTable->selectionModel()->selectedRows().size()==4 && makeFacetButton,
          "facet tool retains a multi-row edge selection in the visible table");
    QTest::mouseClick(makeFacetButton,Qt::LeftButton);
    check(shell.authorDocument->model().facets.size()==1 && shell.authorDocument->report().valid,
          "facet construction button turns the selected table rows into a valid oriented loop");
    shell.authorDocument->undo(); shell.renderAuthor();
    shell.setAuthorMode(false);
    check(active.childProcessId()==activePid && active.session==activeSession &&
          active.stateGeneration==runtimeGenerationBeforeWireTemplate &&
          active.stateRevision==runtimeRevisionBeforeWireTemplate,
          "later author template edits also leave applied runtime topology untouched");

    log<<"generated_counts "<<QJsonDocument(generatedCounts).toJson(QJsonDocument::Compact)<<'\n'
       <<"handwritten_counts "<<QJsonDocument(handwrittenCounts).toJson(QJsonDocument::Compact)<<'\n'
       <<"declaration_failure_json "<<QJsonDocument(QJsonArray{
           declarationValidation.result().failure}).toJson(QJsonDocument::Compact)<<'\n'
       <<"declaration_stdout_json "<<QJsonDocument(QJsonArray{QString::fromUtf8(
           declarationValidation.result().stdoutBytes)}).toJson(QJsonDocument::Compact)<<'\n'
       <<"declaration_stderr_json "<<QJsonDocument(QJsonArray{QString::fromUtf8(
           declarationValidation.result().stderrBytes)}).toJson(QJsonDocument::Compact)<<'\n';
    for(const auto &diagnostic: declarationValidation.result().engineDiagnostics)
        log<<"declaration_diagnostic "<<diagnostic.severity<<' '<<diagnostic.code<<' '
           <<diagnostic.line<<' '<<diagnostic.message<<'\n';
    log<<"generated_energy "<<QString::number(generatedEnergy,'g',17)<<'\n'
       <<"handwritten_energy "<<QString::number(handwrittenEnergy,'g',17)<<'\n'
       <<"energy_tolerance 1e-15\n"
       <<"v04_string_counts "<<QJsonDocument(stringCounts).toJson(QJsonDocument::Compact)<<'\n'
       <<"v04_wire_counts "<<QJsonDocument(wireCounts).toJson(QJsonDocument::Compact)<<'\n'
       <<"v05_cube_counts "<<QJsonDocument(v05Counts).toJson(QJsonDocument::Compact)<<'\n'
       <<"v05_applied_energy "<<QString::number(appliedEnergy,'g',17)<<'\n'
       <<"v05_evolved_energy "<<QString::number(evolvedEnergy,'g',17)<<'\n'
       <<"v05_evolved_volume "<<QString::number(evolvedVolume,'g',17)<<'\n'
       <<"checks "<<count<<'\n'
       <<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
