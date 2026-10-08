// gui/fluid/designcommandinternal.h
// Helpers shared by the command model's two translation units. Not public API.
#pragma once
#include "designcommandmodel.h"
#include "evaluator.h"
#include <QtMath>
namespace Fluid {
namespace cmd {
inline const QStringList roleNames = { "Liquid", "Gas", "Wall", "Pinned edge", "Ghost" };
inline QString number(double v)
{
    return QString::number(v, 'g', 17);
}
template <class T>
const T *byId(const QVector<T> &list, const Id &id)
{
    for (const auto &x : list) {
        if (x.id == id) {
            return &x;
        }
    }
    return nullptr;
}
struct Values {
    QMap<QString, QString> map;
    QString get(const QString &key) const { return map.value(key).trimmed(); }
};
inline std::optional<FluidDesign> refuse(QString *why, QString text)
{
    if (why) {
        *why = text;
    }
    return std::nullopt;
}
inline bool checkExpression(const Evaluator &e, const QString &label, const QString &text, bool length, QString *why, double *out = nullptr)
{
    if (text.trimmed().isEmpty()) {
        *why = label + " is empty";
        return false;
    }
    QString reason;
    const auto v = length ? e.length(text, &reason) : e.value(text, &reason);
    if (!v) {
        *why = label + ": " + reason;
        return false;
    }
    if (out) {
        *out = *v;
    }
    return true;
}
inline bool findFluid(const FluidDesign &d, const QString &name, Id *id)
{
    for (const auto &f : d.fluids) {
        if (f.name == name || f.id == name) {
            *id = f.id;
            return true;
        }
    }
    return false;
}
inline bool findRole(const QString &name, Role *role)
{
    const int i = roleNames.indexOf(name);
    if (i < 0) {
        return false;
    }
    *role = Role(i);
    return true;
}
inline int featureIndex(const FluidDesign &d, const Id &id)
{
    for (int i = 0; i < d.features.size(); ++i) {
        if (d.features[i].id == id) {
            return i;
        }
    }
    return -1;
}
std::optional<FluidDesign> applyMove(const FluidDesign &, const Values &, const CommandContext &, QString *);
std::optional<FluidDesign> applyRotate(const FluidDesign &, const Values &, const CommandContext &, QString *);
std::optional<FluidDesign> applyPlace(const FluidDesign &, const CommandContext &, QString *);
std::optional<FluidDesign> applyFill(const FluidDesign &, const Values &, const CommandContext &, QString *);
std::optional<FluidDesign> applyPlane(const FluidDesign &, const Values &, const CommandContext &, QString *);
std::optional<FluidDesign> applyAxis(const FluidDesign &, const Values &, const CommandContext &, QString *);
}
}
