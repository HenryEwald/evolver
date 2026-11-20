#include "unit.h"
#include "mcp/discovery.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryDir>
UNIT_SUITE(mcpDiscovery)
{
    using namespace Mcp; QTemporaryDir temp; QString why; QString published;
    const auto first=agentToken(),second=agentToken(); u.check(first!=second && QRegularExpression("^[0-9a-f]{64}$").match(first).hasMatch(),"independent32byte system-random tokens");
    u.check(agentProcessAlive(QCoreApplication::applicationPid()) && !agentProcessAlive(4294967294LL),"live current PID/dead synthetic PID");
    {
        DiscoveryFile file; u.check(file.publish("evolver-test-pipe","design document",&why,temp.path()),"publish private discovery file: "+why); published=file.record.path;
        u.check(privateDiscoveryFile(published),"actual native protected user-only ACL or POSIX permissions");
        const auto records=discoverAgents(temp.path()); u.check(records.size()==1 && records[0].pipe=="evolver-test-pipe" && records[0].document=="design document" && records[0].token==file.record.token,"discover full live record");
        AgentDiscovery stale{"dead-pipe",agentToken(),"1","old",{},4294967294LL,0};
        u.check(writeDiscovery(stale,&why,temp.path()) && QFile::exists(stale.path),"private stale fixture");
        u.check(discoverAgents(temp.path()).size()==1 && !QFile::exists(stale.path),"dead PID discovery deleted without deleting live record");
        AgentDiscovery overwrite=file.record; overwrite.token=agentToken(); u.check(!writeDiscovery(overwrite,&why,temp.path()),"discovery publication cannot replace another token");
        QFile read(published); read.open(QIODevice::ReadOnly); u.check(QJsonDocument::fromJson(read.readAll()).object()["token"]==file.record.token,"failed publication preserves original token");
    }
    u.check(!QFile::exists(published) && discoverAgents(temp.path()).isEmpty(),"owned publication removed on destruction");
    AgentDiscovery invalid{"pipe","bad","1","",{},1,0}; u.check(!writeDiscovery(invalid,&why,temp.path()),"malformed token refused before file creation");
    invalid.token=agentToken(); u.check(!writeDiscovery(invalid,&why,"relative-discovery-test"),"relative discovery directory cannot leak tokens into working tree");
}
