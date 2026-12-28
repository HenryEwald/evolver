#include "../engine.h"
#include "unit.h"
#include "junction.h"
#include "mcp/policy.h"
#include "mcp/sweepplan.h"
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QStringList>
UNIT_SUITE(mcpPolicy)
{
    QTemporaryDir tmp; u.check(tmp.isValid(),"temporary root");
    QDir dir(tmp.path()); dir.mkdir("root"); dir.mkdir("root-other"); dir.mkdir("readonly");
    Mcp::Policy p; p.addRoot(dir.filePath("root"),true); p.addRoot(dir.filePath("readonly"),false); QString why;
    u.check(p.canWrite(dir.filePath("root/new/child.txt"),&why),"nearest existing ancestor permits new file");
    u.check(!p.canRead(dir.filePath("root/../outside.txt"),&why),"parent escape denied");
    u.check(!p.canWrite(dir.filePath("root-other/file"),&why),"prefix collision denied");
    u.check(p.canRead(dir.filePath("readonly/file"),&why) && !p.canWrite(dir.filePath("readonly/file"),&why),"read-only root");
#ifdef Q_OS_WIN
    u.check(p.canWrite(dir.filePath("ROOT/New.txt"),&why),"Windows case-insensitive roots");
#else
    u.check(!p.canWrite(dir.filePath("ROOT/New.txt"),&why),"case-sensitive roots");
#endif
    u.check(p.resolve("../file",dir.filePath("root"))==dir.filePath("file"),"relative resolution cleaned");
    const auto b=Mcp::defaultBudget();
    u.check(b.engines>=1 && b.engines<=13 && b.jobHours==6 && b.diskGb==2 && b.sweepPoints==200,"bounded default budget");
    u.check(Mcp::defaultEngines(1)==1 && Mcp::defaultEngines(4)==3 && Mcp::defaultEngines(8)==5 && Mcp::defaultEngines(20)==13 && Mcp::defaultEngines(64)==13,"default engines follow the core count");
    Mcp::Budget options=b;
    for(const auto &name:QStringList{"engines","job-hours","disk-gb","sweep-points"}) {
        const bool integer=name=="engines" || name=="sweep-points";
        const QString upper=name=="engines"?"64":name=="job-hours"?"10000":name=="disk-gb"?"1000":"100000";
        u.check(Mcp::applyBudgetOption(options,name,integer?"1":"0.001",&why) && why.isEmpty(),"budget lower boundary "+name);
        u.check(Mcp::applyBudgetOption(options,name,upper,&why) && why.isEmpty(),"budget upper boundary "+name);
        const auto accepted=options;
        QStringList invalid{"0","-1","NaN","inf","-inf","", "invalid", "999999999999999999999999"};
        invalid.append(QString::number(upper.toInt()+1));
        if(integer) invalid.append({"1.5","1.0","1e1"});
        for(const auto &value:invalid) {
            u.check(!Mcp::applyBudgetOption(options,name,value,&why) && why=="Invalid --"+name,"invalid budget "+name+" "+value);
            u.check(options.engines==accepted.engines && options.jobHours==accepted.jobHours && options.diskGb==accepted.diskGb && options.sweepPoints==accepted.sweepPoints,"invalid budget preserves values");
        }
    }
    u.check(options.engines==64 && options.jobHours==10000 && options.diskGb==1000 && options.sweepPoints==100000,"budget options set intended fields");
    u.check(!Mcp::applyBudgetOption(options,"unknown","1",&why) && why=="Invalid --unknown","unknown budget option refused");
    u.check(engineThreadOption(0)=="-p1" && engineThreadOption(1)=="-p1" &&
            engineThreadOption(100000)=="-p"+QString::number(std::max(1,QThread::idealThreadCount())),"engine threads within the processors");
    u.check(Mcp::sweepThreads(20,13)==1 && Mcp::sweepThreads(20,4)==5 && Mcp::sweepThreads(20,1)==8 &&
            Mcp::sweepThreads(4,0)==4,"a sweep puts cases on processors first, then threads");
    u.check(p.requiresConfirmation("overwrite") && p.requiresConfirmation("attach") && p.requiresConfirmation("over_budget") && !p.requiresConfirmation("read"),"confirmation kinds");
    u.check(!p.canRead(QString(),&why),"empty path denied");
    QFile f(dir.filePath("root/file")); f.open(QIODevice::WriteOnly); f.close();
    u.check(!p.canWrite(dir.filePath("root/file/child"),&why),"existing file cannot be directory ancestor");
#ifdef Q_OS_WIN
    // FIX-194: a directory junction is judged by where it leads.
    auto touch=[&](const QString &name) { QFile file(dir.filePath(name)); u.check(file.open(QIODevice::WriteOnly),"fixture "+name); };
    for(const auto &name:{"outside/deep","root/real","gone"}) dir.mkpath(name);
    for(const auto &name:{"outside/deep/file","root/real/file","readonly/file"}) touch(name);
    const TestJunction out(dir.filePath("root/out"),dir.filePath("outside")),in(dir.filePath("root/in"),dir.filePath("root/real")),
        locked(dir.filePath("root/locked"),dir.filePath("readonly")),chain(dir.filePath("root/chain"),dir.filePath("root/out/deep")),
        broken(dir.filePath("root/broken"),dir.filePath("gone")),alias(dir.filePath("alias"),dir.filePath("root"));
    u.check(QDir().rmdir(dir.filePath("gone")) && out.made() && in.made() && locked.made() && chain.made() && broken.made() && alias.made(),"disposable junctions");
    for(const auto &name:{"root/out","root/out/deep/file","root/out/new/file","root/chain/file","root/OUT/deep/file"})
        u.check(!p.canRead(dir.filePath(name),&why) && why=="Path is outside allowed roots" && !p.canWrite(dir.filePath(name),&why) && why=="Path is outside writable roots",QString("junction leaving the root refused: ")+name);
    u.check(!p.canRead(dir.filePath("root/broken/file"),&why) && !p.canWrite(dir.filePath("root/broken/file"),&why),"junction without a target refused");
    u.check(p.canRead(dir.filePath("root/in/file"),&why) && p.canWrite(dir.filePath("root/in/new"),&why),"junction inside the root allowed");
    u.check(p.canRead(dir.filePath("root/locked/file"),&why) && !p.canWrite(dir.filePath("root/locked/file"),&why),"junction to a read-only root stays read-only");
    Mcp::Policy behind; behind.addRoot(dir.filePath("alias"),true);
    for(const auto &name:{"alias","alias/file","alias/new/file","root/file","alias/in/file"})
        u.check(behind.canWrite(dir.filePath(name),&why),QString("project behind a junction allowed: ")+name);
    u.check(!behind.canRead(dir.filePath("alias/out/deep/file"),&why) && !behind.canRead(dir.filePath("readonly/file"),&why),"project behind a junction stays confined");
    const QString deep=QString(120,'a')+"/"+QString(120,'b')+"/"+QString(60,'c');
    u.check(dir.mkpath("root/"+deep) && p.canWrite(dir.filePath("root/"+deep+"/new"),&why),"existing folder beyond 260 characters allowed");
#endif
}
