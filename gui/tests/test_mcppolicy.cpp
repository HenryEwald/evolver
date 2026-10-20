#include "unit.h"
#include "mcp/policy.h"
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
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
    u.check(b.engines>=1 && b.engines<=4 && b.jobHours==6 && b.diskGb==2 && b.sweepPoints==200,"bounded default budget");
    u.check(p.requiresConfirmation("overwrite") && p.requiresConfirmation("attach") && p.requiresConfirmation("over_budget") && !p.requiresConfirmation("read"),"confirmation kinds");
    u.check(!p.canRead(QString(),&why),"empty path denied");
    QFile f(dir.filePath("root/file")); f.open(QIODevice::WriteOnly); f.close();
    u.check(!p.canWrite(dir.filePath("root/file/child"),&why),"existing file cannot be directory ancestor");
}
