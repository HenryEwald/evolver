#pragma once

#include "actions.h"
#include "commandhistory.h"
#include "engine.h"
#include "shell.h"

// The independent CLI and the Help pane do not run Model History's private
// dumps. Account for each printed dump once, including its -e echo. A dump
// row may still be pending when a route captures its output (FIX-172): the
// "Dumping to" line arrives before the ready publication completes the row.
// keepEndings keeps CR LF line ends for byte comparisons with another engine.
inline QByteArray withoutHistoryDumps(const Shell &shell,QByteArray bytes,qsizetype first=0,bool keepEndings=false)
{
    if(!keepEndings) bytes.replace("\r\n","\n");
    const auto bare=[](QByteArray line) { if(line.endsWith('\r')) line.chop(1); return line; };
    auto lines=bytes.split('\n');
    for(auto i=first;i<shell.historyRecords.size();++i) {
        const auto &row=shell.historyRecords.at(i);
        if(row.session!=shell.engine->session || row.kind!=CommandHistory::Kind::SavedState ||
           row.outcome=="error" || row.outcome=="cancelled") continue;
        const auto path=row.command.section('"',1,1);
        if(path.isEmpty() || row.command!="dump "+Actions::quoteString(path)) continue;
        qsizetype at=-1;
        for(qsizetype k=0;k<lines.size() && at<0;++k) if(bare(lines.at(k))=="Dumping to "+path.toUtf8()+".") at=k;
        if(at<0) continue;
        lines.removeAt(at);
        if(at>0 && bare(lines.at(at-1))==row.command.toUtf8()) lines.removeAt(at-1);
    }
    return lines.join('\n');
}
