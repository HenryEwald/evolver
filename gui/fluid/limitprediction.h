#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <optional>

namespace Fluid {

struct PredictionSides { QString lower, upper; };

inline std::optional<PredictionSides> initialPredictionSides(
    const QString &digest, const QJsonObject &row, const QJsonObject &search)
{
    // A later cold restart can reuse both bond values and local attempt IDs.
    const auto decision = row["decisions"].toArray().at(0).toObject();
    const auto spec = search["spec"].toObject();
    const auto family = spec["family"].toObject();
    const auto bounds = spec["parameter"].toObject();
    const auto id = search["search_id"].toString();
    const auto refs = row["attempts"].toArray();
    if (id.isEmpty() || refs.at(0).toString().section('/', 0, 0) != id ||
        digest.isEmpty() || family["family_sha256"] != digest ||
        family["search"].toInt() != 1 || family["window"] != "predicted" ||
        decision["step"] != "predicted")
        return {};
    for (const auto key : {"case", "trace"})
        if (row[key].toString().isEmpty() || row[key] != family[key]) return {};

    auto decimal = [](QJsonValue value) {
        bool ok;
        const double x = value.toString().toDouble(&ok);
        return ok && qIsFinite(x) ? x : qQNaN();
    };
    const double lo = decimal(decision["lower"]), hi = decimal(decision["upper"]);
    if (!(lo < hi) || lo != decimal(bounds["lower"]) || hi != decimal(bounds["upper"]) ||
        decimal(row["angle"]) != decimal(family["angle"]))
        return {};

    PredictionSides sides;
    QString firstAttempt, firstRun;
    for (const auto value : search["probes"].toArray()) {
        const auto probe = value.toObject();
        const double bond = decimal(probe["bond"]);
        if ((bond != lo && bond != hi) || probe["delivery"] != "accepted") continue;
        auto &side = bond == lo ? sides.lower : sides.upper;
        const auto attempt = probe["attempt_id"].toString();
        const auto run = probe["run_id"].toString();
        if (!side.isEmpty() || attempt.isEmpty() || attempt == firstAttempt ||
            run.isEmpty() || run == firstRun || !refs.contains(id + "/" + attempt) ||
            !probe["convergence_known"].toBool() || !probe["converged"].toBool())
            return {};
        bool completed = false;
        for (const auto entry : search["attempts"].toArray()) {
            const auto record = entry.toObject();
            if (record["attempt_id"] != attempt) continue;
            if (completed || record["status"] != "completed") return {};
            completed = true;
        }
        side = probe["side"].toString();
        if (!completed || (side != "below" && side != "above")) return {};
        firstAttempt = attempt;
        firstRun = run;
    }
    if (sides.lower.isEmpty() || sides.upper.isEmpty()) return {};
    return sides;
}

} // namespace Fluid
