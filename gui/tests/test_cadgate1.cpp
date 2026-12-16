// D-259 gate G-CAD1 (plan 6), mesh half: the Cylindrical tank template's
// wall is written as an STL, imported (read, heal, recognise), every face is
// converted to a Patch wall by the scripted conversion below, and the design
// is generated. The constraint blocks must match the template's after
// numeric normalisation (1e-9 relative). With EVOLVER_CAD_GATE_CLI set to a
// Surface Evolver CLI, both datafiles run "g 200" and the total energy and
// body volumes must agree within 1e-8 relative; the fixtures, commands and
// transcripts go to a folder per tank under EVOLVER_CAD_GATE_DIR
// (default: a temporary folder). A hemispherical Domed tank runs the import
// half only (see cadGate1DomedTank).
#include "unit.h"
#include "cad/importjob.h"
#include "cad/meshreaders.h"
#include "cad/recognise.h"
#include "fluid/constraintrole.h"
#include "fluid/generator.h"
#include "fluid/geometry.h"
#include "fluid/templates.h"
#include "fluid/units.h"
#include "fluid/vecmath.h"
#include "authoring/testauthorids.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextStream>
#include <cmath>
#include <functional>
using namespace Fluid;

namespace {
QString num(double x) { return QString::number(x, 'g', 17); }

// The tank wall as triangles, outward out of the wall material, in design units.
QVector<std::array<Vec3, 3>> wallTriangles(const Solid &wall, double perUnit)
{
    QVector<std::array<Vec3, 3>> out;
    const auto add = [&](Vec3 a, Vec3 b, Vec3 c, const Vec3 &outward) {
        if (dot(cross(b - a, c - a), outward) < 0)
            std::swap(b, c);
        out.append({a * (1 / perUnit), b * (1 / perUnit), c * (1 / perUnit)});
    };
    for (const auto &f : wall.faces) {
        const auto &l0 = f.loops[0].points;
        if (f.surface.type == SurfaceType::Plane && f.loops.size() == 1) {
            Vec3 centre;
            for (const auto &p : l0)
                centre = centre + p;
            centre = centre * (1.0 / l0.size());
            for (int i = 0; i < l0.size(); ++i)
                add(centre, l0[i], l0[(i + 1) % l0.size()], f.outward);
            continue;
        }
        if (f.surface.type == SurfaceType::Sphere && f.loops.size() == 1) {
            // Hemispherical dome: rings from the rim circle (through the centre) to the pole.
            const Vec3 c = f.surface.point, a = f.surface.axis;
            const double r = f.surface.radius;
            const int rings = 24;
            QVector<QVector<Vec3>> ring(rings + 1);
            for (int k = 0; k <= rings; ++k) {
                const double phi = 0.5 * M_PI * k / rings;
                for (const auto &p : l0)
                    ring[k] << (k == rings ? c + a * r : c + unit(p - c) * (r * std::cos(phi)) + a * (r * std::sin(phi)));
                if (k == 0)
                    ring[0] = l0;
            }
            const auto out = [&](const Vec3 &m) { return unit(m - c) * (f.outwardAway ? 1 : -1); };
            for (int k = 0; k < rings; ++k)
                for (int i = 0; i < l0.size(); ++i) {
                    const int j = (i + 1) % l0.size();
                    add(ring[k][i], ring[k][j], ring[k + 1][j], out((ring[k][i] + ring[k][j] + ring[k + 1][j]) * (1.0 / 3)));
                    if (k + 1 < rings)
                        add(ring[k][i], ring[k + 1][j], ring[k + 1][i], out((ring[k][i] + ring[k + 1][j] + ring[k + 1][i]) * (1.0 / 3)));
                }
            continue;
        }
        // Annulus or cylinder side: a strip between two 64-point circles at the same angles.
        auto l1 = f.loops[1].points;
        const auto angle = [&](const Vec3 &p) { const auto c = surfaceChart(Surface{SurfaceType::Cylinder, f.surface.point, wall.faces[1].surface.axis, 1, 0, 0, 0, {}, {}}, p); return c.u; };
        // Match each point of loop 0 with the point of loop 1 at the same angle.
        QVector<Vec3> matched;
        for (const auto &p : l0) {
            int best = 0;
            for (int j = 1; j < l1.size(); ++j)
                if (std::fabs(std::remainder(angle(l1[j]) - angle(p), 2 * M_PI)) < std::fabs(std::remainder(angle(l1[best]) - angle(p), 2 * M_PI)))
                    best = j;
            matched << l1[best];
        }
        for (int i = 0; i < l0.size(); ++i) {
            const int j = (i + 1) % l0.size();
            const Vec3 mid = (l0[i] + l0[j] + matched[i] + matched[j]) * 0.25;
            Vec3 outward = f.outward;
            if (f.surface.type == SurfaceType::Cylinder) {
                const Vec3 y = mid - f.surface.point;
                outward = unit(y - f.surface.axis * dot(y, f.surface.axis)) * (f.outwardAway ? 1 : -1);
            }
            add(l0[i], l0[j], matched[j], outward);
            add(l0[i], matched[j], matched[i], outward);
        }
    }
    return out;
}

// ASCII STL with 17 significant digits: the reader parses doubles, so the
// vertices keep the template's own values (binary STL would round to float).
QByteArray asciiStl(const QVector<std::array<Vec3, 3>> &triangles)
{
    QByteArray out = "solid G-CAD1 tank wall\n";
    const auto v = [](const Vec3 &p) { return (num(p.x) + " " + num(p.y) + " " + num(p.z)).toUtf8(); };
    for (const auto &t : triangles) {
        out += "facet normal " + v(unit(cross(t[1] - t[0], t[2] - t[0]))) + "\n outer loop\n";
        for (const auto &p : t)
            out += "  vertex " + v(p) + "\n";
        out += " endloop\nendfacet\n";
    }
    return out + "endsolid G-CAD1 tank wall\n";
}

// Scripted Convert face: a recognised face becomes a Patch wall in design
// units, with the canonical axis (largest component positive, so a converted
// wall and a primitive wall agree), the axis point nearest the origin, and
// loops that are circles stored as full-circle arcs snapped onto the circle.
Feature convert(const Cad::RefFace &face, const Cad::TriMesh &mesh, double perUnit, const QString &name)
{
    Feature f;
    f.id = Authoring::newAuthorId();
    f.name = name;
    f.kind = FeatureKind::Patch;
    f.role = Role::Wall;
    Surface s = face.surface;
    const char *kinds[] = {"plane", "cylinder", "sphere", "cone", "torus"};
    const int index = s.type == SurfaceType::Plane ? 0 : s.type == SurfaceType::Cylinder ? 1 : s.type == SurfaceType::Sphere ? 2
                    : s.type == SurfaceType::Cone ? 3 : 4;
    f.dims["surface"] = kinds[index];
    if (s.type == SurfaceType::Cylinder || s.type == SurfaceType::Torus) {
        const double lead = std::fabs(s.axis.x) >= std::max(std::fabs(s.axis.y), std::fabs(s.axis.z)) ? s.axis.x
                          : std::fabs(s.axis.y) >= std::fabs(s.axis.z) ? s.axis.y : s.axis.z;
        if (lead < 0)
            s.axis = s.axis * -1;
    }
    // Newell normal of a loop: the plane of a rim circle.
    const auto loopNormal = [](const QVector<Vec3> &l) {
        Vec3 n;
        for (int i = 0; i < l.size(); ++i) {
            const Vec3 &a = l[i], &b = l[(i + 1) % l.size()];
            n = n + Vec3{(a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y)};
        }
        return unit(n);
    };
    if (s.type == SurfaceType::Sphere && !face.loops.isEmpty()) {
        // A dome's axis is its rim's normal, pointing from the rim to the cap.
        s.axis = loopNormal(face.loops[0].points);
        Vec3 rim, cap;
        for (const auto &p : face.loops[0].points) rim = rim + p;
        rim = rim * (1.0 / face.loops[0].points.size());
        int n = 0;
        for (int t : face.triangles)
            for (int k : mesh.t[t]) { cap = cap + mesh.v[k]; ++n; }
        if (n && dot(cap * (1.0 / n) - rim, s.axis) < 0)
            s.axis = s.axis * -1;
    }
    if (s.type == SurfaceType::Cylinder)
        s.point = s.point - s.axis * dot(s.point, s.axis);
    if (s.type == SurfaceType::Plane)
        s.point = s.axis * dot(s.point, s.axis);
    const auto put = [&](const char *key, double v) { f.dims[key] = num(v); };
    put("px", s.point.x / perUnit); put("py", s.point.y / perUnit); put("pz", s.point.z / perUnit);
    put("ax", s.axis.x); put("ay", s.axis.y); put("az", s.axis.z);
    if (s.radius > 0) put("radius", s.radius / perUnit);
    if (s.minor > 0) put("minor", s.minor / perUnit);
    for (const auto &loop : face.loops) {
        // Circle about the loop's centroid, in the loop's own plane.
        const Vec3 axis = s.type == SurfaceType::Plane || s.type == SurfaceType::Cylinder ? s.axis : loopNormal(loop.points);
        Vec3 centre;
        for (const auto &p : loop.points)
            centre = centre + p;
        centre = centre * (1.0 / loop.points.size());
        double radius = 0, spread = 0;
        for (const auto &p : loop.points) {
            const Vec3 y = p - centre;
            radius += norm(y - axis * dot(y, axis));
        }
        radius /= loop.points.size();
        for (const auto &p : loop.points) {
            const Vec3 y = p - centre;
            spread = std::max({spread, std::fabs(norm(y - axis * dot(y, axis)) - radius), std::fabs(dot(y, axis))});
        }
        const bool circle = loop.points.size() >= 8 && spread <= 1e-9 * std::max(radius, 1e-12);
        PatchLoop out;
        for (const auto &p : loop.points) {
            Vec3 q = p;
            if (circle) {
                const Vec3 y = p - centre;
                q = centre + unit(y - axis * dot(y, axis)) * radius;
            }
            out.points << Vec3Expr{num(q.x / perUnit), num(q.y / perUnit), num(q.z / perUnit)};
            out.kinds << (circle ? 1 : 0);
        }
        f.loops << out;
    }
    return f;
}

QStringList constraintBlocks(const QByteArray &datafile)
{
    QStringList out;
    bool inside = false;
    for (QString line : QString::fromUtf8(datafile).split('\n')) {
        line.remove(QRegularExpression("\\s*//.*$"));
        if (line.startsWith("constraint "))
            inside = true;
        else if (!line.startsWith(' '))
            inside = false;
        if (inside)
            out << line;
    }
    return out;
}

// Equal after replacing every number by a placeholder, with the numbers equal within 1e-9 relative.
bool sameNormalised(const QString &a, const QString &b, QString *why)
{
    static const QRegularExpression number("[-+]?(?:\\d+\\.?\\d*|\\.\\d+)(?:[eE][-+]?\\d+)?");
    QString ta = a, tb = b;
    ta.replace(number, "#");
    tb.replace(number, "#");
    if (ta != tb) {
        *why = "text differs: " + a.left(160) + " / " + b.left(160);
        return false;
    }
    auto ia = number.globalMatch(a), ib = number.globalMatch(b);
    while (ia.hasNext() && ib.hasNext()) {
        const double x = ia.next().captured().toDouble(), y = ib.next().captured().toDouble();
        if (std::fabs(x - y) > 1e-9 * std::max({1.0, std::fabs(x), std::fabs(y)})) {
            *why = QString("number %1 vs %2 in: %3").arg(num(x), num(y), a.left(160));
            return false;
        }
    }
    return true;
}

QMap<QString, double> runCli(const QString &cli, const QDir &dir, const QString &name, const QByteArray &model, QString *log)
{
    QMap<QString, double> out;
    QFile fe(dir.filePath(name + ".fe"));
    if (!fe.open(QIODevice::WriteOnly) || fe.write(model) != model.size())
        return out;
    fe.close();
    const QByteArray commands = "g 200\nprintf \"GATE ENERGY %.17g\\n\", total_energy\n"
                                "foreach body bb do printf \"GATE VOLUME %d %.17g\\n\", bb.id, bb.volume\nq\nq\n";
    QFile cmd(dir.filePath(name + ".cmd"));
    cmd.open(QIODevice::WriteOnly);
    cmd.write(commands);
    cmd.close();
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.setStandardInputFile(cmd.fileName());
    p.start(cli, {"-x", fe.fileName()});
    p.waitForFinished(600000);
    const QByteArray text = p.readAll();
    QFile logFile(dir.filePath(name + ".log"));
    logFile.open(QIODevice::WriteOnly);
    logFile.write(text);
    *log = QString::fromLocal8Bit(text);
    QRegularExpression energy("GATE ENERGY (\\S+)"), volume("GATE VOLUME (\\d+) (\\S+)");
    if (auto m = energy.match(*log); m.hasMatch())
        out["energy"] = m.captured(1).toDouble();
    for (auto it = volume.globalMatch(*log); it.hasNext();) {
        const auto m = it.next();
        out["volume " + m.captured(1)] = m.captured(2).toDouble();
    }
    return out;
}
}

struct GateCase {
    QString tag;
    std::function<std::optional<FluidDesign>(QString *)> load;
    FeatureKind kind;
    int planes, cylinders, spheres;
    bool generate = true;   // false: import, recognise and convert only
    bool step = false;      // the wall through evolver-cadimport as STEP (exact faces)
};

void runGate(Unit &u, const GateCase &g)
{
    Authoring::ScopedTestAuthorIds ids;
    QString why;
    auto design = g.load(&why);
    u.check(design.has_value(), g.tag + ": design loads: " + why);
    if (!design)
        return;
    int tank = -1;
    for (int i = 0; i < design->features.size(); ++i)
        if (design->features[i].kind == g.kind)
            tank = i;
    QStringList errors;
    const auto solids = evaluate(*design, &errors);
    const Solid *wall = nullptr;
    for (const auto &s : solids)
        if (tank >= 0 && s.feature == design->features[tank].id)
            wall = &s;
    u.check(wall != nullptr, g.tag + ": template wall evaluates");
    if (!wall)
        return;
    const double perUnit = toSI(Quantity::Length, effectiveUnits(design->units).length, 1);

    // Write the wall as an ASCII STL in design units and import it as the dialog does.
    QTemporaryDir scratch;
    const QString gateDir = (g.generate ? qEnvironmentVariable("EVOLVER_CAD_GATE_DIR", scratch.path()) : scratch.path()) + "/" + g.tag;
    QDir().mkpath(gateDir);
    const QDir dir(gateDir);
    std::optional<Cad::TriMesh> mesh;
    QVector<Cad::RefFace> faces;
    if (g.step) {
        // STEP half: the helper writes the wall as an exact B-rep cup and imports it.
        const QString helper = QDir(QCoreApplication::applicationDirPath()).filePath("evolver-cadimport.exe");
        if (!QFile::exists(helper)) {
            QTextStream(stdout) << "NOT RUN G-CAD1 " << g.tag << ": evolver-cadimport is not beside the unit executable\n";
            return;
        }
        QVector<const Face *> cylinders, planes;
        for (const auto &f : wall->faces)
            (f.surface.type == SurfaceType::Cylinder ? cylinders : planes) << &f;
        u.check(cylinders.size() == 2 && planes.size() == 3, g.tag + ": the wall is a cup (2 cylinders, 3 planes)");
        if (cylinders.size() != 2 || planes.size() != 3)
            return;
        if (cylinders[0]->surface.radius > cylinders[1]->surface.radius)
            std::swap(cylinders[0], cylinders[1]);
        const Vec3 a = unit(cylinders[1]->surface.axis), p0 = cylinders[1]->surface.point;
        QVector<double> s;
        for (const auto *f : planes) {
            Vec3 c;
            for (const auto &q : f->loops[0].points)
                c = c + q;
            s << dot(c * (1.0 / f->loops[0].points.size()) - p0, a);
        }
        std::sort(s.begin(), s.end());
        // The open end is the ring plane, farther from the floor than the outer bottom.
        const bool up = std::fabs(s[2] - s[1]) < std::fabs(s[1] - s[0]) ? false : true;
        const double bottom = up ? s[0] : s[2], floorAt = s[1], top = up ? s[2] : s[0];
        const Vec3 axis = a * (up ? 1 : -1), base = p0 + a * bottom;
        const QString step = dir.filePath(g.tag + "-wall.step");
        const auto mm = [](double si) { return QString::number(si * 1e3, 'g', 17); };
        QProcess make;
        make.setStandardOutputFile(QProcess::nullDevice());
        make.start(helper, {"--make-cup", step, mm(base.x), mm(base.y), mm(base.z), QString::number(axis.x, 'g', 17), QString::number(axis.y, 'g', 17),
                            QString::number(axis.z, 'g', 17), mm(cylinders[0]->surface.radius), mm(cylinders[1]->surface.radius),
                            mm(std::fabs(top - bottom)), mm(std::fabs(floorAt - bottom))});
        u.check(make.waitForFinished(120000) && make.exitCode() == 0, g.tag + ": the helper writes the wall as STEP");
        Cad::ImportJob::Request request;
        request.path = step;
        request.heal = true;
        const auto data = Cad::importWithHelper(helper, {}, request, 120000, {}, {}, &why);
        u.check(data.has_value(), g.tag + ": the wall STEP imports: " + why);
        if (!data)
            return;
        bool exact = true;
        for (const auto &f : data->faces)
            exact = exact && f.exact && f.residual == 0;
        u.check(exact && data->report.watertight, g.tag + ": every STEP face is exact and the mesh is closed");
        mesh = data->mesh;
        faces = data->faces;
    } else {
        const QString stl = dir.filePath(g.tag + "-wall.stl");
        {
            QFile f(stl);
            u.check(f.open(QIODevice::WriteOnly) && f.write(asciiStl(wallTriangles(*wall, perUnit))) > 84, "wall STL written");
        }
        QString format;
        mesh = Cad::readMesh(stl, {}, &format, &why);
        u.check(mesh.has_value() && format == "stl", "wall STL reads: " + why);
        if (!mesh)
            return;
        const auto report = Cad::heal(*mesh, 1e-9, true);
        u.check(report.watertight && report.components == 1, "wall mesh is one closed body");
        for (auto &p : mesh->v)
            p = p * perUnit;
        faces = Cad::recognise(*mesh, {});
    }
    int planes = 0, cylinders = 0, spheres = 0;
    for (const auto &f : faces) {
        planes += f.surface.type == SurfaceType::Plane;
        cylinders += f.surface.type == SurfaceType::Cylinder;
        spheres += f.surface.type == SurfaceType::Sphere;
    }
    u.check(faces.size() == wall->faces.size() && planes == g.planes && cylinders == g.cylinders && spheres == g.spheres,
            QString("%1: %2 faces recognised: %3 planes, %4 cylinders, %5 spheres").arg(g.tag).arg(faces.size()).arg(planes).arg(cylinders).arg(spheres));

    // Convert every face; the inner floor and shell keep the template's order and names.
    const auto &tankFeature = design->features[tank];
    const auto matches = [&](const Cad::RefFace &r, const Face &f) {
        if (r.surface.type != f.surface.type)
            return false;
        for (const auto &l : r.loops)
            for (const auto &p : l.points)
                if (!onFaceSurface(p, f, 1e-6))
                    return false;
        // Exact STEP faces: no two wall faces share a surface, and the B-rep
        // mesh samples the circles differently, so the surface decides.
        if (g.step)
            return f.surface.type == SurfaceType::Plane ? r.loops.size() == f.loops.size() : std::fabs(r.surface.radius - f.surface.radius) < 1e-9;
        if (f.surface.type == SurfaceType::Plane) {
            Vec3 c;
            for (const auto &p : r.loops[0].points) c = c + p;
            c = c * (1.0 / r.loops[0].points.size());
            Vec3 d;
            for (const auto &p : f.loops[0].points) d = d + p;
            d = d * (1.0 / f.loops[0].points.size());
            return norm(c - d) < 1e-6 && r.loops.size() == f.loops.size();
        }
        // Recognition does not promise the template's loop order (the outer
        // shell's rims swap once rotations are exact, FIX-008), so every
        // template rim must have a recognised rim at the same centre.
        if (std::fabs(r.surface.radius - f.surface.radius) >= 1e-6 || r.loops.size() != f.loops.size())
            return false;
        const auto centre = [](const auto &l) { Vec3 c; for (const auto &p : l.points) c = c + p; return c * (1.0 / l.points.size()); };
        for (const auto &fl : f.loops) {
            bool found = false;
            for (const auto &rl : r.loops)
                found = found || norm(centre(rl) - centre(fl)) < 1e-6;
            if (!found)
                return false;
        }
        return true;
    };
    QVector<Feature> patches(wall->faces.size());
    for (int i = 0; i < wall->faces.size(); ++i)
        for (const auto &r : faces)
            if (matches(r, wall->faces[i])) {
                patches[i] = convert(r, *mesh, perUnit, i == 0 ? tankFeature.name : tankFeature.name + "_" + QString::number(i));
                patches[i].convex = tankFeature.convex;
            }
    bool all = true;
    for (const auto &p : patches)
        all &= p.kind == FeatureKind::Patch;
    u.check(all, g.tag + ": every template wall face has its recognised face");
    if (!all)
        return;
    auto converted = *design;
    converted.features.removeAt(tank);
    for (int i = patches.size() - 1; i >= 0; --i)
        converted.features.insert(tank, patches[i]);
    QVector<ContactAngle> angles;
    for (const auto &c : design->angles) {
        if (c.wall != tankFeature.id) {
            angles << c;
            continue;
        }
        for (const auto &p : patches)
            angles << ContactAngle{c.fluid, p.id, c.degrees};
    }
    converted.angles = angles;
    if (!g.generate) {
        QTextStream(stdout) << "NOT RUN G-CAD1 " << g.tag << " generation: the converted faces cannot reproduce this wall's whole-tank containment path\n";
        return;
    }
    const auto plain = generate(*design), patched = generate(converted);
    u.check(plain.errors.isEmpty() && patched.errors.isEmpty(), "both generate: " + plain.errors.join("; ") + " / " + patched.errors.join("; "));
    const auto plainBytes = emitDatafile(plain), patchedBytes = emitDatafile(patched);
    const auto a = constraintBlocks(plainBytes), b = constraintBlocks(patchedBytes);
    bool same = !a.isEmpty() && a.size() == b.size();
    QString detail = QString("%1 vs %2 lines").arg(a.size()).arg(b.size());
    for (int i = 0; same && i < a.size(); ++i)
        same = sameNormalised(a[i], b[i], &detail);
    u.check(same, g.tag + ": converted walls write the template's constraint blocks (1e-9 relative): " + detail);

    const QString cli = qEnvironmentVariable("EVOLVER_CAD_GATE_CLI");
    if (cli.isEmpty()) {
        QTextStream(stdout) << "NOT RUN G-CAD1 " << g.tag << " engine half: set EVOLVER_CAD_GATE_CLI\n";
        return;
    }
    // Both datafiles get the same normalisation: a coordinate coefficient
    // below 1e-15 in a constraint formula line is written as 0. The template's cylinder
    // writes cos(90 degrees) = 6.1e-17 where the converted face writes 0, and
    // this symmetric start is unstable under g 200, so that round-off alone
    // moves the energy by 0.2 percent (the raw run is kept as evidence).
    auto clean = [](const QByteArray &text) {
        static const QRegularExpression term("([-+]?)([0-9][0-9.]*(?:[eE][-+]?[0-9]+)?)\\*([xyz])");
        QStringList lines = QString::fromUtf8(text).split('\n');
        for (auto &line : lines) {
            if (!line.startsWith("constraint ") || !line.contains("formula:"))
                continue;
            QString out;
            qsizetype at = 0;
            for (auto it = term.globalMatch(line); it.hasNext();) {
                const auto m = it.next();
                out += line.mid(at, m.capturedStart() - at);
                out += std::fabs(m.captured(2).toDouble()) < 1e-15 ? m.captured(1) + "0*" + m.captured(3) : m.captured(0);
                at = m.capturedEnd();
            }
            line = out + line.mid(at);
        }
        return lines.join('\n').toUtf8();
    };
    auto compare = [](const QMap<QString, double> &ra, const QMap<QString, double> &rb, QString *lines) {
        bool agree = ra.contains("energy") && ra.keys() == rb.keys();
        for (auto it = ra.cbegin(); it != ra.cend(); ++it) {
            const double x = it.value(), y = rb.value(it.key(), NAN);
            const double rel = std::fabs(x - y) / std::max(std::fabs(x), 1e-300);
            agree &= rel <= 1e-8;
            *lines += QString("%1 template %2 converted %3 relative %4\n").arg(it.key(), num(x), num(y), num(rel));
        }
        return agree;
    };
    QString logA, logB, logR;
    const auto ra = runCli(cli, dir, "template", clean(plainBytes), &logA), rb = runCli(cli, dir, "converted", clean(patchedBytes), &logB);
    const auto raw = runCli(cli, dir, "template-raw", plainBytes, &logR);
    u.check(ra.contains("energy") && ra.keys() == rb.keys(), "both runs report energy and volumes: " + QStringList(rb.keys()).join(","));
    QString lines, rawLines;
    const bool agree = compare(ra, rb, &lines);
    compare(raw, rb, &rawLines);
    QFile summary(dir.filePath("g-cad1-summary.txt"));
    if (summary.open(QIODevice::WriteOnly))
        summary.write(("G-CAD1 " + g.tag + ", g 200; both datafiles with constraint formula coefficients below 1e-15 written as 0:\n" + lines
                       + "\nFor the record, the raw template (with its 6.1e-17 round-off coefficient) against the converted design:\n" + rawLines
                       + "\nResult: " + QString(agree ? "PASS" : "FAIL") + "\n").toUtf8());
    u.check(agree, g.tag + ": g 200 energy and volumes agree within 1e-8 relative:\n" + lines);
}


UNIT_SUITE(cadGate1CylinderTank)
{
    runGate(u, {"cylinder-tank", [](QString *why) { return loadTemplate(":/fluid/templates/09-tank-ring.fe", why); }, FeatureKind::CylinderTank, 3, 2, 0});
}

// STEP half (D-259 Task 12): the same wall as an exact B-rep through the helper.
UNIT_SUITE(cadGate1CylinderTankStep)
{
    runGate(u, {"cylinder-tank-step", [](QString *why) { return loadTemplate(":/fluid/templates/09-tank-ring.fe", why); }, FeatureKind::CylinderTank, 3, 2, 0,
                true, true});
}

// The Domed tank of tests/test_tankphysics.cpp with hemispherical domes (a
// spheroid dome has no exact Patch surface): import, recognition and
// conversion only. A Domed tank generates only as a filled container,
// through the whole-tank containment path, which converted faces cannot
// express, so this case has no engine half yet.
UNIT_SUITE(cadGate1DomedTank)
{
    const auto domed = [](QString *) -> std::optional<FluidDesign> {
        auto d = FluidDesign::empty();
        Feature tank;
        tank.id = Authoring::newAuthorId();
        tank.name = "Tank";
        tank.kind = FeatureKind::DomedTank;
        tank.role = Role::Wall;
        tank.dims = {{"radius", "1"}, {"length", "1.2"}, {"low_aspect", "1"}, {"high_aspect", "1"}, {"wall", "0.05"}};
        d.features = {tank};
        return d;
    };
    runGate(u, {"domed-tank", domed, FeatureKind::DomedTank, 0, 1, 2, false});
}
