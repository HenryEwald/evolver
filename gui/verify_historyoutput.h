#pragma once

#include "actions.h"
#include "commandhistory.h"
#include "engine.h"
#include "shell.h"

// The independent CLI and the Help pane do not run Model History's private
// dumps. Account for each successful dump once, including its -e echo.
inline QByteArray withoutHistoryDumps(const Shell &shell,QByteArray bytes,qsizetype first=0)
{
    bytes.replace("\r\n","\n");
    auto lines=bytes.split('\n');
    for(auto i=first;i<shell.historyRecords.size();++i) {
        const auto &row=shell.historyRecords.at(i);
        if(row.session!=shell.engine->session || row.kind!=CommandHistory::Kind::SavedState ||
           row.outcome!="ok") continue;
        const auto path=row.command.section('"',1,1);
        if(path.isEmpty() || row.command!="dump "+Actions::quoteString(path)) continue;
        const auto at=lines.indexOf("Dumping to "+path.toUtf8()+".");
        if(at<0) continue;
        lines.removeAt(at);
        if(at>0 && lines.at(at-1)==row.command.toUtf8()) lines.removeAt(at-1);
    }
    return lines.join('\n');
}
