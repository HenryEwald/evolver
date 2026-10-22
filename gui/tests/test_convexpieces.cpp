#include "unit.h"
#include "fluid/convexpieces.h"
#include <algorithm>
#include <limits>
using namespace Fluid;
namespace {
double turn(QPointF a, QPointF b, QPointF c)
{
    const auto u = b - a;
    const auto v = c - a;
    return u.x() * v.y() - u.y() * v.x();
}
double signedArea(const QVector<QPointF> &polygon)
{
    double area = 0;
    for (int i = 1; i + 1 < polygon.size(); ++i)
        area += turn(polygon[0], polygon[i], polygon[i + 1]) / 2;
    return area;
}
bool convex(const QVector<QPointF> &polygon)
{
    for (int i = 0; i < polygon.size(); ++i) {
        if (turn(polygon[i], polygon[(i + 1) % polygon.size()], polygon[(i + 2) % polygon.size()]) < 0)
            return false;
    }
    return polygon.size() >= 3;
}
double extent(const QVector<QPointF> &polygon)
{
    double minX = polygon[0].x();
    double maxX = minX;
    double minY = polygon[0].y();
    double maxY = minY;
    for (const auto &p : polygon) {
        minX = std::min(minX, p.x());
        maxX = std::max(maxX, p.x());
        minY = std::min(minY, p.y());
        maxY = std::max(maxY, p.y());
    }
    return std::max(maxX - minX, maxY - minY);
}
}
UNIT_SUITE(fluidConvexPieces)
{
    const QVector<QPointF> square{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const QVector<QPointF> ell{{0, 0}, {2, 0}, {2, 1}, {1, 1}, {1, 2}, {0, 2}};
    const QVector<QPointF> vane{{0, -1.2}, {1.2, -1.2}, {1.2, -0.6}, {0.15, -0.6},
                               {0.15, 0.95}, {1.2, 0.95}, {1.2, 1.2}, {0, 1.2}};
    auto checkPolygon = [&](const QVector<QPointF> &polygon, const QString &name, double tolerance = 1e-12) {
        QString error = "stale error";
        const auto pieces = convexPieces(polygon, &error);
        u.check(!pieces.isEmpty() && error.isEmpty(), name + " decomposes and clears errors: " + error);
        double sum = 0;
        for (int i = 0; i < pieces.size(); ++i) {
            const auto &piece = pieces[i];
            u.check(convex(piece), name + QString(" piece %1 is convex").arg(i));
            const double area = signedArea(piece);
            u.check(area > 0, name + QString(" piece %1 is counter-clockwise").arg(i));
            sum += area;
            bool cornersPreserved = true;
            for (const auto &corner : piece) {
                bool found = false;
                for (const auto &original : polygon)
                    found |= original.x() == corner.x() && original.y() == corner.y();
                cornersPreserved &= found;
            }
            u.check(cornersPreserved, name + QString(" piece %1 keeps original coordinates").arg(i));
        }
        u.near(sum, std::fabs(signedArea(polygon)), tolerance, name + " conserves polygon area");
        return pieces;
    };
    const auto squarePieces = checkPolygon(square, "unit square");
    u.check(squarePieces.size() == 1 && squarePieces[0].size() == 4, "unit square merges to four corners");
    u.check(checkPolygon(ell, "L shape").size() == 2, "L shape gives two convex pieces");
    u.check(checkPolygon(vane, "homework vane").size() <= 4, "homework vane needs at most four pieces");
    for (const auto &polygon : {square, ell, vane}) {
        auto clockwise = polygon;
        std::reverse(clockwise.begin(), clockwise.end());
        checkPolygon(clockwise, "clockwise outline");
    }
    auto closed = square;
    closed.append(closed.first());
    u.check(checkPolygon(closed, "explicit closing corner").size() == 1, "one closing endpoint is accepted");
    checkPolygon({{0, 0}, {1, 0}, {2, 0}, {2, 1}, {0, 1}}, "collinear forward boundary");
    for (const double scale : {1e-9, 1.0, 1e9}) {
        for (const QPointF offset : {QPointF{}, QPointF{1e7, -1e7}}) {
            // A 1e-9 square is below this offset's representable spacing.
            if (scale == 1e-9 && offset.x() != 0)
                continue;
            QVector<QPointF> translated;
            for (const auto &p : square)
                translated.append(offset + p * scale);
            const double size = extent(translated);
            u.check(checkPolygon(translated, QString("square scale %1 offset %2").arg(scale).arg(offset.x()),
                                 1e-12 * size * size).size() == 1, "translated/scaled square remains convex");
        }
    }
    QVector<QPointF> tinyTranslated;
    for (const auto &p : square)
        tinyTranslated.append(QPointF{1e7, 1e7} + p * 1e-6);
    const double size = extent(tinyTranslated);
    u.check(checkPolygon(tinyTranslated, "tiny square at large translation", 1e-12 * size * size).size() == 1,
            "fuzzy absolute point equality cannot discard a tiny translated corner");
    for (const auto &polygon : {ell, vane}) {
        QVector<QPointF> translated;
        for (const auto &p : polygon)
            translated.append(QPointF{1e7, -1e7} + p);
        checkPolygon(translated, "translated nonconvex outline");
        QVector<QPointF> scaled;
        for (const auto &p : polygon)
            scaled.append(p * 1e-9);
        const double scaledExtent = extent(scaled);
        checkPolygon(scaled, "tiny nonconvex outline", 1e-12 * scaledExtent * scaledExtent);
    }

    auto refuse = [&](const QVector<QPointF> &polygon, const QString &name, const QString &reason) {
        QString error;
        const auto pieces = convexPieces(polygon, &error);
        u.check(pieces.isEmpty() && error.contains(reason), name + " refused: " + error);
    };
    refuse({{0, 0}, {1, 1}, {0, 1}, {1, 0}}, "zero-signed-area bowtie", "crosses itself");
    refuse({{0, 0}, {1, 0}}, "two-point outline", "at least three");
    refuse({{0, 0}, {1, 0}, {2, 0}}, "zero-area outline", "no area");
    refuse({{0, 0}, {2, 0}, {2, 2}, {1, 0}, {0, 2}}, "nonadjacent endpoint touching edge", "crosses itself");
    refuse({{0, 0}, {3, 0}, {3, 2}, {1, 2}, {1, 0}, {2, 0}, {2, 1}, {0, 1}},
           "nonadjacent collinear overlap", "crosses itself");
    refuse({{0, 0}, {2, 0}, {1, 0}, {2, 2}, {0, 2}}, "adjacent backtracking", "crosses itself");
    refuse({{0, 0}, {1, 0}, {1, 1}, {0, 0}, {0, 1}}, "internal duplicate vertex", "repeated corners");
    refuse({{0, 0}, {1, 0}, {1, 0}, {0, 1}}, "zero-length adjacent edge", "repeated corners");
    auto doubleClosed = closed;
    doubleClosed.append(square.first());
    refuse(doubleClosed, "two closing duplicates", "repeated corners");
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    refuse({{0, 0}, {1, 0}, {nan, 1}}, "NaN corner", "finite corners");
    refuse({{0, 0}, {1, 0}, {1, inf}}, "infinite corner", "finite corners");
    u.check(convexPieces(square, nullptr).size() == 1, "error output is optional");

    // Holes: a zero-thickness vane drawn as a frame around its opening.
    const QVector<QPointF> outer{{0, -1.3}, {1.3, -1.3}, {1.3, 1.3}, {0, 1.3}};
    const QVector<QPointF> hole{{0.15, -0.6}, {0.15, 0.95}, {0.85, 0.95}, {0.85, -0.6}};
    QString error;
    const auto frame = convexPieces(outer, {hole}, &error);
    double frameArea = 0;
    bool allConvex = !frame.isEmpty();
    for (const auto &piece : frame) {
        frameArea += signedArea(piece);
        allConvex = allConvex && convex(piece);
    }
    u.check(error.isEmpty() && allConvex, "frame splits into convex counter-clockwise pieces: " + error);
    u.near(frameArea, 1.3 * 2.6 - 0.7 * 1.55, 1e-12, "frame area is outline minus hole");
    u.check(convexPieces(outer, {}, &error).size() == 1 && error.isEmpty(), "no holes keeps the simple path");
    auto refuseHoles = [&](const QVector<QVector<QPointF>> &holes, const QString &name, const QString &text) {
        QString why;
        u.check(convexPieces(outer, holes, &why).isEmpty() && why.contains(text), name + ": " + why);
    };
    refuseHoles({{{2, 0}, {3, 0}, {3, 1}, {2, 1}}}, "hole outside", "outside the outline");
    refuseHoles({{{0, 0}, {0.5, 0}, {0.5, 0.5}, {0, 0.5}}}, "hole touching the outline", "touches");
    refuseHoles({hole, {{0.2, 0}, {0.4, 0}, {0.4, 0.2}, {0.2, 0.2}}}, "nested holes", "overlap");
    refuseHoles({{{0.2, 0}, {0.4, 0.2}, {0.2, 0.2}, {0.4, 0}}}, "crossing hole", "plate hole");
}
