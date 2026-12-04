// Scratch driver for the mesh audit, not part of the GUI build.
//
// Regenerates a Design template with patched mesh/study settings through the
// real generator (Fluid::generate + writeDesignFile), so a design-setting
// change can be measured without the GUI.
//
// Use: copy to gui/tests/test_zz_regen.cpp in a scratch checkout, append
//   target_sources(evolver-gui-unit PRIVATE tests/test_zz_regen.cpp)
// to gui/CMakeLists.txt, build evolver-gui-unit, then run
//   REGEN_IN=gui/fluid/templates/01-sessile-drop.fe REGEN_OUT=/tmp/q0.fe \
//   REGEN_PATCH='{"mesh":{"order":"quadratic"},"study":{"refinements":0,"convergence_iterations":1}}' \
//   QT_QPA_PLATFORM=offscreen build-gui/gui/bin/evolver-gui-unit regen
// The offscreen platform is fine here: this is pure generator logic, not a
// graphics check. Patch keys are the design JSON's ("target_length",
// "order", "refinements", "iterations", "tolerance", "convergence_iterations").
//
// Linux build with Qt 6.4 (the pinned kit is Qt 6.8.3) needed five local
// edits in the scratch tree, none of them committed:
//   gui/CMakeLists.txt             find_package(Qt6 6.4 REQUIRED ...)
//   gui/theme.cpp                  Theme::current() returns Scheme::Light
//                                  (no QStyleHints::colorScheme in 6.4)
//   gui/authoring/sourceimport.cpp QByteArrayView::mid -> sliced, and
//                                  .toByteArray().trimmed()
//   gui/fluid/profiles.cpp         build the message in a local QString
//                                  before remove()
//   gui/mcp/tools_export.cpp       compare engineBuild() with .toString()
#include "unit.h"
#include "fluid/datafiledoc.h"
#include "fluid/fluiddesign.h"
#include "fluid/generator.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
using namespace Fluid;
UNIT_SUITE(regen)
{
    const QString in = qEnvironmentVariable("REGEN_IN"), out = qEnvironmentVariable("REGEN_OUT");
    if (in.isEmpty()) { u.check(true, "no REGEN_IN"); return; }
    QFile f(in); f.open(QIODevice::ReadOnly);
    const DesignFile df = readDesignFile(f.readAll());
    u.check(df.design.has_value(), "design parsed " + df.problems.join("; "));
    if (!df.design) return;
    QJsonObject j = df.design->toJson();
    const QJsonObject patch = QJsonDocument::fromJson(qEnvironmentVariable("REGEN_PATCH").toUtf8()).object();
    for (auto it = patch.begin(); it != patch.end(); ++it) {
        if (it->isObject()) { QJsonObject o = j[it.key()].toObject(); const QJsonObject p = it->toObject(); for (auto k = p.begin(); k != p.end(); ++k) o[k.key()] = *k; j[it.key()] = o; }
        else j[it.key()] = *it;
    }
    QString err;
    auto d = FluidDesign::fromJson(j, &err);
    u.check(d.has_value(), "patched design parsed " + err);
    if (!d) return;
    const auto g = generate(*d);
    u.check(g.errors.isEmpty(), "generated: " + g.errors.join("; "));
    QStringList problems;
    const QByteArray text = writeDesignFile(df.userText, emitDatafile(g), &*d, &problems);
    QFile o(out); o.open(QIODevice::WriteOnly); o.write(text);
    u.check(!text.isEmpty(), "wrote " + out + " " + problems.join("; "));
}
