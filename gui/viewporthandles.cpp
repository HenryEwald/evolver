#include "viewport.h"
#include "fluid/vecmath.h"
#include "theme.h"
#include <QPainter>
#include <QMouseEvent>
#include <QLineF>
#include <cmath>

namespace {
QPointF projectedDirection(const Viewport &view, Fluid::Vec3 anchor, Fluid::Vec3 direction)
{
    const auto clip = view.projectionMatrix() * view.camera.modelView();
    const auto row = [&](int r, Fluid::Vec3 p, double w) {
        return double(clip(r, 0)) * p.x + double(clip(r, 1)) * p.y + double(clip(r, 2)) * p.z + double(clip(r, 3)) * w;
    };
    const double w = row(3, anchor, 1);
    if (std::fabs(w) < 1e-20)
        return {};
    const double dw = row(3, direction, 0);
    return {(row(0, direction, 0) * w - row(0, anchor, 1) * dw) / (w * w) * view.width() / 2,
            -(row(1, direction, 0) * w - row(1, anchor, 1) * dw) / (w * w) * view.height() / 2};
}

Fluid::Vec3 radialAt(const Fluid::CommandHandle &handle, double degrees)
{
    const double angle = degrees * M_PI / 180;
    return handle.radial * std::cos(angle) + Fluid::cross(handle.direction, handle.radial) * std::sin(angle);
}

QPointF project(const Viewport &view, Fluid::Vec3 point)
{
    const double xyz[] = {point.x, point.y, point.z};
    QPointF pixel;
    if (!view.projectPoint(xyz, &pixel))
        return {NAN, NAN};
    return pixel;
}

bool finite(QPointF point)
{
    return std::isfinite(point.x()) && std::isfinite(point.y());
}
}

QPointF Viewport::commandHandleAnchor(const Fluid::CommandHandle &handle) const
{
    return project(*this, handle.anchor);
}

double Viewport::commandHandleScale(const Fluid::CommandHandle &handle) const
{
    double scale = 0;
    for (const auto &axis : {Fluid::Vec3{1, 0, 0}, Fluid::Vec3{0, 1, 0}, Fluid::Vec3{0, 0, 1}})
        scale = qMax(scale, QLineF({}, projectedDirection(*this, handle.anchor, axis)).length());
    return qMax(scale, 1.0);
}

QPointF Viewport::commandHandleEnd(const Fluid::CommandHandle &handle) const
{
    if (handle.angular)
        return project(*this, handle.anchor + radialAt(handle, handle.value));
    const auto anchor = commandHandleAnchor(handle);
    const auto slope = projectedDirection(*this, handle.anchor, handle.direction);
    const double length = QLineF({}, slope).length();
    // Normal-to-sketch views look straight down an extrusion. Keep an editable
    // screen arrow with the camera's length scale in that view (D-179).
    const bool endOn = length < commandHandleScale(handle) * 0.08;
    const auto direction = endOn ? QPointF(0, -1) : slope / length;
    const auto actual = project(*this, handle.anchor + handle.direction * (handle.value * handle.factor));
    const double extent = finite(actual) && !endOn ? QLineF(anchor, actual).length() : 0;
    return anchor + direction * qMax(70.0, extent);
}

QPointF Viewport::commandHandlePixel(int index) const
{
    return index >= 0 && index < commandHandles.size() ? commandHandleEnd(commandHandles[index]) : QPointF(NAN, NAN);
}

void Viewport::paintCommandHandles(QPainter &painter)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    const auto &tokens = Theme::tokens(Theme::current());
    for (const auto &handle : commandHandles) {
        const auto anchor = commandHandleAnchor(handle);
        const auto end = commandHandleEnd(handle);
        if (!finite(anchor) || !finite(end))
            continue;
        const QColor color("#ffb454");
        painter.setPen(QPen(color, 3));
        painter.setBrush(color);
        QPointF tangent;
        if (handle.angular) {
            QPolygonF arc;
            for (int i = 0; i <= 96; ++i)
                arc.append(project(*this, handle.anchor + radialAt(handle, handle.value * i / 96)));
            painter.drawPolyline(arc);
            tangent = end - arc.value(95);
            painter.setPen(QPen(color, 1, Qt::DashLine));
            painter.drawLine(anchor, end);
        } else {
            painter.drawLine(anchor, end);
            tangent = end - anchor;
        }
        const double length = QLineF({}, tangent).length();
        tangent = length > 1e-6 ? tangent / length : QPointF(0, -1);
        const QPointF normal(-tangent.y(), tangent.x());
        painter.setPen(QPen(color, 2));
        painter.drawPolygon(QPolygonF{end, end - tangent * 13 + normal * 6, end - tangent * 13 - normal * 6});
        painter.drawEllipse(end, 5, 5);
        // A frozen handle (minimum == maximum, a derived extent) cannot be dragged.
        const QString label = handle.minimum == handle.maximum ? handle.label : handle.label + " - drag";
        const QRectF box(end + QPointF(12, -12), QSizeF(painter.fontMetrics().horizontalAdvance(label) + 12, painter.fontMetrics().height() + 8));
        painter.setBrush(tokens.panel);
        painter.setPen(QPen(color, 1));
        painter.drawRoundedRect(box, 3, 3);
        painter.setPen(tokens.text);
        painter.drawText(box, Qt::AlignCenter, label);
    }
    // Task 37: a ghost anchor ring for each marker.
    for (const auto &marker : designMarkers) {
        const auto at = project(*this, marker);
        if (!finite(at))
            continue;
        painter.setPen(QPen(tokens.accent, 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(at, 9, 9);
        painter.setBrush(tokens.accent);
        painter.drawEllipse(at, 3, 3);
    }
    painter.restore();
}

int Viewport::commandHandleAt(QPointF pixel) const
{
    double nearest = 12;
    int found = -1;
    if (designCovered())
        return found;
    for (int i = 0; i < commandHandles.size(); ++i) {
        const auto end = commandHandleEnd(commandHandles[i]);
        const double distance = QLineF(pixel, end).length();
        if (finite(end) && distance < nearest) {
            nearest = distance;
            found = i;
        }
    }
    return found;
}

bool Viewport::pressCommandHandle(QPointF pixel)
{
    const int index = commandHandleAt(pixel);
    if (index < 0 || !commandHandleStarted || !commandHandleStarted(index))
        return false;
    navigation.cancelAnimation();
    clearHover();
    setFocus();
    commandHandleStart = commandHandles[index];
    commandHandleFrom = commandHandleLast = pixel;
    commandHandleAngle = 0;
    commandHandleDragging = true;
    return true;
}

double Viewport::commandHandleTurn(const Fluid::CommandHandle &handle, QPointF from, QPointF to) const
{
    using namespace Fluid;
    bool invertible = false;
    const auto inverse = (projectionMatrix() * camera.modelView()).inverted(&invertible);
    const auto radial = [&](QPointF pixel) -> std::optional<Vec3> {
        if (!invertible || width() <= 0 || height() <= 0)
            return {};
        const auto point = [&](float z) {
            auto p = inverse * QVector4D(float(2 * pixel.x() / width() - 1), float(1 - 2 * pixel.y() / height()), z, 1);
            return Vec3{p.x() / p.w(), p.y() / p.w(), p.z() / p.w()};
        };
        const auto a = point(-1);
        const auto ray = point(1) - a;
        const double denominator = dot(ray, handle.direction);
        if (std::fabs(denominator) < norm(ray) * 0.08)
            return {};
        const auto delta = a + ray * (dot(handle.anchor - a, handle.direction) / denominator) - handle.anchor;
        return norm(delta) > norm(handle.radial) * 0.05 ? std::optional<Vec3>(delta) : std::nullopt;
    };
    const auto a = radial(from);
    const auto b = radial(to);
    if (a && b)
        return std::atan2(dot(handle.direction, cross(*a, *b)), dot(*a, *b)) * 180 / M_PI;
    // An edge-on revolution ring uses its projected tangent at the endpoint.
    const auto tangent = projectedDirection(*this, handle.anchor, cross(handle.direction, radialAt(handle, handle.value + commandHandleAngle)));
    const double length = QPointF::dotProduct(tangent, tangent);
    if (length < 1)
        return (from.y() - to.y()) * 0.5;
    return QPointF::dotProduct(to - from, tangent) / length * 180 / M_PI;
}

void Viewport::moveCommandHandle(QPointF pixel)
{
    if (!commandHandleDragging || !commandHandleDragged)
        return;
    double displacement = 0;
    if (commandHandleStart.angular) {
        commandHandleAngle += commandHandleTurn(commandHandleStart, commandHandleLast, pixel);
        commandHandleLast = pixel;
        displacement = commandHandleAngle;
    } else {
        const auto slope = projectedDirection(*this, commandHandleStart.anchor, commandHandleStart.direction);
        const double length = QLineF({}, slope).length();
        const double scale = commandHandleScale(commandHandleStart);
        if (length < scale * 0.08)
            displacement = (commandHandleFrom.y() - pixel.y()) / scale;
        else
            displacement = Fluid::axisDragDistance(projectionMatrix() * camera.modelView(), size(), commandHandleStart.anchor,
                                                    commandHandleStart.direction, commandHandleFrom, pixel);
    }
    commandHandleDragged(displacement);
    update();
}
