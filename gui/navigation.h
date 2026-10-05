#pragma once
#include "camera.h"
#include "presentation.h"
#include <Qt>
namespace Navigation {
void orbitAbout(Camera &, const double pivotView[3], double spinRadians, double tipRadians);
void zoomAbout(Camera &, const double pointView[3], double factor);
void rollAbout(Camera &, const double pointView[3], double radians);
CameraParts standardTarget(const Camera &, const double centreModel[3], const double direction[3], QString *note);
CameraParts interpolate(const CameraParts &, const CameraParts &, double t);
double easeOut(double t);
enum class Gesture { None, Select, Orbit, Pan, Zoom, BoxZoom, ContextMenu };
Gesture classifyDrag(ViewPresentation::NavPreset, Qt::MouseButtons, Qt::KeyboardModifiers);
Gesture classifyClick(ViewPresentation::NavPreset, Qt::MouseButton);
}
