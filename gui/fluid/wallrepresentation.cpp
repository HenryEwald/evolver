#include "wallrepresentation.h"
#include "chebfit.h"
#include "vecmath.h"
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
QString number(double x)
{
    return QString::number(x, 'g', 17);
}
QString cubic(double a, double b, double c, double d, const QString &t)
{
    return "(" + number(a) + "+(" + t + ")*(" + number(3 * (b - a)) + "+(" + t + ")*("
        + number(3 * (c - 2 * b + a)) + "+(" + t + ")*" + number(d - 3 * c + 3 * b - a) + ")))";
}
}

std::optional<RevolvedProfile> wallProfile(const Face &face, double scale, QStringList *errors)
{
    QVector<ProfileSegment> chain;
    if (face.surface.profile) {
        for (int i = 0; i < face.surface.profile->pieceCount(); ++i) {
            auto segment = face.surface.profile->piece(i);
            segment.a *= scale;
            segment.b *= scale;
            segment.centre *= scale;
            segment.radius *= scale;
            for (auto &point : segment.ctrl)
                point *= scale;
            chain.append(segment);
        }
    } else if (face.surface.type == SurfaceType::Cylinder || face.surface.type == SurfaceType::Cone) {
        double low = INFINITY;
        double high = -INFINITY;
        for (const auto &loop : face.loops) {
            for (const auto &point : loop.points) {
                const double s = dot(point - face.surface.point, face.surface.axis);
                low = std::min(low, s);
                high = std::max(high, s);
            }
        }
        ProfileSegment segment;
        segment.kind = EntityKind::Line;
        const auto radius = [&](double s) {
            return face.surface.type == SurfaceType::Cone ? face.surface.k * (s - face.surface.s0) : face.surface.radius;
        };
        segment.a = {low * scale, radius(low) * scale};
        segment.b = {high * scale, radius(high) * scale};
        chain.append(segment);
    } else {
        if (errors)
            errors->append("this wall has no revolved profile for the requested representation");
        return std::nullopt;
    }
    return RevolvedProfile::make(chain, errors);
}

QString profileRadiusText(const RevolvedProfile &profile, const QString &s, QStringList *errors, bool slope)
{
    if (!profile.monotoneInS()) {
        if (errors)
            errors->append("level-set wall: the profile is not single-valued in s");
        return {};
    }
    struct Part {
        double low;
        double high;
        ChebFit fit;
    };
    QVector<Part> fitted;
    std::function<bool(double, double, int)> fit;
    fit = [&](double low, double high, int depth) {
        const auto result = chebyshevFit([&](double x) {
            return (slope ? profile.slopeAtS(x) : profile.rhoAtS(x)).value_or(NAN);
        }, low, high);
        if (result) {
            fitted.append({low, high, *result});
            return true;
        }
        if (depth == 5)
            return false;
        const double middle = (low + high) / 2;
        return fit(low, middle, depth + 1) && fit(middle, high, depth + 1);
    };
    QVector<QPair<double, double>> ranges;
    for (int i = 0; i < profile.pieceCount(); ++i) {
        const auto &piece = profile.piece(i);
        const int count = piece.kind == EntityKind::Spline ? piece.ctrl.size() / 4 : 1;
        for (int j = 0; j < count; ++j) {
            const double a = profile.s(i, double(j) / count);
            const double b = profile.s(i, double(j + 1) / count);
            ranges.append({std::min(a, b), std::max(a, b)});
        }
    }
    std::sort(ranges.begin(), ranges.end());
    for (const auto &range : ranges) {
        if (!fit(range.first, range.second, 0)) {
            if (errors)
                errors->append("level-set wall: radius or slope does not fit degree <= 16 to 1e-10 relative");
            return {};
        }
    }
    const auto range = profile.wettedRange();
    const QString clamped = "((" + s + "<" + number(range.first) + ")?" + number(range.first)
        + ":((" + number(range.second) + "<" + s + ")?" + number(range.second) + ":" + s + "))";
    auto text = [&](const Part &part) {
        return part.fit.horner("(" + part.fit.substitution(clamped) + ")");
    };
    QString out = text(fitted.last());
    for (int i = fitted.size() - 2; i >= 0; --i)
        out = "((" + s + "<" + number(fitted[i].high) + ")?(" + text(fitted[i]) + "):(" + out + "))";
    return out;
}

QPair<QString, QString> profileParameterText(const RevolvedProfile &profile, const QString &parameter)
{
    QVector<QPair<QString, QString>> pieces;
    QVector<double> ends;
    for (int i = 0; i < profile.pieceCount(); ++i) {
        const auto &piece = profile.piece(i);
        const int count = piece.kind == EntityKind::Spline ? piece.ctrl.size() / 4 : 1;
        for (int k = 0; k < count; ++k) {
            const QString t = "(" + number(count) + "*(" + parameter + "-" + number(i) + ")-" + number(k) + ")";
            QString s;
            QString rho;
            if (piece.kind == EntityKind::Spline) {
                const auto a = piece.ctrl[4 * k];
                const auto b = piece.ctrl[4 * k + 1];
                const auto c = piece.ctrl[4 * k + 2];
                const auto d = piece.ctrl[4 * k + 3];
                s = cubic(a.x(), b.x(), c.x(), d.x(), t);
                rho = cubic(a.y(), b.y(), c.y(), d.y(), t);
            } else if (piece.kind == EntityKind::Line) {
                s = "(" + number(piece.a.x()) + "+" + t + "*" + number(piece.b.x() - piece.a.x()) + ")";
                rho = "(" + number(piece.a.y()) + "+" + t + "*" + number(piece.b.y() - piece.a.y()) + ")";
            } else {
                const double start = std::atan2(piece.a.y() - piece.centre.y(), piece.a.x() - piece.centre.x());
                const QString angle = "(" + number(start) + "+" + t + "*" + number(profileSweep(piece)) + ")";
                s = "(" + number(piece.centre.x()) + "+" + number(piece.radius) + "*cos(" + angle + "))";
                rho = "(" + number(piece.centre.y()) + "+" + number(piece.radius) + "*sin(" + angle + "))";
            }
            pieces.append({s, rho});
            ends.append(i + double(k + 1) / count);
        }
    }
    auto out = pieces.last();
    for (int i = pieces.size() - 2; i >= 0; --i) {
        const QString condition = "((" + parameter + "<" + number(ends[i]) + ")?";
        out.first = condition + pieces[i].first + ":" + out.first + ")";
        out.second = condition + pieces[i].second + ":" + out.second + ")";
    }
    return out;
}

double closestProfileParameter(const RevolvedProfile &profile, double s, double rho)
{
    double best = INFINITY;
    double result = 0;
    for (int i = 0; i < profile.pieceCount(); ++i) {
        auto distance = [&](double t) {
            return std::hypot(profile.s(i, t) - s, profile.rho(i, t) - rho);
        };
        int nearest = 0;
        double localBest = INFINITY;
        for (int j = 0; j <= 128; ++j) {
            const double value = distance(double(j) / 128);
            if (value < localBest) {
                localBest = value;
                nearest = j;
            }
            if (value < best) {
                best = value;
                result = i + double(j) / 128;
            }
        }
        double low = std::max(0.0, double(nearest - 1) / 128);
        double high = std::min(1.0, double(nearest + 1) / 128);
        for (int step = 0; step < 90; ++step) {
            const double a = low + (high - low) / 3;
            const double b = high - (high - low) / 3;
            if (distance(a) < distance(b))
                high = b;
            else
                low = a;
        }
        const double t = (low + high) / 2;
        if (distance(t) < best) {
            best = distance(t);
            result = i + t;
        }
    }
    return result;
}

double profileResidual(const RevolvedProfile &profile, double s, double rho)
{
    const double parameter = closestProfileParameter(profile, s, rho);
    const int piece = std::min(int(parameter), profile.pieceCount() - 1);
    const double t = parameter - piece;
    return std::hypot(profile.s(piece, t) - s, profile.rho(piece, t) - rho);
}

QString axialText(const RevolutionFrame &f)
{
    return "(" + number(f.a.x) + "*(x-(" + number(f.c0.x) + "))+" + number(f.a.y)
        + "*(y-(" + number(f.c0.y) + "))+" + number(f.a.z) + "*(z-(" + number(f.c0.z) + ")))";
}

QString radialText(const RevolutionFrame &f)
{
    const QString s = axialText(f);
    const QString square = "((x-(" + number(f.c0.x) + "))^2+(y-(" + number(f.c0.y) + "))^2+(z-("
        + number(f.c0.z) + "))^2-(" + s + ")^2)";
    // On the axis, subtraction of squared lengths can be slightly negative.
    return "sqrt((" + square + "<0)?0:" + square + ")";
}

QStringList wallRepresentationKeys()
{
    return {"auto", "exact", "boundary", "levelset"};
}

QStringList wallRepresentationLabels(bool splineWall)
{
    if (splineWall)
        return {"Auto (Level-set, experimental)", "Exact", "Boundary (experimental)", "Level-set (experimental)"};
    return {"Auto", "Exact", "Boundary (experimental)", "Level-set"};
}

QString wallRepresentationKey(const QString &label)
{
    for (bool spline : {false, true}) {
        const int index = wallRepresentationLabels(spline).indexOf(label);
        if (index >= 0)
            return wallRepresentationKeys()[index];
    }
    return {};
}

bool isSplineSketch(const FluidDesign &d, const Id &sketch)
{
    for (const auto &s : d.sketches) {
        if (s.id != sketch)
            continue;
        for (const auto &entity : s.entities) {
            if (entity.kind == EntityKind::Spline && !entity.construction)
                return true;
        }
    }
    return false;
}

bool isSplineWall(const FluidDesign &d, const Feature &f)
{
    return f.kind == FeatureKind::Revolve && isSplineSketch(d, f.sketch);
}

QStringList experimentalWallWarnings(const FluidDesign &d)
{
    QStringList out;
    for (const auto &f : d.features) {
        if (f.suppressed || (f.role != Role::Wall && f.role != Role::Constraint))
            continue;
        const bool splineWall = isSplineWall(d, f);
        if (f.wallSurface == "boundary") {
            QString warning = f.name + " uses the Boundary wall representation, which is experimental: it failed its physics "
                "reference gates (cylinder energy 3.3e-2 relative from Exact; the cause is not known).";
            if (!splineWall)
                warning += " Use Exact or Level-set for validated results.";
            out.append(warning);
        }
        if (splineWall) {
            out.append(f.name + " is a spline wall, which is experimental: the Level-set spline wall failed its "
                "reference gate against the analytic cylinder (energy 7.8e-3 relative without gravity and 1.9e-1 with "
                "gravity, gate 1e-6; the cause is not known), and the Boundary form failed its gates too, so its results "
                "are not validated.");
        }
    }
    return out;
}
}
