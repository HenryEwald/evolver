// Ties the loading screen to the real start-up (D-309): each caption names
// work that has begun, and the splash leaves when the window can be used.
#include "bootsplash.h"
#include "../engine.h"
#include "../shell.h"
#include <QApplication>
#include <QElapsedTimer>
#include <QPlainTextEdit>
#include <QTimer>

void Boot::followStartup(Splash &splash, Shell &shell)
{
    constexpr int LongestWaitMs = 8000;   // a slow model or engine shows its state in the window instead
    auto *timer = new QTimer(&shell);
    timer->setInterval(25);
    auto waited = std::make_shared<QElapsedTimer>();
    waited->start();
    QObject::connect(timer, &QTimer::timeout, &shell, [&splash, &shell, timer, waited, prepared = 0]() mutable {
        if (splash.over() || splash.leaving()) { timer->deleteLater(); timer->stop(); return; }
        // A question from the program is more urgent than the picture.
        if (QApplication::activeModalWidget()) { splash.skip(); return; }
        const Engine *engine = shell.engine;
        const bool failed = engine && (engine->failed || engine->finished);
        const bool settled = failed || (engine && engine->haveState && !engine->busy());
        if (engine && shell.transcript->document()->characterCount() > 1) splash.reach(prepared ? LoadingWorkspace : WorkerThreads);
        // One workspace per turn, so the engine's output is read in between.
        // The user then opens Design and the Editor without the first-use pause.
        if (prepared < 2) {
            if (prepared == 0) shell.buildDesignWorkspace();
            else shell.buildEditorWorkspace();
            ++prepared;
            return;
        }
        if (settled) splash.reach(LoadingWorkspace);
        if (settled || waited->elapsed() > LongestWaitMs) splash.setLoaded(failed ? EngineFailed : settled ? EngineReady : EngineSlow);
    });
    timer->start();
}
