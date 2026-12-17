#pragma once
#include "../shell.h"
#include "../commandhistory.h"
#include "seedsweeprunner.h"

namespace Fluid {
// Scoped to one runner. Only accepted submissions acquire a row.
struct SeedHistory {
    Shell &shell;
    QHash<QString,int> ids;
    explicit SeedHistory(Shell &owner,SeedSweepRunner *runner):shell(owner)
    {
        runner->historyCommand=[this,runner](const QString &command,const QString &origin) {
            const auto seed=runner->records().last();
            Shell::HistoryRecord r;
            r.id=r.group=shell.historyRecords.size();
            r.command=command;
            r.origin=origin;
            r.outcome="private child";
            r.disposable=true;
            r.kind=CommandHistory::Kind::Seed;
            r.runId=seed.runId;
            r.session=seed.session;
            r.generation=seed.generation;
            r.request=seed.requestId;
            ids.insert(r.runId,r.id);
            shell.historyRecords.append(r);
            shell.renderHistoryRow(r.id,true);
        };
    }
    void finish(SeedSweepRunner *runner)
    {
        for(const auto &seed:runner->records()) {
            const int id=ids.value(seed.runId,-1);
            if(id<0) continue;
            auto &r=shell.historyRecords[id];
            r.outcome=seed.outcome;
            r.boundary=seed.boundary;
            r.execution=seed.executionId;
            shell.renderHistoryRow(id,false);
        }
    }
};
}
