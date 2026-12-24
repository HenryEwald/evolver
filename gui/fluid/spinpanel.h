#pragma once
#include <QString>
class QFormLayout;
class Shell;
namespace Fluid {
// SE-FIT D3 (Screen 11): the Steady spin part of the Acceleration form.
void buildSpinSection(Shell &, QFormLayout *);
void installSpinOverlay(Shell &);          // axis and direction in the Design view, display only
bool saveSpinReview(Shell &, const QString &path, QString *why);
}
