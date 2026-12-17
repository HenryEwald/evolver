#pragma once
#include "commandhistory.h"
#include <QList>

namespace Verify {
// D-269 keeps private state dumps in the journal. Count every other submission,
// including display setup, camera commands and user-entered dumps.
inline QList<CommandHistory::Record> commandsSince(const QList<CommandHistory::Record> &records,int start)
{
    QList<CommandHistory::Record> result;
    for(auto i=start;i<records.size();++i) {
        const auto &row=records.at(i);
        if(row.kind!=CommandHistory::Kind::SavedState || !row.hidden) result.append(row);
    }
    return result;
}
}
