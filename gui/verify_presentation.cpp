#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include "theme.h"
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
#include <QRegularExpression>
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
    const QRect window = shell.frameGeometry();
    log << "NOTE window geometry " << window.x() << ',' << window.y() << ','
        << window.width() << ',' << window.height() << '\n';
    check(window.right() < 0 && window.bottom() < 0, "verification window stays offdesktop");
    const QString gpu = shell.viewport->renderer.toLower();
    check(shell.viewport->isValid() && shell.viewport->failure.isEmpty() && !gpu.isEmpty() &&
          !gpu.contains("software") && !gpu.contains("llvmpipe") && !gpu.contains("gdi generic"),
          "hardware OpenGL drawing");
    log << "NOTE GL renderer " << gpu << '\n';
    log << "NOTE granted samples " << shell.viewport->grantedSamples << '\n';
    check(shell.viewport->grantedSamples >= 0, "granted sample count recorded");
    check(shell.viewport->grantedSamples > 0 || shell.findChild<QLabel *>("displayAntialiasNotice") != nullptr,
          "no multisampling is announced in the Display panel");
    if (shell.viewport->grantedSamples == 0) {
        const auto *notice = shell.findChild<QLabel *>("displayAntialiasNotice");
        check(notice && !notice->isHidden() && notice->text().contains("Antialiasing unavailable"),
              "antialias fallback notice is enabled");
    }
    // Fixed physical baseline fixture: desktop DPI and dock widths may change.
    QFile baselineSize("planning/viewport/validation/VP1-baseline/probes.json");
    const QSize oldMinimum=shell.viewport->minimumSize(),oldMaximum=shell.viewport->maximumSize(),oldShell=shell.size();
    if(baselineSize.open(QIODevice::ReadOnly)) {
        const auto target=QJsonDocument::fromJson(baselineSize.readAll()).object();
        shell.viewport->setFixedSize(qRound(target["width"].toInt()/shell.viewport->devicePixelRatioF()),
                                     qRound(target["height"].toInt()/shell.viewport->devicePixelRatioF()));
        QTest::qWait(100);
    }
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
    shell.viewport->setMinimumSize(oldMinimum);shell.viewport->setMaximumSize(oldMaximum);shell.resize(oldShell);QTest::qWait(100);

    // Check every registered bitmap source, not just the four illustrative names.
    QStringList iconNames;
    for (const auto &folder : {":/icons/lucide", ":/icons/evolver"})
        for (const auto &file : QDir(folder).entryList({"*.svg"}, QDir::Files))
            iconNames.append(QFileInfo(file).completeBaseName());
    // The resource registry globs gui/resources/icons/*/*.svg at build time,
    // so every source SVG must be registered under the same folder and name.
    QStringList sourceIcons;
    for (const QString folder : {"lucide", "evolver"}) {
        const QDir sourceFolder("gui/resources/icons/" + folder);
        for (const auto &file : sourceFolder.entryList({"*.svg"}, QDir::Files))
            sourceIcons.append(QFileInfo(file).completeBaseName());
    }
    log << "registered icons " << iconNames.size() << " source icons " << sourceIcons.size() << '\n';
    check(iconNames.size() >= 53 && iconNames == sourceIcons, QString("all %1 icons in gui/resources/icons registered, including the 53 viewport icons").arg(sourceIcons.size()));
    const QPalette oldPalette = qApp->palette();
    const QString oldSheet = qApp->styleSheet();
    for (auto scheme : {Theme::Scheme::Dark, Theme::Scheme::Light}) {
        Theme::setOverride(scheme);
        Theme::apply(*qApp);
        const QString label = scheme == Theme::Scheme::Dark ? "dark" : "light";
        const auto &tokens = Theme::tokens(scheme);
        check(Theme::current() == scheme && qApp->palette().color(QPalette::Window) == tokens.window &&
              qApp->palette().color(QPalette::Text) == tokens.text, label + " theme applies");
        for (const QString &name : iconNames)
            for (qreal dpr : {1.0, 1.5, 2.0}) {
                const QImage image = Theme::icon(name).pixmap(QSize(24, 24), dpr).toImage();
                bool drawn = false;
                for (int y = 0; y < image.height() && !drawn; ++y)
                    for (int x = 0; x < image.width() && !drawn; ++x) drawn = image.pixelColor(x, y).alpha() > 0;
                check(!image.isNull() && drawn, QString("%1 icon %2 renders at DPR %3").arg(label, name).arg(dpr));
            }
    }
    Theme::setOverride(std::nullopt);
    qApp->setPalette(oldPalette);
    qApp->setStyleSheet(oldSheet);
    // D-137's same cube r4 fixture and the same orbit loop as phase 22.
    auto run = [&](const QString &command) {
        return shell.dispatch(command, "Viewport verification") && wait([&] { return engine.ready; });
    };
    bool refined = true;
    for (int i = 0; i < 4; ++i) refined = run("'r'") && refined;
    check(refined && engine.stateValues.value("counts").toObject().value("facets").toString() == "6144",
          "orbit fixture has 6144 facets");
    const auto beforeGeometry = engine.geometrySnapshots;
    check(run("showq") && wait([&] { return engine.geometrySnapshots > beforeGeometry; }), "orbit fixture displayed");
    QTest::qWait(300);
    const int beforeFrames = shell.viewport->frames;
    QElapsedTimer orbit; orbit.start();
    while (orbit.elapsed() < 3000) { shell.viewport->orbit(4, 1); QTest::qWait(1); }
    const double fps = (shell.viewport->frames - beforeFrames) / (orbit.nsecsElapsed() / 1e9);
    QFile phase22("planning/gui/validation/22/usability/measurements.txt");
    double baselineFps = 0;
    if (phase22.open(QIODevice::ReadOnly)) {
        const auto match = QRegularExpression("typical_orbit_fps ([0-9.]+) frames/s").match(QString::fromUtf8(phase22.readAll()));
        baselineFps = match.captured(1).toDouble();
    }
    log << "NOTE typical_orbit_fps " << fps << " frames/s phase22 " << baselineFps
        << " minimum " << 0.9 * baselineFps << '\n';
    check(baselineFps > 0 && fps >= 0.9 * baselineFps, "orbit at least 90 percent of phase 22");
    return passed ? 0 : 1;
}
