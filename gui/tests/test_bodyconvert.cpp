// D-259 Task 21: whole-body classification and profile extraction.
#include "unit.h"
#include "cad/bodyconvert.h"
#include "cad/meshreaders.h"
#include "cad/recognise.h"
#include "fluid/vecmath.h"
#include "fluid/generator.h"
#include "authoring/testauthorids.h"
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextStream>
#include <cmath>
using namespace Fluid;
using namespace Cad;

namespace {
QString num(double x) { return QString::number(x, 'g', 9); }
RefData vesselData()
{
    RefData d;
    QString format, error;
    auto m = readMesh(":/cad/vessel-binary.stl", {}, &format, &error);
    if (!m)
        return d;
    heal(*m, 1e-6, true);
    for (auto &p : m->v)
        p = p * 1e-3;
    d.mesh = *m;
    d.report = inspect(d.mesh);
    d.faces = recognise(d.mesh, {});
    return d;
}
// An open rectangular channel 100 x 20 x 10 mm along x, normals outward.
RefData channelData()
{
    RefData d;
    const double y = 0.01, z = 0.005;
    const Vec3 c[4] = {{0, -y, -z}, {0, y, -z}, {0, y, z}, {0, -y, z}};
    for (int end = 0; end < 2; ++end)
        for (const auto &p : c)
            d.mesh.v << p + Vec3{end * 0.1, 0, 0};
    for (int k = 0; k < 4; ++k) {
        const int a = k, b = (k + 1) % 4;
        d.mesh.t.append({a, a + 4, b + 4});
        d.mesh.t.append({a, b + 4, b});
    }
    heal(d.mesh, 1e-9, true);
    d.report = inspect(d.mesh);
    d.faces = recognise(d.mesh, {});
    return d;
}
}

UNIT_SUITE(bodyConvertVessel)
{
    const auto d = vesselData();
    u.check(d.faces.size() >= 4, "the vessel's faces are recognised: " + QString::number(d.faces.size()));
    const auto c = classify(d, {});
    u.check(c.kind == BodyClass::Axisymmetric && std::fabs(std::fabs(c.axis.z) - 1) < 1e-6 && c.fraction >= 0.98,
            "the vessel is axisymmetric about z: fraction " + num(c.fraction));
    u.check(std::hypot(c.point.x, c.point.y) < 1e-6, "the axis passes through x = y = 0");
    u.check(c.offAxis.isEmpty() || c.fraction < 1, "faces off the axis are listed");
    FitOptions options;
    options.tolerance = 0.05;
    QString why;
    const auto sketch = meridianProfile(d, c, options, &why, 1e-3);
    u.check(sketch.has_value(), "a meridian profile: " + why);
    if (!sketch)
        return;
    int lines = 0, arcs = 0, construction = 0;
    QVector<double> radii;
    for (const auto &e : sketch->entities) {
        construction += e.construction;
        if (e.construction)
            continue;
        lines += e.kind == EntityKind::Line;
        if (e.kind == EntityKind::Arc) {
            ++arcs;
            radii << e.radius;
        }
    }
    std::sort(radii.begin(), radii.end());
    u.check(sketch->plane == SketchPlane::XZ && construction == 1, "the profile lies on XZ with a construction line on the axis");
    u.check(lines == 2 && arcs == 2, QString("lid and shell lines, knuckle and dish arcs: %1 lines, %2 arcs (%3)").arg(lines).arg(arcs).arg(why));
    if (radii.size() == 2)
        u.check(std::fabs(radii[0] - 12) < 0.1 && std::fabs(radii[1] - 120) < 0.5, "arc radii 12 and 120 mm: " + num(radii[0]) + ", " + num(radii[1]));
    // Both ends of the profile are on the axis (x = 0), at the pole and the lid.
    int onAxis = 0;
    for (const auto &p : sketch->points)
        onAxis += std::fabs(p.x) < 1e-12;
    u.check(onAxis >= 4, "the profile's ends and the axis line are on x = 0: " + QString::number(onAxis));
    QString refused;
    BodyClass prism;
    prism.kind = BodyClass::Prismatic;
    u.check(!meridianProfile(d, prism, options, &refused) && refused.contains("not axisymmetric"), "a prism has no meridian: " + refused);
}

UNIT_SUITE(bodyConvertChannel)
{
    const auto d = channelData();
    u.check(d.faces.size() == 4, "four channel walls: " + QString::number(d.faces.size()));
    const auto c = classify(d, {});
    u.check(c.kind == BodyClass::Prismatic && std::fabs(std::fabs(c.axis.x) - 1) < 1e-9 && c.fraction > 0.99 && std::fabs(c.length - 0.1) < 1e-12,
            "the channel is a prism along x, 100 mm long: fraction " + num(c.fraction));
    FitOptions options;
    options.tolerance = 0.05;
    QString why;
    const auto sketch = prismSection(d, c, options, &why, 1e-3);
    u.check(sketch.has_value() && sketch->plane == SketchPlane::YZ && std::fabs(sketch->offset.toDouble() - 50) < 1e-9,
            "the section lies on YZ at mid-length 50 mm: " + why);
    if (!sketch)
        return;
    int lines = 0;
    double lo = 1e9, hi = -1e9;
    for (const auto &e : sketch->entities)
        lines += e.kind == EntityKind::Line;
    for (const auto &p : sketch->points) {
        lo = std::min(lo, p.x);
        hi = std::max(hi, p.x);
    }
    u.check(lines == 4 && std::fabs(hi - lo - 20) < 1e-6, "a 20 x 10 rectangle of four lines: " + QString::number(lines));
    QString refused;
    u.check(!prismSection(d, BodyClass{}, options, &refused), "a faces-only body has no section: " + refused);
}

// D-259 Task 22: the vessel converts into one Revolve wall in one design edit.
UNIT_SUITE(bodyConvertApply)
{
    const auto data = vesselData();
    auto d = FluidDesign::empty();
    ReferenceBody r;
    r.id = Authoring::newAuthorId();
    r.name = "vessel";
    r.source.units = "mm";
    d.references = {r};
    QString why;
    QStringList report;
    const auto after = convertBody(d, r, data, {}, &why, &report);
    u.check(after.has_value(), "the vessel converts: " + why);
    if (!after)
        return;
    u.check(after->sketches.size() == 1 && after->features.size() == 1, "one profile sketch and one feature");
    const auto &wall = after->features.last();
    u.check(wall.kind == FeatureKind::Revolve && wall.role == Role::Wall && wall.profileOpen && wall.link.reference == r.id,
            "a Revolve wall of the open profile, linked to the reference");
    u.check(after->sketches[0].source.kind == "profile" && after->sketches[0].source.reference == r.id, "the sketch records its source");
    QStringList errors;
    const auto solids = evaluate(*after, &errors);
    u.check(errors.isEmpty() && solids.size() == 1, "the wall evaluates: " + errors.join("; "));
    u.check(report.value(0).startsWith("Axisymmetric") && report.join(' ').contains("Single skin"), "report: " + report.join(" | "));
    // A chosen class needs half the area: the R 60 shell is, and the domes are left for Convert face.
    QStringList forced;
    const auto prism = convertBody(d, r, data, {{"classify", "Prismatic"}}, &why, &forced);
    u.check(prism && prism->features.last().kind == FeatureKind::Extrude && forced.join(' ').contains("not part of the wall"),
            "forcing Prismatic converts the shell and leaves the domes: " + why + forced.join(" | "));    u.check(!convertBody(d, r, data, {{"tolerance", "-1"}}, &why), "a negative tolerance is refused");
    u.check(d.sketches.isEmpty() && d.features.isEmpty(), "a refused conversion changes nothing");
}

// D-259 Task 23: deviation of the vessel STL from its converted wall.
UNIT_SUITE(bodyConvertDeviation)
{
    const auto data = vesselData();
    auto d = FluidDesign::empty();
    ReferenceBody r;
    r.id = Authoring::newAuthorId();
    r.name = "vessel";
    d.references = {r};
    QString why;
    const auto none = deviation(d, r, data);
    u.check(!none.ok && none.why.contains("Convert body"), "no deviation before Convert body: " + none.why);
    const auto after = convertBody(d, r, data, {}, &why);
    if (!after)
        return u.check(false, "convert: " + why);
    const auto dev = deviation(*after, r, data);
    const double rel = (dev.convertedVolume - dev.sourceVolume) / dev.sourceVolume;
    // The STL's 72-gon rings sit on the true circles: vertices deviate by
    // round-off; its chords hold 0.127 % less volume than the true part.
    u.check(dev.ok && dev.perVertex.size() == data.mesh.v.size() && dev.max < 5e-5,
            QString("vertex deviation %1 mm max, %2 mm RMS (limit 0.05)").arg(dev.max * 1e3, 0, 'g', 3).arg(dev.rms * 1e3, 0, 'g', 3));
    const double chords = 1 - 72 / (2 * M_PI) * std::sin(2 * M_PI / 72);
    u.check(rel > 0 && std::fabs(rel - chords) < 3e-4, QString("converted volume exceeds the STL's by its chord deficit: %1 vs %2").arg(rel, 0, 'g', 4).arg(chords, 0, 'g', 4));
}

// The GUI's default units (mm): the profile must still meet the axis exactly.
UNIT_SUITE(bodyConvertMillimetres)
{
    const auto data = vesselData();
    auto d = FluidDesign::empty();
    d.units = Units{};
    ReferenceBody r;
    r.id = Authoring::newAuthorId();
    r.name = "vessel";
    r.source.units = "mm";
    d.references = {r};
    QString why;
    const auto after = convertBody(d, r, data, {}, &why);
    u.check(after.has_value(), "the vessel converts in a millimetre design: " + why);
}

// A U-shaped trough (the wall material, 124 x 85 mm, walls 3.33 mm) extruded
// 180 mm along y: its section is no cavity a Tube wall can hold, so Convert
// body makes a solid Extrude wall. A cap on its floor wets it; a drop that
// touches nothing is warned about, so an unused converted wall is not silent.
UNIT_SUITE(bodyConvertTrough)
{
    const double W = 0.124, H = 0.085, t = 0.00333, L = 0.18;
    const QVector<QPointF> u2{{0, 0}, {W, 0}, {W, H}, {W - t, H}, {W - t, t}, {t, t}, {t, H}, {0, H}};
    RefData d;
    for (int end = 0; end < 2; ++end)
        for (const auto &q : u2)
            d.mesh.v << Vec3{q.x(), end * L, q.y()};
    const int n = u2.size();
    for (int k = 0; k < n; ++k) {
        const int a = k, b = (k + 1) % n;
        d.mesh.t.append({a, b, b + n});
        d.mesh.t.append({a, b + n, a + n});
    }
    // Caps: bottom, right and left quads share their diagonals, no T-junctions.
    for (const auto &q : QVector<std::array<int, 4>>{{0, 1, 4, 5}, {1, 2, 3, 4}, {0, 5, 6, 7}})
        for (int end = 0; end < 2; ++end) {
            const int o = end * n;
            d.mesh.t.append({q[0] + o, q[1] + o, q[2] + o});
            d.mesh.t.append({q[0] + o, q[2] + o, q[3] + o});
        }
    heal(d.mesh, 1e-9, true);
    d.report = inspect(d.mesh);
    d.faces = recognise(d.mesh, {});
    const auto shape = classify(d, {});
    u.check(d.faces.size() == 10 && shape.kind == BodyClass::Prismatic, QString("ten plane faces, a prism: %1 faces, prism %2").arg(d.faces.size()).arg(shape.prismFraction));
    auto design = FluidDesign::empty();
    ReferenceBody r;
    r.id = Authoring::newAuthorId();
    r.name = "trough";
    design.references = {r};
    QString why;
    QStringList report;
    const auto after = convertBody(design, r, d, {{"classify", "Prismatic"}}, &why, &report);
    u.check(after.has_value(), "the trough converts: " + why);
    if (!after)
        return;
    const auto &wall = after->features.last();
    u.check(wall.kind == FeatureKind::Extrude && wall.role == Role::Wall && wall.dims.value("tube") != "inside" && report.join(' ').contains("Solid wall"),
            "a solid Extrude wall, said in the report: " + report.join(" | "));
    // The floor's top face is the plane z = t.
    auto cap = *after;
    Feature c;
    c.id = Authoring::newAuthorId();
    c.name = "Cap";
    c.kind = FeatureKind::SphericalCap;
    c.fluid = cap.fluids.value(1).id;
    c.dims = {{"base_radius", "0.01"}, {"height", "0.005"}};
    c.origin = {"0.06", "0.09", QString::number(t, 'g', 17)};
    cap.features << c;
    const auto wetted = generate(cap);
    u.check(wetted.errors.isEmpty() && !wetted.warnings.join(' ').contains("does not touch") && wetted.model.constraints.size() >= 1,
            "a cap on the floor wets the converted wall: " + wetted.errors.join("; ") + " / " + wetted.warnings.join("; "));
    auto free = *after;
    c.kind = FeatureKind::Sphere;
    c.name = "Drop";
    c.dims = {{"radius", "0.005"}};
    c.origin = {"0.06", "0.09", "0.05"};
    free.features << c;
    const auto floating = generate(free);
    u.check(floating.warnings.join(' ').contains("the liquid Drop does not touch Converted wall"), "a drop touching no wall is warned about: " + floating.warnings.join("; "));
}

// FIX-005: Fill tank fills the converted vessel (a Revolve wall). The fill
// follows the wall's own profile, so the volume between two heights in the
// R 60 shell is pi R^2 dh, and generation wets the dish, the R 12 knuckle
// (a torus, through its profile) and the shell with no untouched wall.
// Engine half (with EVOLVER_CAD_GATE_CLI set to the CLI), without gravity:
// in the shell at 90 degrees the level disk at the fill height is the exact
// solution (energy pi R^2); on the knuckle the start volume and the torus's
// wetted-area integral are checked against the analytic zone area.
UNIT_SUITE(bodyConvertFill)
{
    Authoring::ScopedTestAuthorIds ids;
    const auto data = vesselData();
    auto d = FluidDesign::empty();
    d.units = Units{};
    d.gravity.enabled = false;
    d.mesh.targetLength = "8";
    d.features.clear();
    ReferenceBody r;
    r.id = Authoring::newAuthorId();
    r.name = "vessel";
    r.source.units = "mm";
    d.references = {r};
    QString why;
    const auto converted = convertBody(d, r, data, {}, &why);
    u.check(converted.has_value(), "the vessel converts: " + why);
    if (!converted)
        return;
    const auto wall = converted->features.last();
    const Id water = converted->fluids.value(1).id;
    QStringList errors;
    const auto walls = evaluate(*converted, &errors);
    // The shell and the knuckle: heights along z, measured from the dish's pole.
    double low = INFINITY, shell[2] = {INFINITY, -INFINITY}, knuckle[2] = {INFINITY, -INFINITY}, radius = 0;
    Face torus;
    for (const auto &face : walls.value(0).faces)
        for (const auto &loop : face.loops)
            for (const auto &p : loop.points) {
                low = std::min(low, p.z);
                double *range = face.surface.type == SurfaceType::Cylinder ? shell : face.surface.type == SurfaceType::Torus ? knuckle : nullptr;
                if (range) {
                    range[0] = std::min(range[0], p.z);
                    range[1] = std::max(range[1], p.z);
                }
                if (face.surface.type == SurfaceType::Cylinder)
                    radius = face.surface.radius;
                if (face.surface.type == SurfaceType::Torus)
                    torus = face;
            }
    u.check(std::fabs(radius - 0.06) < 1e-6 && knuckle[1] > knuckle[0] && std::fabs(shell[0] - knuckle[1]) < 1e-9,
            "the wall is a cylinder R 60 shell over a torus knuckle (no near-degenerate cone): R " + num(radius));
    auto text = [](double x) { return QString::number(x, 'g', 17); };
    auto fillAt = [&](const FluidDesign &design, double z, QString *reason) {
        return tankFill(design, wall.id, water, text((z - low) * 1e3), false, reason);
    };
    auto volumeAt = [&](double z) -> double {
        QString reason;
        const auto fill = fillAt(*converted, z, &reason);
        if (!fill)
            return NAN;
        auto filled = *converted;
        filled.features << *fill;
        QStringList fillErrors;
        for (const auto &s : evaluate(filled, &fillErrors))
            if (s.feature == fill->id)
                return fillErrors.isEmpty() ? s.volume : NAN;
        return NAN;
    };
    const double z1 = shell[0] + 0.3 * (shell[1] - shell[0]), z2 = shell[0] + 0.6 * (shell[1] - shell[0]);
    const double dv = volumeAt(z2) - volumeAt(z1), expected = M_PI * radius * radius * (z2 - z1);
    u.check(std::fabs(dv - expected) <= 1e-12 * expected, "fill volume between two shell heights is pi R^2 dh: " + num(dv) + " vs " + num(expected));
    // The knuckle's inclination at height z: the angle through the liquid
    // between the level surface (toward the axis) and the wall going down.
    const double zk = (knuckle[0] + knuckle[1]) / 2;
    const double dz = zk - torus.surface.point.z, dr = std::sqrt(torus.surface.minor * torus.surface.minor - dz * dz);
    const double knuckleAngle = std::atan2(dr, -dz) * 180 / M_PI;   // cos = (-1, 0) . (dz, -dr) / r
    struct Case { QString tag; double z, theta; };
    const QVector<Case> cases{{"shell", z1, 90}, {"knuckle", zk, knuckleAngle}};
    const QString cli = qEnvironmentVariable("EVOLVER_CAD_GATE_CLI");
    for (const auto &c : cases) {
        auto design = *converted;
        design.angles = {{water, wall.id, text(c.theta)}};
        QString reason;
        const auto fill = fillAt(design, c.z, &reason);
        u.check(fill.has_value() && fill->kind == FeatureKind::Revolve && fill->role == Role::Liquid && fill->dims.value("fill_of") == wall.id,
                c.tag + ": Fill tank makes a Revolve liquid that follows the wall: " + reason);
        if (!fill)
            continue;
        design.features << *fill;
        const auto study = generate(design);
        u.check(study.errors.isEmpty(), c.tag + ": the fill generates: " + study.errors.join("; "));
        bool untouched = false;
        for (const auto &w : study.warnings)
            untouched |= w.contains("does not touch");
        u.check(!untouched && !study.reportWalls.isEmpty(), c.tag + ": the fill wets the converted wall: " + study.warnings.join("; "));
        if (!study.errors.isEmpty())
            continue;
        if (cli.isEmpty()) {
            QTextStream(stdout) << "NOT RUN bodyConvertFill " << c.tag << " engine half: set EVOLVER_CAD_GATE_CLI\n";
            continue;
        }
        QTemporaryDir dir;
        QFile fe(dir.filePath(c.tag + ".fe"));
        fe.open(QIODevice::WriteOnly);
        fe.write(emitDatafile(study));
        fe.close();
        // Engine: the start volume (the contact line is a polygon, so to the
        // mesh's chord error), then g 400, a refinement and g 400. The
        // printed wetted area is the knuckle torus's contact-line integral.
        QString area, label = "1";
        for (const auto &w : study.reportWalls)
            if (w.face.surface.type == SurfaceType::Torus)
                area = w.area, label = w.label;
        const QString wetted = area.isEmpty() ? QString("0") : area + ".value";
        QByteArray commands = "printf \"START %.17g %.17g\\n\", body[1].volume, body[1].target\n";
        for (int level = 0; level < 2; ++level)
            commands += QString("%1g 400\nprintf \"GATE %2 %.17g %.17g %.17g %.17g %.17g\\n\", min(vertex, z), max(vertex, z), body[1].volume - body[1].target, total_energy, %3\n")
                            .arg(level ? "r\n" : "").arg(level).arg(wetted).toUtf8();
        commands += QString("printf \"RIM %.17g %.17g\\n\", min(vertex where on_constraint %1, z), max(vertex where on_constraint %1, z)\nq\nq\n").arg(label).toUtf8();
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(cli, {"-x", fe.fileName()});
        p.write(commands);
        p.closeWriteChannel();
        p.waitForFinished(900000);
        const QString log = QString::fromLocal8Bit(p.readAll());
        const double L = study.scales.L0, level = c.z / L, size = radius / L;
        const auto start = QRegularExpression("START ([-+0-9.eE]+) ([-+0-9.eE]+)").match(log);
        const double startError = start.hasMatch() ? std::fabs(start.captured(1).toDouble() / start.captured(2).toDouble() - 1) : 1;
        u.check(start.hasMatch() && startError <= 1e-3, c.tag + ": the start volume matches the fill to the mesh's chord error: " + num(startError));
        struct Row { double zmin, zmax, dv, energy, area; };
        QVector<Row> rows;
        for (auto it = QRegularExpression("GATE [0-9] ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+)").globalMatch(log); it.hasNext();) {
            const auto m = it.next();
            rows << Row{m.captured(1).toDouble(), m.captured(2).toDouble(), m.captured(3).toDouble(), m.captured(4).toDouble(), m.captured(5).toDouble()};
        }
        u.check(rows.size() == 2 && std::fabs(rows[0].dv) <= 1e-9 && std::fabs(rows[1].dv) <= 1e-9,
                c.tag + ": two meshes evolve at the target volume" + (rows.size() == 2 ? QString() : "\n" + log.right(800)));
        if (rows.size() != 2)
            continue;
        if (c.tag == "shell") {
            // Known solution: a level disk at the fill height, energy pi R^2.
            QStringList shown;
            bool level_ = true;
            for (const auto &row : rows) {
                const double e = std::max(std::fabs(row.zmin - level), std::fabs(row.zmax - level)) / size;
                const double de = std::fabs(row.energy / (M_PI * size * size) - 1);
                shown << num(e) + " / " + num(de);
                level_ &= e <= 1e-3 && de <= 2e-3;
            }
            u.check(level_, "shell: the free surface is level at the fill height, energy pi R^2 (error / R, energy error per mesh: " + shown.join(", ") + ")");
        } else {
            // The knuckle torus's wetted area against the analytic zone area
            // from the dish seam to the contact line, at the start height and
            // after evolving (the level surface is not a stable minimum here:
            // the meniscus climbs the flaring knuckle at lower energy).
            const auto zone = [&](double zTop) {
                const double rc = torus.surface.radius, rm = torus.surface.minor, zc = torus.surface.point.z;
                const double a = std::asin((knuckle[0] - zc) / rm), b = std::asin((zTop - zc) / rm);
                return 2 * M_PI * rm * (rc * (b - a) + rm * (std::sin(b) - std::sin(a))) / (L * L);
            };
            const auto rim = QRegularExpression("RIM ([-+0-9.eE]+) ([-+0-9.eE]+)").match(log);
            const double rimLow = rim.captured(1).toDouble() * L, rimHigh = rim.captured(2).toDouble() * L;
            const double after = zone((rimLow + rimHigh) / 2);
            const auto startArea = [&] {
                QProcess q;
                q.setProcessChannelMode(QProcess::MergedChannels);
                q.start(cli, {"-x", fe.fileName()});
                q.write(QString("printf \"AREA %.17g\\n\", %1\nq\nq\n").arg(wetted).toUtf8());
                q.closeWriteChannel();
                q.waitForFinished(300000);
                return QRegularExpression("AREA ([-+0-9.eE]+)").match(QString::fromLocal8Bit(q.readAll())).captured(1).toDouble();
            }();
            u.check(!area.isEmpty() && std::fabs(startArea / zone(c.z) - 1) <= 1e-5,
                    "knuckle: the torus wetted area at the start is the zone area: " + num(startArea) + " vs " + num(zone(c.z)));
            u.check(rim.hasMatch() && rimHigh - rimLow <= 1e-6 * radius && std::fabs(rows[1].area / after - 1) <= 1e-5,
                    "knuckle: after evolving the contact line stays a level circle and its wetted area is the zone area: " + num(rows[1].area) + " vs " + num(after));
        }
    }
    // Refusals: a full fill, a height on a profile corner, a part Revolve.
    QString full, corner, partialWhy;
    const bool fullFill = tankFill(*converted, wall.id, water, "1", true, &full).has_value();
    u.check(!fullFill && full.contains("strictly between"), "a full fill is refused: " + full);
    const bool cornerFill = fillAt(*converted, shell[0], &corner).has_value();
    u.check(!cornerFill && corner.contains("corner"), "a fill height on a profile corner is refused: " + corner);
    auto partial = *converted;
    partial.features.last().revolveDegrees = "180";
    const bool partialFill = tankFill(partial, wall.id, water, "0.5", true, &partialWhy).has_value();
    u.check(!partialFill && partialWhy.contains("Revolve wall"), "a part Revolve wall is no tank: " + partialWhy);
}
