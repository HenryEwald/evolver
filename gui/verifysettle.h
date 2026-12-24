#pragma once
#include "engine.h"
#include "modelhistory.h"
#include "shell.h"

#include <QElapsedTimer>
#include <QtTest/QTest>

namespace Verify {
// The engine is ready for a moment between a Solve and the state dump that
// History sends after it (D-269). A route that sampled that moment took the
// dump for a Solve that had not ended (FIX-143, FIX-145, FIX-146). Wait until
// History has nothing left to save and the engine stays idle for 150 ms.
// `engine` may also be a private engine, which has no History.
inline bool settled(const Shell &shell,const Engine &engine,int limit=30000)
{
    QElapsedTimer total,quiet;
    total.start();
    for(;;) {
        if(engine.failed || engine.finished) return false;
        const bool idle=engine.ready && !engine.busy() && engine.inputContext().isEmpty() &&
            !(&engine==shell.engine && shell.modelHistory && shell.modelHistory->settling());
        if(!idle) quiet.invalidate();
        else if(!quiet.isValid()) quiet.start();
        else if(quiet.elapsed()>=150) return true;
        if(total.elapsed()>=limit) return false;
        QTest::qWait(10);
    }
}
}
