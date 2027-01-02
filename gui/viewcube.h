#pragma once
#include <array>
#include <QVector>
#include <QRectF>
#include <QPainter>
#include "theme.h"
#include "entrance.h"
namespace ViewCube {
struct Basis { double from[3], right[3], up[3]; };
Basis basisFrom(const double direction[3]);
void rotationFromBasis(const Basis &, double rotation[3][3]);
QVector<std::array<double,3>> targets();
enum class HitKind { None, Target, RollLeft, RollRight, Home };
struct Hit { HitKind kind = HitKind::None; double direction[3] = {0,0,0}; };
struct Layout { QRectF cube, home, rollLeft, rollRight; double pixelsPerUnit; };
Layout layout(const QRectF &widget);
Hit hitTest(const double rotation[3][3], const Layout &, const QPointF &pixel);
// D-313: `arrival`, when given, draws the cube part-way through assembling.
void paint(QPainter &, const double rotation[3][3], const Layout &, const Theme::Tokens &, const Hit &hover, bool axes = false,
           const Entrance::Frame *arrival = nullptr);
void paintTriad(QPainter &, const double rotation[3][3], const QRectF &widget, const Theme::Tokens &, bool planar);
}
