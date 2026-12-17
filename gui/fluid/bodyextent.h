#pragma once
// SE-FIT A1 (planning/gui/SE-FIT-PLAN.md): model-frame min/max X, Y, Z of one
// body, read only from the engine's element pages (protocol "element_page",
// D-042) and its state values. No viewport buffer, camera transform or
// rounded label takes part, so a camera change cannot alter the result.
//
// Measured set: every corner vertex of every facet whose front or back body is
// the selected body ordinal, including contact-line vertices on walls. Wetted
// wall faces are never meshed (gui/AGENTS.md), so they contribute nothing.
// Supported model: linear soapfilm in three dimensions, no torus and no
// symmetry group; anything else, or an unpublished flag, is refused.
#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QString>
#include <array>
#include <cmath>
#include <optional>

namespace Fluid {
struct ExtentModel {
    QString representation, modelType;      // state values "representation", "model_type"
    int spaceDimension = 0;                 // state values "space_dimension"
    std::optional<bool> torus, symmetry;    // capabilities "torus", "symmetry_group"
    qint64 generation = -1, revision = -1;  // the state these pages must match
    QString lengthUnit;                     // model-frame length unit, e.g. "mm" or "L0"
    static ExtentModel fromState(const QJsonObject &values, const QJsonObject &capabilities, qint64 generation, qint64 revision, const QString &lengthUnit);
};
struct AxisExtreme { double value = NAN; QString text, vertex; };   // text: engine decimal, unrounded
struct BodyExtent {
    QString body, unit; qint64 generation = -1, revision = -1; int facets = 0, vertices = 0;
    std::array<AxisExtreme, 3> min, max;
    QJsonObject toJson() const;
};
// Two phases: facet pages, then vertex pages. Each call returns false once the
// measurement has failed; error() then holds the first reason.
class BodyExtentReader {
public:
    BodyExtentReader(const QString &bodyOrdinal, const ExtentModel &model);
    bool facetPage(const QJsonObject &page, qint64 revision);
    bool vertexPage(const QJsonObject &page, qint64 revision);
    std::optional<BodyExtent> finish();
    const QString &error() const { return error_; }
    bool failed() const { return !error_.isEmpty(); }
    int pendingVertices() const { return int(pending_.size()); }
private:
    bool fail(const QString &why) { if (error_.isEmpty()) error_ = why; return false; }
    bool current(qint64 revision);
    QString body_; ExtentModel model_; QString error_; bool vertexPhase_ = false;
    QSet<QString> pending_, seen_; BodyExtent extent_;
};
// The observable for one event: the minimum or maximum along a model axis.
std::optional<AxisExtreme> extremeOf(const BodyExtent &, int axis, bool maximum);
}
