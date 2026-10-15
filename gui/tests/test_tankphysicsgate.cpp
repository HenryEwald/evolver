#include "unit.h"
#include "tankphysicsgate.h"
#include "tankphysicscli.h"
#include <QTemporaryDir>
using namespace TankPhysicsGate;
namespace {
QString row(double fill,double bond=0)
{
    return QString("PT11_ROW,%1,%2,5.38,5.30,%3,0,0.2,0.1,0,-0.05,-0.025,0.1,0,0,150,1,1538,4608,3072,0.04,0\n")
        .arg(fill,0,'g',17).arg(bond,0,'g',17).arg((1-fill)*TankVolume,0,'g',17);
}
bool write(const QString &path,const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size();
}
}
UNIT_SUITE(fluidTankPhysicsGate)
{
    const QVector<double> fills{.8,.5,.3};
    const auto completeRows=parse(row(.8,.3)+row(.5,.3)+row(.3,.3));
    u.check(complete(completeRows,fills,.3),"correct identities and independently expected volumes accepted");
    u.check(converged(completeRows.observations),"every available row must converge");
    auto residual=completeRows.observations[0];
    u.check(validResiduals(residual),"independent final residuals accepted");
    residual.crossings=1;
    u.check(!validResiduals(residual),"converged replay with matching energy cannot hide a deep crossing");
    residual.crossings=0;
    residual.deepest=.021;
    u.check(!validResiduals(residual),"claimed zero crossing count cannot hide excessive independent depth");
    residual.deepest=.019;
    u.check(validResiduals(residual),"shallow rounded-rim crossing remains permitted by PT-6");
    residual.deepest=-.001;
    u.check(!validResiduals(residual),"negative reported deepest crossing refused");
    residual=completeRows.observations[0];
    residual.containment=-1.1e-9;
    u.check(!validResiduals(residual),"final containment bound remains fixed");
    residual=completeRows.observations[0];
    residual.obstacle=-1.1e-8;
    u.check(!validResiduals(residual),"final obstacle clearance bound remains fixed");
    residual=completeRows.observations[0];
    residual.volumeResidual=1.1e-7;
    u.check(!validResiduals(residual),"final volume residual bound remains fixed");
    const auto partial=parse(row(.8,.3)+row(.5,.3));
    u.check(!complete(partial,fills,.3),"partial reference is a failed run");
    u.check(find(partial.observations,.8,.3)&&find(partial.observations,.5,.3),"partial reference retains both usable comparisons");
    u.check(!find(partial.observations,.3,.3),"missing final fill has no fabricated observation");
    u.check(!complete(parse(row(.5,.3)+row(.8,.3)+row(.3,.3)),fills,.3),"out-of-order fill identities refused");
    u.check(!complete(completeRows,fills,0),"wrong Bond number refused");
    u.check(!complete(parse(row(.8,.3)+row(.8,.3)+row(.3,.3)),fills,.3),"duplicate fill cannot replace missing fill");
    u.check(!find(parse(row(.8,.3)+row(.8,.3)).observations,.8,.3),"duplicate identity cannot be used for a partial comparison");
    const auto cleaned=cleanTranscript("Enter command: more> "+row(.8)+"printf \"PT11_ROW,%g\";\n");
    u.check(complete(parse(cleaned),{.8},0),"prompts stripped while echoed printf is ignored");
    const auto missingField=parse(row(.8)+"PT11_ROW,0.5,0\n");
    u.check(missingField.malformedRows==1&&!complete(missingField,{.8},0),"malformed extra row cannot hide beside expected valid row");
    auto bad=row(.8);
    bad.replace(",5.38,",",nan,");
    u.check(parse(bad).malformedRows==1,"nonfinite area refused");
    bad=row(.8);
    bad.replace(",150,1,",",150.5,1,");
    u.check(parse(bad).malformedRows==1,"fractional iteration count refused");
    auto invalid=completeRows;
    invalid.observations[1].volume=invalid.observations[0].volume;
    u.check(!complete(invalid,fills,.3),"claimed zero target residual cannot hide wrong physical volume");
    invalid=completeRows;
    invalid.observations[1].area=0;
    u.check(!complete(invalid,fills,.3),"zero area refused");
    invalid=completeRows;
    invalid.observations[1].volume=-1;
    u.check(!complete(invalid,fills,.3),"negative gas volume refused");
    invalid=completeRows;
    invalid.observations[1].converged=0;
    u.check(!converged(invalid.observations),"one unconverged row fails even when peers converge");
    invalid.observations[1].converged=2;
    u.check(!complete(invalid,fills,.3),"convergence flag must be zero or one");
    u.check(!converged({}),"empty evidence cannot converge");
    invalid=completeRows;
    invalid.observations[1].facets=40001;
    u.check(!complete(invalid,fills,.3),"hard facet budget enforced before comparison");

    const QString topology="PT11_TOPOLOGY,0.8,0.3,0\nPT11_TOPOLOGY,0.5,0.3,0\nPT11_TOPOLOGY,0.3,0.3,0\n";
    u.check(validTopology(parse(topology),fills,.3),"all final facet areas strictly positive at every expected identity");
    u.check(!validTopology(completeRows,fills,.3),"fresh topology audit cannot be omitted even beside converged numerical rows");
    u.check(!validTopology(parse(topology.left(topology.lastIndexOf("PT11_TOPOLOGY"))),fills,.3),"partial topology audit refused");
    u.check(!validTopology(parse(topology),fills,0),"wrong topology Bond identity refused");
    auto badTopology=topology;
    badTopology.replace("PT11_TOPOLOGY,0.5,0.3,0","PT11_TOPOLOGY,0.5,0.3,1");
    u.check(!validTopology(parse(badTopology),fills,.3),"one final zero-area facet invalidates claimed convergence");
    badTopology=topology;
    badTopology.replace("PT11_TOPOLOGY,0.5,0.3,0","PT11_TOPOLOGY,0.5,0.3,0.5");
    u.check(parse(badTopology).malformedTopology==1&&!validTopology(parse(badTopology),fills,.3),"fractional topology count refused");
    badTopology=topology;
    badTopology.replace("PT11_TOPOLOGY,0.5,0.3,0","PT11_TOPOLOGY,nan,0.3,0");
    u.check(parse(badTopology).malformedTopology==1&&!validTopology(parse(badTopology),fills,.3),"nonfinite topology identity refused");
    badTopology=topology;
    badTopology.replace("PT11_TOPOLOGY,0.5,0.3,0","PT11_TOPOLOGY,0.5,0.3,-1");
    u.check(parse(badTopology).malformedTopology==1&&!validTopology(parse(badTopology),fills,.3),"negative topology count refused");
    badTopology=topology;
    badTopology.replace("PT11_TOPOLOGY,0.5,0.3,0","PT11_TOPOLOGY,0.8,0.3,0");
    u.check(!validTopology(parse(badTopology),fills,.3),"duplicate topology identity cannot replace missing fill");
    u.check(!validTopology(parse(topology+"PT11_TOPOLOGY,bad\n"),fills,.3),"malformed extra topology audit cannot hide beside valid audits");
    u.check(validTopology(parse(cleanTranscript("Enter command: PT11_TOPOLOGY,0.8,0,0\n")),{.8},0),"prompt-prefixed audit parsed independently of echoed printf");

    QTemporaryDir directory;
    u.check(directory.isValid(),"isolated receipt fixture directory available");
    if(!directory.isValid())
        return;
    const TankPhysicsCli::Fixture fixture{"// evolver-fluid-design original\nparameter BO=0\n","g 10\n"};
    const QByteArray log="PT11_ROW evidence\n";
    u.check(TankPhysicsCli::exportFixture(directory.path(),"case",fixture),"receipt fixture exports");
    u.check(write(directory.filePath("case.log"),log),"receipt transcript writes");
    QJsonObject receipt{{"format","PT11-CLI-run-v1"},{"normal_exit",true},{"exit_code",0},
        {"model_sha256",TankPhysicsCli::sha256(fixture.model)},
        {"commands_sha256",TankPhysicsCli::sha256(TankPhysicsCli::script(fixture.commands))},
        {"log_sha256",TankPhysicsCli::sha256(log)}};
    auto reuse=[&](const TankPhysicsCli::Fixture &expected) {
        if(!write(directory.filePath("case.run.json"),QJsonDocument(receipt).toJson()))
            return TankPhysicsCli::Evidence{};
        return TankPhysicsCli::reuse(directory.path(),"case",expected);
    };
    auto evidence=reuse(fixture);
    u.check(evidence.valid&&evidence.normalExit&&evidence.exitCode==0&&evidence.log==log,"exact receipt validates executed artifacts");
    receipt["normal_exit"]=false;
    receipt["exit_code"]=-1;
    evidence=reuse(fixture);
    u.check(evidence.valid&&!evidence.normalExit&&evidence.exitCode==-1&&evidence.log==log,"timeout receipt preserves partial log without claiming normal exit");
    receipt["normal_exit"]=true;
    receipt["exit_code"]=.5;
    u.check(!reuse(fixture).valid,"fractional receipt exit refused");
    receipt["exit_code"]=1e20;
    u.check(!reuse(fixture).valid,"out-of-range receipt exit refused");
    receipt["exit_code"]=0;
    receipt["normal_exit"]="true";
    u.check(!reuse(fixture).valid,"non-boolean receipt exit status refused");
    receipt["normal_exit"]=true;
    auto changed=fixture;
    changed.commands="g 20\n";
    u.check(!reuse(changed).valid,"current command drift refused despite intact executed hashes");
    changed=fixture;
    changed.model.replace("BO=0","BO=1");
    u.check(!reuse(changed).valid,"current model physics drift refused");
    changed=fixture;
    changed.model.replace("original","new-id");
    u.check(reuse(changed).valid,"generated first-line provenance change preserves physics receipt");
    u.check(write(directory.filePath("case.log"),log+"changed\n"),"tampered transcript writes");
    u.check(!reuse(fixture).valid,"tampered transcript hash refused");
}
