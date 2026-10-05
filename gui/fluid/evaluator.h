#pragma once
#include "fluiddesign.h"
namespace Fluid {
class Evaluator {
public:
    explicit Evaluator(const FluidDesign &);
    std::optional<double> value(const QString &expression, QString *why) const;
    std::optional<double> length(const QString &expression, QString *why) const;
    QStringList diagnostics() const;
private:
    Authoring::ModelDocument model;
    QString unit;
    QStringList problems;
    QStringList undefined(const QString &) const;
};
}
