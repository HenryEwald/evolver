// gui/fluid/fieldlabels.h
#pragma once
#include <QString>

namespace Fluid {
// D-211 / VA-18: display label for a feature dimension or design key. The
// exact key stays available in fieldTooltip() and in object names.
QString fieldLabel(const QString &key);
QString fieldTooltip(const QString &key);
}
