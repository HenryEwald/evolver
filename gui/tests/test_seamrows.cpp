#include "unit.h"
#include "fluid/sweepplot.h"
using namespace Fluid;
namespace {
const QString sweep="FLUID_SWEEP,0.8,0,push_1,1.17286,0,0.4,0,-0.1,-0.1,0,5.58,0,350";
const QString audit="FLUID_SEAM_AUDIT,W2,0,0,0,4.64,9.8,5e-10,350,1,1.2e-8,2,0,0,2,0.812876,0,4726,5.58051";
QString field(QString s,int i,const QString &v) { auto f=s.split(',');f[i]=v;return f.join(','); }
SeamRowContext context() {
    SeamRowContext c;c.runId="run-1";c.seed="W2";c.expectedEuler=2;c.meshTarget=4096;
    c.tankVolume=5.8643;c.postPushStarts={"push_1","push_2"};return c;
}
QString stream(const QString &body) { return "SWEEP_BEGIN_run-1\r\n"+body+"SWEEP_END_run-1\r\n"; }
}
UNIT_SUITE(fluidSeamRows)
{
    const auto text=stream(sweep+"\r\niteration 350\r\n"+audit+"\r\n");
    for(int boundary=0;boundary<=text.size();++boundary) {
        SeamRowCollector c(context());c.append(text.left(boundary));c.append(text.mid(boundary));c.finish();
        const auto rows=c.rows();
        u.check(rows.size()==1 && rows[0].state=="valid" && rows[0].audit && rows[0].postPush &&
            rows[0].runId=="run-1", "chunk boundary "+QString::number(boundary));
    }
    SeamRowCollector chars(context());for(auto c:text)chars.append(QString(c));chars.finish();
    u.check(chars.rows().size()==1&&chars.rows()[0].state=="valid","single-character CRLF chunks");
    SeamRowCollector pending(context());pending.append("SWEEP_BEGIN_run-1\n"+sweep+"\n");
    u.check(pending.rows()[0].state=="pending audit","row pending until its audit arrives");
    pending.append(audit.left(20));pending.finish();pending.append(audit+"\n");
    u.check(pending.rows()[0].state=="missing audit"&&!pending.rows()[0].audit,"cancellation closes partial audit and late output");
    const QVector<QPair<QString,QString>> failures{
        {field(audit,2,"1"),"constraint"},{field(audit,3,"1"),"constraint"},
        {field(audit,4,"1"),"mesh"},{field(audit,5,"11"),"mesh"},{field(audit,6,"101"),"mesh"},
        {field(audit,7,"1e-6"),"volume"},{field(audit,9,"0"),"not converged"},
        {field(audit,11,"0"),"topology"},{field(audit,12,"1"),"topology"},
        {field(audit,13,"1"),"wall contact"},{field(audit,16,"1"),"collapsed crossing"},
        {field(audit,17,"2999"),"mesh"},{field(audit,18,"1"),"area"},
        {field(audit,1,"W4"),"seed mismatch"},{"FLUID_SEAM_AUDIT,W2,0","malformed audit"}
    };
    for(const auto &f:failures) {
        SeamRowCollector c(context());c.append(stream(sweep+"\n"+f.first+"\n"));c.finish();
        u.check(c.rows().size()==1&&c.rows()[0].state==f.second,"failure reason "+f.second);
    }
    auto buoyant=context();buoyant.bond=.3;buoyant.acceleration={0,-1,0};
    SeamRowCollector b(buoyant);b.append(stream(field(sweep,2,"0.3")+"\n"+audit+"\n"));b.finish();
    u.check(b.rows()[0].state=="buoyancy","buoyancy failure");
    auto dense=context();dense.meshTarget=10000;SeamRowCollector mesh(dense);
    mesh.append(text);u.check(mesh.rows()[0].state=="mesh","relative mesh target floor");
    SeamRowCollector association(context());association.append(stream(audit+"\n"+sweep+"\n"+sweep+"\n"+audit+"\n"+audit+"\n"));
    u.check(association.rows().size()==2&&association.rows()[0].state=="missing audit"&&
        association.rows()[1].state=="valid"&&association.diagnostics().size()==2,"orphan duplicate and next-row association");
    SeamRowCollector mismatch(context());mismatch.append(stream(sweep+"\n"+field(audit,1,"W4")+"\n"+audit+"\n"));
    u.check(mismatch.rows()[0].state=="seed mismatch"&&!mismatch.rows()[0].audit,"never borrow a later seed audit");
    SeamRowCollector outside(context());outside.append(sweep+"\n"+audit+"\nSWEEP_BEGIN_other\n"+sweep+"\n");outside.finish();
    u.check(outside.rows().isEmpty(),"only matching run markers accepted");
    SeamRowCollector foreign(context());foreign.append("SWEEP_BEGIN_run-1\n"+sweep+"\nSWEEP_BEGIN_other\n"+audit+"\n");
    u.check(foreign.rows()[0].state=="missing audit","foreign run marker seals pending row");
    SeamRowCollector overlong(context());overlong.append("SWEEP_BEGIN_run-1\n"+sweep+"\n"+QString(65537,'x')+"\n"+audit+"\n");
    u.check(overlong.rows()[0].state=="missing audit"&&overlong.diagnostics().size()==2,"64KiB line bounded and audit rejected");
    for(int i:{2,3,4,8,9,11,12,13,14,16,17})for(const auto &v:QStringList{"1.5","2147483648","-2147483649","nan","inf","1e2",""})
        u.check(!parseSeamAudit(field(audit,i,v)),"strict integer "+QString::number(i)+"="+v);
    for(int i:{2,3,4,8,9,12,13,14,16,17})
        u.check(!parseSeamAudit(field(audit,i,"-1")),"nonnegative count "+QString::number(i));
    u.check(parseSeamAudit(field(audit,11,"-2")).has_value(),"signed Euler retained for validity check");
    u.check(!parseSeamAudit(field(audit,9,"2")),"converged only zero or one");
    for(int i:{5,6,7,10,15,18})for(const auto &v:QStringList{"nan","inf","1e999","bad","-1"})
        u.check(!parseSeamAudit(field(audit,i,v)),"finite nonnegative audit real "+QString::number(i));
    for(const auto &seed:QStringList{""," ","bad\"name","bad/name","bad\nname",QString(257,'x')})
        u.check(!parseSeamAudit(field(audit,1,seed)),"unsafe seed refused");
    u.check(!parseSeamAudit(audit+",0"),"extra audit field refused");
    SeamRowCollector baseline(context());baseline.append(stream(field(sweep,3,"not_push_1")+"\n"+audit+"\n"));
    u.check(!baseline.rows()[0].postPush,"post-push membership exact rather than guessed suffix");

    auto row=chars.rows()[0];row.start="a,\"b\n";row.seed="seed,\"name";row.state="state\nline";row.runId="run,\"id";
    row.energy=1.2345678901234567;
    const auto csv=sweepCsv({row});
    u.check(csv.startsWith("value [swept units],Bond [1],start,gas volume [model length^3]"),"legacy CSV header prefix");
    u.check(csv.contains("\"a,\"\"b\n\"")&&csv.contains("\"seed,\"\"name\"")&&csv.contains("\"state\nline\"")&&csv.contains("\"run,\"\"id\""),"all text CSV escaped");
    u.check(csv.contains("1.2345678901234567")&&csv.contains("Euler [count]"),"17 digit CSV and audit units");
    row.audit.reset();const auto missingCsv=sweepCsv({row});
    u.check(missingCsv.endsWith(QByteArray(18,',')+'\n'),"missing audit columns empty");

    row=chars.rows()[0];row.liquidCentroid.z=1;
    auto high=row;high.liquidCentroid.z=3; // repeated start must retain extrema
    auto invalid=row;invalid.liquidCentroid.z=99;invalid.state="mesh";
    auto base=row;base.postPush=false;base.liquidCentroid.z=-99;
    auto other=row;other.bond=.3;other.liquidCentroid.z=10;
    auto gap=row;gap.value=.7;gap.state="missing audit";gap.audit.reset();
    auto last=row;last.value=.6;last.liquidCentroid.z=2;
    const auto model=sweepPlotModel({row,high,invalid,base,other,gap,last},2);
    u.check(model.bands.size()==3&&model.series.size()==3,"valid samples only, gap splits series and Bond stays separate");
    bool extrema=false,point=false,broken=false,isolated=false;
    for(const auto &band:model.bands) {
        if(band.bond==0&&band.value==.8)extrema=band.low==1&&band.high==3;
        if(band.bond==.3)isolated=band.low==10&&band.high==10;
        if(band.bond==0&&band.value==.6)point=band.low==2&&band.high==2;
    }
    if(model.bands.size()==3)broken=model.bands[0].segment!=model.bands[1].segment;
    u.check(extrema,"repeated start extrema retained, baseline and invalid extremes excluded");
    u.check(point&&isolated,"single-member points and no cross-Bond ranges");
    u.check(broken,"band segment breaks at missing fill");
    u.check(sweepPlotModel({invalid,base,gap},2).bands.isEmpty(),"no valid post-push rows means unresolved");
    const auto legacy=parseSweep(sweep);u.check(legacy.size()==1&&!legacy[0].seam,"legacy parser remains fourteen fields");
    u.check(sweepPlotModel({legacy[0],legacy[0]},2).bands.isEmpty(),"legacy repeated single start has no range");
    SeamRowCollector end(context());end.append(stream(sweep+"\n"));
    u.check(end.rows()[0].state=="missing audit","end marker closes missing audit");
    SeamRowCollector malformed(context());malformed.append(stream(field(sweep,12,"1.5")+"\n"+audit+"\n"));
    u.check(malformed.rows().isEmpty()&&malformed.diagnostics().size()==2,"malformed row cannot receive orphan audit");
    for(const auto &v:QStringList{"0","-1","6"}) {
        SeamRowCollector volume(context());volume.append(stream(field(sweep,4,v)+"\n"+audit+"\n"));
        u.check(volume.rows()[0].state!="valid","nonphysical gas volume excluded "+v);
    }
}
