#include "unit.h"
#include "fluid/generator.h"
#include "fluid/newtonsolve.h"
#include "fluid/templates.h"
#include "mcp/designops.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QFileInfo>
#include <QRegularExpression>
using namespace Fluid;
namespace {
std::optional<FluidDesign> newtonTemplate(const QString &name)
{
    QString why;
    auto d = loadTemplate(":/fluid/templates/" + name + ".fe", &why);
    if (d) d->study.solver = "newton";
    return d;
}
QString solveText(const FluidDesign &d, QStringList *errors = nullptr)
{
    const auto g = generate(d);
    if (errors) *errors = g.errors;
    const auto text = QString::fromUtf8(emitDatafile(g));
    const auto start = text.indexOf("fluid_solve :=");
    return start < 0 ? QString() : text.mid(start, text.indexOf("\n}", start) - start);
}
}
// Both schedules of every template, for scripts/perf/newton-designs.py.
UNIT_SUITE(newtonDesignEmission) {
    const auto directory = qEnvironmentVariable("NEWTON_DESIGN_DIR");
    if (directory.isEmpty()) return;
    for (const auto &item : templateLibrary()) for (const QString solver : {"gradient", "newton"}) {
        QString why;
        auto d = loadTemplate(item.resource, &why);
        u.check(d.has_value(), "template loads: " + why);
        if (!d) continue;
        d->study.solver = solver;
        const auto g = generate(*d);
        u.check(g.errors.isEmpty(), item.title + " generates with " + solver + ": " + g.errors.join("; "));
        const auto folder = QDir(directory).filePath(QFileInfo(item.resource).completeBaseName());
        QDir().mkpath(folder);
        QFile file(folder + "/" + solver + ".fe");
        const auto bytes = emitDatafile(g);
        u.check(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "datafile written");
    }
}
UNIT_SUITE(newtonDocument) {
    QString error;
    const auto old = FluidDesign::empty();
    u.check(old.study.solver == "gradient" && !old.toJson()["study"].toObject().contains("solver"), "gradient is the default and adds no key");
    const auto fresh = FluidDesign::created();
    u.check(fresh.toJson()["study"].toObject()["solver"] == "newton", "a new design writes newton");
    const auto back = FluidDesign::fromJson(fresh.toJson(), &error);
    u.check(back && back->study.solver == "newton" && back->serialize() == fresh.serialize(), "newton round trips byte-identically");
    auto with = [&](const QString &key, const QJsonValue &value) {
        auto json = fresh.toJson();
        auto study = json["study"].toObject();
        study[key] = value;
        json["study"] = study;
        return FluidDesign::fromJson(json, &error);
    };
    const auto plain = with("solver", "gradient");
    u.check(plain && !plain->toJson()["study"].toObject().contains("solver"), "explicit gradient returns to the omitted default");
    for (const auto &bad : QJsonArray{"", "Newton", 1, true, QJsonValue::Null})
        u.check(!with("solver", bad) && error == "study solver must be gradient or newton", "other solver values are refused on load");
    for (const QString key : {"conjugate_gradient", "hessian_interleave", "fixed_scale_window"}) {
        u.check(!with(key, true) && error.contains("solver newton cannot be combined"), key + " with newton is refused on load");
        auto d = fresh;
        const auto before = d.serialize();
        const auto refused = Mcp::applyDesignOps(d, {QJsonObject{{"op", "set_study"}, {key, true}}});
        u.check(!refused.ok && refused.error.contains("set solver to gradient first") && d.serialize() == before, key + " edit is refused without a change");
        u.check(Mcp::applyDesignOps(d, {QJsonObject{{"op", "set_study"}, {key, true}, {"solver", "gradient"}}}).ok, "one operation switches to gradient and " + key);
    }
    auto d = old;
    u.check(Mcp::applyDesignOps(d, {QJsonObject{{"op", "set_study"}, {"solver", "newton"}}}).ok && d.study.solver == "newton", "set_study selects newton");
    u.check(!Mcp::applyDesignOps(d, {QJsonObject{{"op", "set_study"}, {"solver", "cg"}}}).ok && d.study.solver == "newton", "set_study refuses another solver");
}
UNIT_SUITE(newtonSchedule) {
    QStringList errors;
    auto drop = newtonTemplate("01-sessile-drop");
    u.check(drop.has_value(), "sessile template loads");
    if (!drop) return;
    const auto text = solveText(*drop, &errors);
    u.check(errors.isEmpty() && text.count(QRegularExpression("\\n  solve;")) == 2 * drop->study.refinements + 2, "solve runs twice per level and twice at the end: " + errors.join("; "));
    u.check(text.count("solve_status == 5 and breakflag == 0") == 2 * drop->study.refinements + 1, "every stage and the end fall back on status 5");
    u.check(text.indexOf("fluid_relax_converged := 0") < text.indexOf("solve;"), "the flag is cleared before any motion");
    u.check(text.contains("solve_status <= 1 and breakflag == 0") && text.contains("fluid_relax_converged := 1"), "the flag needs solve_status 0 or 1");
    u.check(text.count("'r'") == drop->study.refinements && text.contains("'u'") && text.contains("'V'"), "the mesh operations stay");
    u.check(text.indexOf("conj_grad on") < text.indexOf("conj_grad off") && text.contains("conj_grad off"), "the slide returns to plain gradients");
    auto none = *drop;
    none.study.refinements = 0;
    u.check(solveText(none).count(QRegularExpression("\\n  solve;")) == 2, "no refinement leaves the final relaxation");
    if (auto tank = newtonTemplate("09-tank-ring")) {
        const auto body = solveText(*tank, &errors);
        u.check(errors.isEmpty() && body.contains("conj_grad off") && !body.contains("conj_grad on"), "tank contacts slide with plain gradients (D-165)");
        u.check(body.indexOf("gap_constant := 4") < body.indexOf("solve;") && body.lastIndexOf("gap_constant := 1") > body.lastIndexOf("solve;"), "gap constants are ramped as before");
    }
    if (auto tube = newtonTemplate("16-flattened-tube")) {
        const auto body = solveText(*tube, &errors);
        u.check(errors.isEmpty() && body.contains("kk <= 10") && body.contains("edgeweed") && body.contains("areaweed"), "volume ramp and weeding stay");
    }
    if (auto film = newtonTemplate("14-catenoid-film")) {
        const auto body = solveText(*film, &errors);
        u.check(errors.isEmpty() && body.contains("solve;") && body.contains("fluid_relax_converged := 1"), "films use solve");
    }
    if (auto layers = newtonTemplate("10-two-layer")) {
        const auto body = solveText(*layers, &errors);
        u.check(errors.isEmpty() && body.count("fluid_relax_converged := 0") == 1 && body.contains("solve;"), "several bodies share one schedule: " + errors.join("; "));
    }
    if (auto vane = newtonTemplate("15-zero-vane-tank")) {
        const auto g = generate(*vane);
        vane->study.solver = "gradient";
        u.check(g.errors.isEmpty() && g.warnings.join(" ").contains("keep their gradient schedule") && !solveText(*vane).contains("solve;"), "Zero vane studies keep their schedule and say so");
    }
    auto refused = [&](const FluidDesign &d, const QString &why) {
        const auto g = generate(d);
        u.check(!g.errors.isEmpty() && emitDatafile(g).isEmpty(), why + " refuses before emission");
    };
    auto other = *drop; other.study.conjugateGradient = true; refused(other, "conjugate gradients");
    other = *drop; other.study.hessianInterleave = true; refused(other, "Hessian interleaving");
    other = *drop; other.study.fixedScaleWindow = true; refused(other, "fixed-scale window");
    other = *drop; other.study.solver = "cg"; refused(other, "unknown solver");
    other = *drop; other.parameters.append({Authoring::newAuthorId(), "fluid_relax_converged", "1", true}); refused(other, "reserved parameter");
}
