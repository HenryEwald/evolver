#pragma once
#include "engine.h"
#include <QElapsedTimer>
#include <QtTest/QTest>

// Verification only, on the independent interpreter. READY travels on the
// protocol socket; stdout travels on a different pipe. A constant printf
// acknowledges that all startup text has reached that pipe before a verifier
// records its output offset. No model expression or numerical mutation.
inline bool verifyOutputBarrier(Engine &engine)
{
    if(!engine.ready || engine.busy() || !engine.inputContext().isEmpty())return false;
    const QByteArray marker="__viewport_verifier_stdout_barrier__\n";
    const auto start=engine.stdoutBytes.size();
    if(!engine.submit("printf \"__viewport_verifier_stdout_barrier__\\n\""))return false;
    QElapsedTimer timer;timer.start();
    auto complete=[&] {
        return engine.ready && !engine.busy() && QByteArray(engine.stdoutBytes.mid(start)).replace("\r\n","\n").contains(marker);
    };
    while(!complete() && !engine.failed && !engine.finished && timer.elapsed()<10000)QTest::qWait(10);
    return complete() && !engine.failed;
}
