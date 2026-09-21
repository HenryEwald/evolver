#include "authoring/modeldocument.h"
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
#include <QTextStream>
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
            document.vertices[endpoint[n][1]-1].authorId,{}});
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

    auto badExpression=document;
    badExpression.parameters.append({fixtureId(90),"broken","(",false,{},{}});
    DisposableValidation invalidEngineValidation;
    invalidEngineValidation.start(badExpression,QFileInfo(engineExecutable).absoluteFilePath(),
                                  QDir::currentPath());
    check(wait([&] { return invalidEngineValidation.isFinished(); }),
          "engine-rejected source validation completes without touching the active engine");
    bool mappedEngineError=false;
    for(const auto &diagnostic: invalidEngineValidation.result().engineDiagnostics)
        mappedEngineError |= diagnostic.authorId==fixtureId(90) && !diagnostic.message.isEmpty();
    check(!invalidEngineValidation.result().accepted && mappedEngineError,
          "engine syntax diagnostic maps back to the generated declaration AuthorId");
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
    check(imported.rootFile().text==QString::fromUtf8(originalSource) &&
          imported.rootFile().encoding=="UTF-8" && imported.rootFile().newline=="\n",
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
    check(imported.opaqueRegions().size()==1 &&
          imported.opaqueRegions()[0].coverageId=="data.startup_program" &&
          imported.opaqueRegions()[0].label.contains("not visually editable"),
          "unsupported read program is labeled opaque and remains outside visual coverage");
    const auto includeId=imported.includes()[0].referencedFileId;
    const auto opaqueId=imported.opaqueRegions()[0].authorId;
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
          imported.opaqueRegions()[0].authorId==opaqueId,
          "source-file and opaque-region identities survive a preserving edit");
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
       <<"checks "<<count<<'\n'
       <<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
