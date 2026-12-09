#pragma once
#include "fluiddesign.h"
namespace Fluid {
struct DesignCheck {
    enum Severity { Info, Warning, Error } severity = Info;
    QString code,message;
    Id feature;
    QString fix,fixLabel;
};
QVector<DesignCheck> designChecks(const FluidDesign &);
std::optional<FluidDesign> applyCheckFix(const FluidDesign &, const DesignCheck &);
// Shared with generation so legacy diagnostic wording stays identical.
QString thetaExtremeMessage(const QString &wall);
QString noSupportMessage(const QString &liquid);
// D-259: the reason Apply refuses a design whose only geometry is imported
// references, which are drawn but never generated.
QString referenceOnlyMessage(const FluidDesign &);
}
