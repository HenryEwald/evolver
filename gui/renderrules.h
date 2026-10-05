#pragma once
#include "presentation.h"
#include "theme.h"
namespace RenderRules {
struct Style { bool fills, fillsAsBackground, allEdges, engineEdges; };
Style rules(ViewPresentation::Style, bool engineHiddenSurface);
enum class EdgeClass { Regular, Bare, Fixed, Constraint, Boundary, Single, Triple };
EdgeClass edgeClass(qint32 edgeType);
QColor edgeClassColor(EdgeClass, const Theme::Tokens &);
QString edgeClassName(EdgeClass);
double gridSpacing(double extent);
void shrinkToward(const double centre[3], double factor, double point[3]);
}
