#pragma once
#include "fluiddesign.h"
#include "../theme.h"
#include <QImage>
namespace Fluid {
// The FM7 template library (design section 12): saved .fe design documents (generated blocks plus the design block; .evfd still loads) in the
// ":/fluid/templates" resource, each with its dimensions as design parameters.
struct TemplateInfo { QString resource, title, description; };
QVector<TemplateInfo> templateLibrary();
// Reads a template and gives it a fresh design ID, so a design started from a
// template never shares provenance with the template or another copy (MD-11).
std::optional<FluidDesign> loadTemplate(const QString &resource, QString *why);
// A fixed isometric picture of the evaluated features, drawn from tessellate().
QImage designThumbnail(const FluidDesign &, const Theme::Tokens &, QSize);
}
