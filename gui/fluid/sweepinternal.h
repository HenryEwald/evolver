#pragma once
#include "sweep.h"
namespace Fluid {
namespace SweepDetail {
QString number(double);
QString wrapExpression(const QString &);
QString loadProcedureText(const GeneratedStudy &, double tolerance, int maxIterations);
QString crossingArguments(const QString &edge = QString());
QString sweepText(const GeneratedStudy &, const SweepSettings &, double containerVolume,
                  const QString &bodyLabel, const QVector<Vec3> &, QStringList *errors);
}
}
