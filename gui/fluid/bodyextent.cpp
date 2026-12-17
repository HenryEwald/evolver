#include "bodyextent.h"
#include <QJsonArray>

namespace Fluid {
ExtentModel ExtentModel::fromState(const QJsonObject &values, const QJsonObject &caps, qint64 generation, qint64 revision, const QString &lengthUnit)
{
    ExtentModel m; m.representation = values.value("representation").toString(); m.modelType = values.value("model_type").toString();
    bool ok = false; const int d = values.value("space_dimension").toString().toInt(&ok); m.spaceDimension = ok ? d : 0;
    if (caps.value("torus").isBool()) m.torus = caps.value("torus").toBool();
    if (caps.value("symmetry_group").isBool()) m.symmetry = caps.value("symmetry_group").toBool();
    m.generation = generation; m.revision = revision; m.lengthUnit = lengthUnit;
    return m;
}
QJsonObject BodyExtent::toJson() const
{
    static const char *axes[3] = {"x", "y", "z"};
    QJsonObject minimum, maximum, minVertex, maxVertex;
    for (int i = 0; i < 3; ++i) {
        minimum[axes[i]] = min[i].text; maximum[axes[i]] = max[i].text;
        minVertex[axes[i]] = min[i].vertex; maxVertex[axes[i]] = max[i].vertex;
    }
    return {{"body", body}, {"units", unit}, {"frame", "model"}, {"model_generation", QString::number(generation)}, {"state_revision", QString::number(revision)},
            {"facets", facets}, {"vertices", vertices}, {"min", minimum}, {"max", maximum}, {"min_vertex", minVertex}, {"max_vertex", maxVertex},
            {"scope", "corner vertices of facets bounding the body, contact-line vertices included; wetted wall faces are not meshed"}};
}
BodyExtentReader::BodyExtentReader(const QString &body, const ExtentModel &m) : body_(body), model_(m)
{
    extent_.body = body; extent_.unit = m.lengthUnit; extent_.generation = m.generation; extent_.revision = m.revision;
    if (body.isEmpty()) fail("Select one body");
    else if (m.lengthUnit.isEmpty()) fail("Model length unit unknown");
    else if (m.generation < 0 || m.revision < 0) fail("Model generation or revision unknown");
    else if (m.representation != "soapfilm") fail("Extremes require the soapfilm representation, not " + (m.representation.isEmpty() ? QString("unknown") : m.representation));
    else if (m.modelType != "linear") fail("Extremes support the linear model only; " + (m.modelType.isEmpty() ? QString("unknown") : m.modelType) + " edges are curved");
    else if (m.spaceDimension != 3) fail("Extremes require a three-dimensional model");
    else if (!m.torus || !m.symmetry) fail("Torus or symmetry-group state unpublished; extremes unknown");
    else if (*m.torus || *m.symmetry) fail("Torus and symmetry-group models are unsupported: displayed copies are not model-frame extremes");
}
bool BodyExtentReader::current(qint64 revision)
{
    if (failed()) return false;
    if (revision != model_.revision) return fail("Model changed during measurement (stale revision)");
    return true;
}
bool BodyExtentReader::facetPage(const QJsonObject &page, qint64 revision)
{
    if (!current(revision)) return false;
    if (vertexPhase_) return fail("Facet page after vertex phase");
    if (page.value("type").toString() != "facet" || !page.value("elements").isArray()) return fail("Invalid facet page");
    for (const auto &v : page.value("elements").toArray()) {
        const auto e = v.toObject();
        if (!e.value("valid").toBool()) return fail("Invalid facet in page");
        if (e.value("front_body").toObject().value("ordinal").toString() != body_ && e.value("back_body").toObject().value("ordinal").toString() != body_) continue;
        const auto corners = e.value("corners").toArray();
        if (corners.size() != 3) return fail("Extremes require linear triangular facets");
        for (const auto &c : corners) {
            const auto ref = c.toObject().value("vertex").toObject(); const QString id = ref.value("id").toString();
            if (ref.value("null").toBool() || ref.value("type").toString() != "vertex" || id.isEmpty()) return fail("Invalid facet corner reference");
            if (!seen_.contains(id)) { seen_.insert(id); pending_.insert(id); }
        }
        ++extent_.facets;
    }
    return true;
}
bool BodyExtentReader::vertexPage(const QJsonObject &page, qint64 revision)
{
    if (!current(revision)) return false;
    if (!vertexPhase_) {
        if (extent_.facets == 0) return fail("No facets bound body " + body_ + " (missing body or empty selection)");
        vertexPhase_ = true;
    }
    if (page.value("type").toString() != "vertex" || !page.value("elements").isArray()) return fail("Invalid vertex page");
    for (const auto &v : page.value("elements").toArray()) {
        const auto e = v.toObject(); const QString id = e.value("id").toString();
        if (!pending_.contains(id)) continue;
        if (!e.value("valid").toBool()) return fail("Body vertex " + id + " no longer valid");
        const auto coords = e.value("coordinates").toArray();
        if (coords.size() != 3) return fail("Vertex " + id + " lacks three coordinates");
        for (int i = 0; i < 3; ++i) {
            const QString text = coords[i].toString(); bool ok = false; const double x = text.toDouble(&ok);
            if (!ok || !std::isfinite(x)) return fail("Non-finite engine coordinate at vertex " + id);
            // First vertex in page order wins ties, so repeated reads agree.
            if (extent_.vertices == 0 || x < extent_.min[i].value) extent_.min[i] = {x, text, id};
            if (extent_.vertices == 0 || x > extent_.max[i].value) extent_.max[i] = {x, text, id};
        }
        pending_.remove(id); ++extent_.vertices;
    }
    return true;
}
std::optional<BodyExtent> BodyExtentReader::finish()
{
    if (failed()) return std::nullopt;
    if (extent_.facets == 0) { fail("No facets bound body " + body_ + " (missing body or empty selection)"); return std::nullopt; }
    if (!pending_.isEmpty()) { fail(QString("Incomplete geometry: %1 body vertices missing").arg(pending_.size())); return std::nullopt; }
    return extent_;
}
std::optional<AxisExtreme> extremeOf(const BodyExtent &e, int axis, bool maximum)
{
    if (axis < 0 || axis > 2 || e.vertices == 0) return std::nullopt;
    return maximum ? e.max[axis] : e.min[axis];
}
}
