#include "filmgen.h"
#include "newtonsolve.h"
#include "constraintrole.h"
#include "mesher.h"
#include "profiles.h"
#include "sketchsolver.h"
#include "vecmath.h"
#include <QRegularExpression>
#include <QSet>

namespace Fluid {
namespace {
QString number(double value)
{
    return QString::number(value, 'g', 17);
}

struct Curve {
    Id feature;
    Id boundary;
    Vec3 origin;
    Vec3 u;
    Vec3 v;
    double radius = 0;
    bool fixed = false;
};

std::optional<double> parameter(const Curve &curve, Vec3 point, double tolerance)
{
    const auto delta = point - curve.origin;
    if (curve.radius > 0) {
        const double x = dot(delta, curve.u);
        const double y = dot(delta, curve.v);
        const auto offPlane = delta - curve.u * x - curve.v * y;
        if (norm(offPlane) > tolerance || std::fabs(std::hypot(x, y) - curve.radius) > tolerance)
            return {};
        return std::atan2(y, x);
    }
    const double t = dot(delta, curve.u) / dot(curve.u, curve.u);
    if (t < -tolerance / norm(curve.u) || t > 1 + tolerance / norm(curve.u)
        || norm(delta - curve.u * t) > tolerance)
        return {};
    return qBound(0.0, t, 1.0);
}

void insertChordJoints(SurfaceMesh &mesh, const QVector<Curve> &curves, double tolerance)
{
    // Boundary declarations have finite chords. Include each chord endpoint
    // in the actual rim topology before assigning its one-parameter tuple.
    // Otherwise a grid edge spanning a joint belongs to neither chord.
    for (const auto &curve : curves) {
        if (curve.radius > 0)
            continue;
        for (const auto point : {curve.origin, curve.origin + curve.u}) {
            using Pair = QPair<int, int>;
            QMap<Pair, QVector<QPair<int, int>>> incidence;
            for (int i = 0; i < mesh.triangles.size(); ++i) {
                const auto &triangle = mesh.triangles[i];
                for (int j = 0; j < 3; ++j) {
                    const int a = triangle.v[j];
                    const int b = triangle.v[(j + 1) % 3];
                    incidence[qMakePair(qMin(a, b), qMax(a, b))].append(qMakePair(i, j));
                }
            }
            bool present = false;
            for (auto edge = incidence.cbegin(); edge != incidence.cend(); ++edge) {
                if (edge.value().size() != 1)
                    continue;
                present |= norm(mesh.vertices[edge.key().first].p - point) <= tolerance
                    || norm(mesh.vertices[edge.key().second].p - point) <= tolerance;
            }
            if (present)
                continue;
            for (auto edge = incidence.cbegin(); edge != incidence.cend(); ++edge) {
                if (edge.value().size() != 1)
                    continue;
                const auto a = mesh.vertices[edge.key().first].p;
                const auto delta = mesh.vertices[edge.key().second].p - a;
                const double t = dot(point - a, delta) / dot(delta, delta);
                if (!(t > 0 && t < 1) || norm(point - a - delta * t) > tolerance)
                    continue;
                const auto owner = edge.value().first();
                const auto triangle = mesh.triangles[owner.first];
                const int tail = triangle.v[owner.second];
                const int head = triangle.v[(owner.second + 1) % 3];
                const int opposite = triangle.v[(owner.second + 2) % 3];
                const int vertex = mesh.vertices.size();
                mesh.vertices.append({point, {triangle.face}});
                mesh.triangles[owner.first] = {{tail, vertex, opposite}, triangle.face};
                mesh.triangles.append({{vertex, head, opposite}, triangle.face});
                break;
            }
        }
    }
}

QVector<Curve> curves(const FluidDesign &design, GeneratedStudy &out)
{
    QVector<Curve> result;
    Evaluator evaluator(design);
    const double lengthUnit = out.scales.L0;
    const double sketchUnit = toSI(Quantity::Length, effectiveUnits(design.units).length, 1);
    auto add = [&](const Feature &feature, Vec3 origin, Vec3 u, Vec3 v, double radius) {
        Curve curve{feature.id, Authoring::newAuthorId(), origin, u, v, radius, feature.fixed};
        Authoring::Boundary boundary;
        boundary.authorId = curve.boundary;
        boundary.sourceLabel = QString::number(out.model.boundaries.size() + 1);
        const double a[3] = {origin.x / lengthUnit, origin.y / lengthUnit, origin.z / lengthUnit};
        const double b[3] = {u.x, u.y, u.z};
        const double c[3] = {v.x, v.y, v.z};
        for (int axis = 0; axis < 3; ++axis) {
            if (radius > 0)
                boundary.components.append(number(a[axis]) + "+(" + number(radius * b[axis] / lengthUnit)
                    + ")*cos(p1)+(" + number(radius * c[axis] / lengthUnit) + ")*sin(p1)");
            else
                boundary.components.append(number(a[axis]) + "+p1*(" + number(b[axis] / lengthUnit) + ")");
        }
        result.append(curve);
        out.model.boundaries.append(boundary);
    };
    for (const auto &feature : design.features) {
        if (feature.suppressed || feature.role != Role::BoundaryCurve)
            continue;
        if (feature.sketch.isEmpty()) {
            if (feature.kind != FeatureKind::Ring) {
                out.errors.append(feature.name + ": a Boundary-curve needs a ring or a sketch circle/line chain");
                continue;
            }
            FluidDesign ring = design;
            ring.features = {feature};
            ring.features[0].role = Role::Ghost;
            QStringList errors;
            const auto solids = evaluate(ring, &errors);
            out.errors += errors;
            if (solids.isEmpty())
                continue;
            const auto &face = solids[0].faces[0];
            const auto &points = face.loops[0].points;
            Vec3 centre;
            for (const auto &point : points)
                centre = centre + point;
            centre = centre * (1.0 / points.size());
            const auto u = unit(points[0] - centre);
            add(feature, centre, u, cross(face.outward, u), norm(points[0] - centre));
            continue;
        }
        const Sketch *source = nullptr;
        for (const auto &sketch : design.sketches) {
            if (sketch.id == feature.sketch)
                source = &sketch;
        }
        if (!source) {
            out.errors.append(feature.name + ": missing Boundary-curve sketch");
            continue;
        }
        auto sketch = *source;
        const auto status = solve(sketch, evaluator);
        if (status.status == SketchStatus::Conflicting) {
            out.errors.append(feature.name + ": conflicting Boundary-curve sketch constraints");
            continue;
        }
        QString why;
        const auto basis = sketchPlaneFrame(design, sketch, &why);
        if (!basis) {
            out.errors.append(feature.name + ": " + why);
            continue;
        }
        auto value = [&](const QString &text, bool length = false) {
            const auto v = length ? evaluator.length(text, &why) : evaluator.value(text, &why);
            if (!v)
                out.errors.append(feature.name + ": " + why);
            return v.value_or(NAN);
        };
        const Vec3 shift{value(feature.origin.x, true), value(feature.origin.y, true), value(feature.origin.z, true)};
        const Vec3 axis = unit({value(feature.rotationAxis.x), value(feature.rotationAxis.y), value(feature.rotationAxis.z)});
        const double angle = value(feature.rotationDegrees) * M_PI / 180;
        if (norm(axis) == 0)
            out.errors.append(feature.name + ": rotation axis must be nonzero");
        auto rotate = [=](Vec3 point) {
            return rotateAxisAngle(point, axis, angle);
        };
        QMap<int, Vec3> points;
        for (const auto &point : sketch.points) {
            points[point.id] = rotate(basis->origin + basis->eu * (point.x * sketchUnit)
                + basis->ev * (point.y * sketchUnit)) + shift;
        }
        QMap<int, int> degree;
        bool any = false;
        for (const auto &entity : sketch.entities) {
            if (entity.construction)
                continue;
            any = true;
            if (entity.kind == EntityKind::Circle && points.contains(entity.centre)
                && std::isfinite(entity.radius) && entity.radius > 0) {
                add(feature, points[entity.centre], rotate(basis->eu), rotate(basis->ev), entity.radius * sketchUnit);
            } else if (entity.kind == EntityKind::Line && points.contains(entity.a) && points.contains(entity.b)
                && norm(points[entity.b] - points[entity.a]) > sketchUnit * 1e-12) {
                ++degree[entity.a];
                ++degree[entity.b];
                add(feature, points[entity.a], points[entity.b] - points[entity.a], {}, 0);
            } else {
                out.errors.append(feature.name + ": Boundary-curve supports only circles and nonzero line chains");
            }
        }
        for (const auto count : degree) {
            if (count > 2)
                out.errors.append(feature.name + ": Boundary-curve line chain branches");
        }
        if (!any)
            out.errors.append(feature.name + ": Boundary-curve sketch is empty");
    }
    return result;
}

Authoring::Statement action(const QString &id, const QMap<QString, QString> &arguments = {})
{
    Authoring::Statement statement;
    statement.authorId = Authoring::newAuthorId();
    statement.kind = Authoring::Statement::Kind::Action;
    statement.actionId = id;
    statement.arguments = arguments;
    return statement;
}
}

GeneratedStudy generateFilms(const FluidDesign &design)
{
    GeneratedStudy out;
    out.model = Authoring::ModelDocument::linearSoapFilm();
    out.program = Authoring::ProgramDocument::empty();
    out.provenance = "// evolver-fluid-design " + design.id + " sha256 " + design.sha256Hex();
    // A film has no volume or capillary length. Preserve design length/tension
    // units as the common scales; the native engine minimizes tension * area.
    const auto units = effectiveUnits(design.units);
    Evaluator evaluator(design);
    out.scales = {toSI(Quantity::Tension, units.tension, 1),
        design.units.system == "dimensionless" ? evaluator.value(design.units.lengthScale, nullptr).value_or(NAN)
            : toSI(Quantity::Length, units.length, 1), 0, false};
    if (!(out.scales.L0 > 0) || !std::isfinite(out.scales.L0)
        || !(out.scales.sigma0 > 0) || !std::isfinite(out.scales.sigma0))
        out.errors.append("invalid film length or tension units");
    for (const auto &feature : design.features) {
        if (feature.suppressed)
            continue;
        if (feature.role != Role::Film && feature.role != Role::BoundaryCurve && feature.role != Role::Ghost
            && feature.role != Role::Constraint)
            out.errors.append("film-only generation cannot combine " + feature.name + " with a volume or wall role");
        if (feature.role == Role::Film && (feature.kind == FeatureKind::Extrude || feature.kind == FeatureKind::Revolve)
            && !feature.profileOpen)
            out.errors.append(feature.name + ": Film sweeps need an open profile");
    }
    if (design.study.conjugateGradient)
        out.errors.append("conjugate_gradient is not available for film studies");
    if (design.study.hessianInterleave)
        out.errors.append("hessian_interleave is not available for film studies");
    if (design.study.fixedScaleWindow)
        out.errors.append("fixed_scale_window is not available for film studies");
    if (design.study.refinements < 0 || design.study.refinements > 8 || design.study.iterations <= 0 || design.study.convergenceIterations < 1 || design.study.convergenceIterations > 1000000)
        out.errors.append("invalid film study refinements or iterations");
    if (!QStringList{"linear", "quadratic", "lagrange"}.contains(design.mesh.order))
        out.errors.append("unknown mesh element order");
    out.errors += evaluator.diagnostics();
    const auto tolerance = evaluator.value(design.study.tolerance, nullptr);
    if (!tolerance || !std::isfinite(*tolerance) || *tolerance <= 0)
        out.errors.append("film study tolerance must be positive and finite");
    if (!out.errors.isEmpty())
        return out;
    const auto boundaryCurves = curves(design, out);
    QStringList errors;
    // Face sketches resolve construction dependencies against the full
    // document. Ghost solids participate in evaluation, never film emission.
    const auto solids = evaluate(design, &errors);
    out.errors += errors;
    if (!out.errors.isEmpty())
        return out;
    if (std::none_of(solids.cbegin(), solids.cend(), [](const Solid &solid) {
        return solid.role == Role::Film;
    })) {
        out.errors.append("no film to generate");
        return out;
    }
    out.model.settings.order = design.mesh.order;
    if (design.mesh.order == "lagrange")
        out.model.settings.lagrangeOrder = 2;
    QString emittedTolerance = design.study.tolerance;
    bool runtimeTolerance = false;
    for (const auto &definition : design.parameters) {
        const QRegularExpression reference("\\b" + QRegularExpression::escape(definition.name) + "\\b",
            QRegularExpression::CaseInsensitiveOption);
        const auto initial = evaluator.value(definition.expression, nullptr);
        if (definition.runtime) {
            Authoring::Parameter parameter;
            parameter.authorId = Authoring::newAuthorId();
            parameter.name = definition.name;
            parameter.value = number(*initial);
            out.model.parameters.append(parameter);
            runtimeTolerance |= reference.match(emittedTolerance).hasMatch();
        } else {
            emittedTolerance.replace(reference, "(" + number(*initial) + ")");
        }
    }
    if (!runtimeTolerance)
        emittedTolerance = number(*tolerance);
    // RD-13 Constraint role: one level-set CONSTRAINT per constraint face,
    // declared when a film vertex first lies on it.
    struct FilmConstraint {
        const Feature *feature;
        Face face;
        Id id;
    };
    QVector<FilmConstraint> filmConstraints;
    for (const auto &solid : solids) {
        if (solid.role != Role::Constraint)
            continue;
        const auto feature = design.feature(solid.feature);
        if (feature->wallSurface == "boundary")
            out.errors.append(feature->name + ": a Boundary constraint representation applies to liquid contacts; use Exact or Level-set for a film");
        for (const auto &face : solid.faces)
            filmConstraints.append({feature, face, Id()});
    }
    if (!out.errors.isEmpty())
        return out;
    auto declare = [&](FilmConstraint &item) {
        if (!item.id.isEmpty())
            return;
        const auto formula = constraintFormula(item.face, item.feature->wallSurface, out.scales.L0, &out.errors);
        Authoring::Constraint constraint;
        constraint.authorId = Authoring::newAuthorId();
        constraint.sourceLabel = QString::number(out.model.constraints.size() + 1);
        constraint.formula = formula.value_or(QString("0=0"));
        constraint.integrands.energy = constraintIntegrand(*item.feature, "e", &out.errors);
        constraint.integrands.content = constraintIntegrand(*item.feature, "c", &out.errors);
        item.id = constraint.authorId;
        out.model.constraints.append(constraint);
    };
    for (const auto &solid : solids) {
        if (solid.role != Role::Film)
            continue;
        const auto feature = design.feature(solid.feature);
        QString why;
        const auto tension = evaluator.value(feature->dims.value("tension", "1"), &why);
        if (!tension || !std::isfinite(*tension) || *tension <= 0) {
            out.errors.append(feature->name + ": film tension must be positive and finite " + why);
            continue;
        }
        const auto h = evaluator.length(feature->meshLength.isEmpty() ? design.mesh.targetLength : feature->meshLength, &why);
        if (!h) {
            out.errors.append(feature->name + ": " + why);
            continue;
        }
        QVector<int> faces;
        for (int i = 0; i < solid.faces.size(); ++i)
            faces.append(i);
        MeshDiagnostics diagnostics;
        auto mesh = meshFaces(solid, faces, *h, &diagnostics);
        out.errors += diagnostics.errors;
        out.warnings += diagnostics.warnings;
        if (!diagnostics.errors.isEmpty())
            continue;
        const double matchTolerance = *h * 1e-8;
        insertChordJoints(mesh, boundaryCurves, matchTolerance);
        if (mesh.triangles.size() > 200000) {
            out.errors.append(feature->name + ": film boundary joints exceed the mesh facet limit");
            continue;
        }
        using Pair = QPair<int, int>;
        auto pair = [](int a, int b) {
            return qMakePair(qMin(a, b), qMax(a, b));
        };
        QMap<Pair, int> incidence;
        for (const auto &triangle : mesh.triangles) {
            for (int i = 0; i < 3; ++i)
                ++incidence[pair(triangle.v[i], triangle.v[(i + 1) % 3])];
        }
        QSet<int> exterior;
        QMap<Pair, int> memberships;
        for (auto edge = incidence.cbegin(); edge != incidence.cend(); ++edge) {
            if (edge.value() > 2)
                out.errors.append(feature->name + ": non-manifold film mesh");
            if (edge.value() != 1)
                continue;
            exterior.insert(edge.key().first);
            exterior.insert(edge.key().second);
            for (int i = 0; i < boundaryCurves.size(); ++i) {
                if (!parameter(boundaryCurves[i], mesh.vertices[edge.key().first].p, matchTolerance)
                    || !parameter(boundaryCurves[i], mesh.vertices[edge.key().second].p, matchTolerance))
                    continue;
                if (memberships.contains(edge.key()))
                    out.errors.append(feature->name + ": ambiguous coincident Boundary-curves");
                memberships[edge.key()] = i;
            }
        }
        QVector<QVector<int>> onConstraint(mesh.vertices.size());
        for (int i = 0; i < mesh.vertices.size(); ++i) {
            for (int k = 0; k < filmConstraints.size(); ++k) {
                if (constraintApplies(*filmConstraints[k].feature, feature->id)
                    && onConstraintFace(mesh.vertices[i].p, filmConstraints[k].face, matchTolerance))
                    onConstraint[i].append(k);
            }
        }
        QVector<bool> onBoundary(mesh.vertices.size(), false);
        QVector<Id> vertices;
        for (int i = 0; i < mesh.vertices.size(); ++i) {
            const auto point = mesh.vertices[i].p;
            Authoring::Vertex vertex;
            vertex.authorId = Authoring::newAuthorId();
            vertex.sourceLabel = QString::number(out.model.vertices.size() + 1);
            vertex.coordinates = {number(point.x / out.scales.L0), number(point.y / out.scales.L0), number(point.z / out.scales.L0)};
            if (exterior.contains(i)) {
                QVector<int> contacts;
                for (auto edge = memberships.cbegin(); edge != memberships.cend(); ++edge) {
                    if ((edge.key().first == i || edge.key().second == i) && !contacts.contains(edge.value()))
                        contacts.append(edge.value());
                }
                if (!contacts.isEmpty()) {
                    const auto &curve = boundaryCurves[contacts[0]];
                    vertex.properties.boundary = curve.boundary;
                    vertex.coordinates = {number(*parameter(curve, point, matchTolerance))};
                    vertex.properties.fixed = curve.fixed;
                    for (const int contact : contacts) {
                        const auto &other = boundaryCurves[contact];
                        if (other.feature != curve.feature || other.radius > 0 || curve.radius > 0)
                            if (contact != contacts[0])
                                out.errors.append(feature->name + ": contact vertex on multiple Boundary-curves");
                        vertex.properties.fixed |= other.fixed || contacts.size() > 1;
                    }
                    // Line endpoints and joints are fixed: one parameter tuple
                    // cannot follow two different chords or leave a finite chain.
                    if (curve.radius == 0) {
                        const double t = vertex.coordinates[0].toDouble();
                        vertex.properties.fixed |= t <= 1e-9 || t >= 1 - 1e-9;
                    }
                    out.boundaryVertexPositions[vertex.authorId] = point;
                }
            }
            onBoundary[i] = !vertex.properties.boundary.isEmpty();
            if (!onBoundary[i]) {
                for (const int k : onConstraint[i]) {
                    declare(filmConstraints[k]);
                    vertex.properties.constraints.append(filmConstraints[k].id);
                }
            }
            vertices.append(vertex.authorId);
            out.model.vertices.append(vertex);
        }
        QMap<Pair, int> edges;
        for (const auto &triangle : mesh.triangles) {
            Authoring::Facet facet;
            facet.authorId = Authoring::newAuthorId();
            facet.sourceLabel = QString::number(out.model.facets.size() + 1);
            facet.properties.density = number(*tension);
            for (int i = 0; i < 3; ++i) {
                const int a = triangle.v[i];
                const int b = triangle.v[(i + 1) % 3];
                const auto key = pair(a, b);
                if (!edges.contains(key)) {
                    Authoring::Edge edge;
                    edge.authorId = Authoring::newAuthorId();
                    edge.sourceLabel = QString::number(out.model.edges.size() + 1);
                    edge.tail = vertices[a];
                    edge.head = vertices[b];
                    if (memberships.contains(key)) {
                        const auto &curve = boundaryCurves[memberships[key]];
                        edge.properties.boundary = curve.boundary;
                        edge.properties.fixed = curve.fixed;
                    } else {
                        // An edge with both ends on a constraint surface lies on it.
                        for (const int k : onConstraint[a]) {
                            if (onConstraint[b].contains(k) && !onBoundary[a] && !onBoundary[b])
                                edge.properties.constraints.append(filmConstraints[k].id);
                        }
                    }
                    edges[key] = out.model.edges.size();
                    out.model.edges.append(edge);
                }
                const auto &edge = out.model.edges[edges[key]];
                facet.boundary.append({edge.authorId, edge.tail != vertices[a]});
            }
            out.model.facets.append(facet);
        }
    }
    Authoring::ProgramVariable solve;
    solve.authorId = Authoring::newAuthorId();
    solve.name = "fluid_solve";
    solve.role = "command";
    out.program.variables.append(solve);
    Authoring::Statement command;
    command.authorId = Authoring::newAuthorId();
    command.kind = Authoring::Statement::Kind::Command;
    command.variable = solve.authorId;
    command.body.append(action("evolve.conjugate_gradient", {{"state", "off"}}));
    const bool newton = design.study.solver == "newton";
    if (newton) {
        newtonVariables(out.program);
        command.body.append(newtonReset(out.program));
    }
    // D-284: one relaxation of a level, by gradient steps or by solve.
    auto relax = [&] {
        return newton ? newtonStage(design.study.iterations)
                      : QVector<Authoring::Statement>{action("evolve.go", {{"count", QString::number(design.study.iterations)}})};
    };
    for (int level = 0; level < design.study.refinements; ++level) {
        command.body += relax();
        command.body.append(action("mesh.equiangulate"));
        command.body.append(action("mesh.average"));
        command.body += relax();
        command.body.append(action("mesh.refine"));
    }
    if (newton) {
        command.body += newtonFinish(out.program, design.study, emittedTolerance, false);
    } else {
        command.body.append(action("evolve.go", {{"count", "40"}}));
        auto converge = action("evolve.converge", {{"tolerance", emittedTolerance}, {"limit", QString::number(design.study.convergenceIterations)}});
        converge.spelling = "letter";
        command.body.append(converge);
    }
    out.program.statements.append(command);
    for (const auto &diagnostic : out.model.validate()) {
        if (diagnostic.severity == Authoring::Diagnostic::Error)
            out.errors.append(diagnostic.message);
    }
    return out;
}
}
