#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QWindow>
#include <QLabel>
#include <QtTest/QTest>

int verifyPresentation(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(directory + "/checks.txt");
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << '\n'; log.flush(); passed &= ok;
    };
    auto wait = [&](auto condition) {
        QElapsedTimer timer; timer.start();
        while (!condition() && !engine.failed && timer.elapsed() < 20000) QTest::qWait(20);
        return condition() && !engine.failed;
    };
    check(QGuiApplication::platformName() == "windows" && shell.windowHandle()->isExposed(),
          "real native Windows window exposed");
    const QString gpu = shell.viewport->renderer.toLower();
    check(shell.viewport->isValid() && shell.viewport->failure.isEmpty() && !gpu.isEmpty() &&
          !gpu.contains("software") && !gpu.contains("llvmpipe") && !gpu.contains("gdi generic"),
          "hardware OpenGL drawing");
    log << "NOTE GL renderer " << gpu << '\n';
    log << "NOTE granted samples " << shell.viewport->grantedSamples << '\n';
    check(shell.viewport->grantedSamples >= 0, "granted sample count recorded");
    check(shell.viewport->grantedSamples > 0 || shell.findChild<QLabel *>("displayAntialiasNotice") != nullptr,
          "no multisampling is announced in the Display panel");
    shell.viewport->setPresentation(ViewPresentation::legacy());
    check(shell.viewport->presentation == ViewPresentation::legacy(), "Legacy presentation pinned");
    // Wait for cube.fe's first snapshot, then put the camera in a fixed state:
    // identity, then fit (the engine's own resize rule), committed.
    check(wait([&] { return shell.viewport->hasSnapshot(); }), "cube snapshot arrives");
    if (!shell.viewport->hasSnapshot()) return 1;
    check(wait([&] { return engine.ready; }), "engine ready for camera commit");
    shell.viewport->camera.setIdentity(4);
    shell.viewport->fit();
    check(!shell.viewport->previewing, "fixed camera fit held by the engine");
    QTest::qWait(500);
    const QImage frame = shell.viewport->grabFramebuffer().convertToFormat(QImage::Format_RGB32);
    check(!frame.isNull() && frame.width() > 32 && frame.height() > 32, "framebuffer captured");
    if (frame.isNull() || frame.width() <= 32 || frame.height() <= 32) return 1;
    // A probe is "flat" when its 5x5 neighbourhood has one colour, so MSAA,
    // which only changes edge pixels, cannot move it.
    auto flat = [&](int x, int y) {
        const QRgb centre = frame.pixel(x, y);
        for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx)
            if (frame.pixel(x + dx, y + dy) != centre) return false;
        return true;
    };
    QJsonArray probes;
    for (int gy = 1; gy < 16; ++gy) for (int gx = 1; gx < 16; ++gx) {
        const int x = frame.width() * gx / 16, y = frame.height() * gy / 16;
        if (!flat(x, y)) continue;
        probes.append(QJsonObject{{"x", x}, {"y", y}, {"rgb", QColor(frame.pixel(x, y)).name()}});
    }
    const QString baselinePath = "planning/viewport/validation/VP1-baseline/probes.json";
    if (!QFile::exists(baselinePath)) {
        QDir().mkpath(QFileInfo(baselinePath).path());
        QFile out(baselinePath); out.open(QIODevice::WriteOnly);
        out.write(QJsonDocument(QJsonObject{{"width", frame.width()}, {"height", frame.height()},
                                            {"probes", probes}}).toJson());
        log << "NOTE baseline written to " << baselinePath << '\n';
        check(probes.size() >= 40, "baseline has at least 40 flat probes");
    } else {
        QFile in(baselinePath); in.open(QIODevice::ReadOnly);
        const auto base = QJsonDocument::fromJson(in.readAll()).object();
        check(base.value("width").toInt() == frame.width() && base.value("height").toInt() == frame.height(),
              "framebuffer size equals the baseline");
        int same = 0, total = 0;
        for (const auto &value : base.value("probes").toArray()) {
            const auto p = value.toObject(); ++total;
            if (QColor(frame.pixel(p.value("x").toInt(), p.value("y").toInt())).name() == p.value("rgb").toString()) ++same;
        }
        check(total > 0 && same == total, QString("Legacy probes equal the baseline (%1/%2)").arg(same).arg(total));
    }
    frame.save(directory + "/presentation.png");

    return passed ? 0 : 1;
}
