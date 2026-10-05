#include "presentation.h"
#include <cmath>

namespace {
const QStringList styles = {"engine", "shaded", "shaded_edges", "wireframe", "hidden_line"};
const QStringList lights = {"studio", "legacy"};
const QStringList presets = {"evolver", "fusion", "ansys"};

QJsonObject viewJson(const NamedView &v)
{
    QJsonArray matrix;
    for (double entry : v.view) matrix.append(QString::number(entry, 'g', 17));
    return {{"name", v.name}, {"dimension", v.dimension}, {"view", matrix}};
}

bool sameView(const NamedView &a, const NamedView &b)
{
    return a.name == b.name && a.dimension == b.dimension && a.view == b.view;
}
}

QString styleName(ViewPresentation::Style style) { return styles.value(int(style)); }
std::optional<ViewPresentation::Style> styleFromName(const QString &name)
{
    const int index = styles.indexOf(name);
    if (index < 0) return std::nullopt;
    return ViewPresentation::Style(index);
}

ViewPresentation ViewPresentation::studio() { return {}; }
ViewPresentation ViewPresentation::legacy()
{
    ViewPresentation p;
    p.lighting = Lighting::Legacy;
    p.gradientBackground = false;
    p.showCube = p.showTriad = false;
    return p;
}

QJsonObject ViewPresentation::toJson() const
{
    QJsonArray named;
    for (const auto &v : views) named.append(viewJson(v));
    QJsonObject result{{"style", styleName(style)}, {"lighting", lights.value(int(lighting))},
        {"preset", presets.value(int(preset))}, {"gradient", gradientBackground},
        {"perspective", perspective}, {"edge_classes", edgeClasses}, {"vertex_markers", vertexMarkers},
        {"orientation_tint", orientationTint}, {"xray", xray}, {"grid", grid}, {"shrink", shrink},
        {"cube", showCube}, {"triad", showTriad}, {"animate", animate},
        {"section_plane", sectionPlane}, {"home", home ? QJsonValue(viewJson(*home)) : QJsonValue(QJsonValue::Null)},
        {"views", named}};
    return result;
}

ViewPresentation ViewPresentation::fromJson(const QJsonObject &object, QStringList *warnings)
{
    ViewPresentation p = studio();
    auto warn = [&](const QString &message) { if (warnings) warnings->append(message); };
    auto parseView = [&](const QJsonValue &value) -> std::optional<NamedView> {
        if (!value.isObject()) { warn("invalid view object"); return std::nullopt; }
        const auto o = value.toObject();
        const double dimension = o.value("dimension").toDouble();
        // Bound the dimension before multiplication and refuse non-finite display cameras.
        if (!o.value("name").isString() || !o.value("dimension").isDouble() ||
            dimension < 2 || dimension > 64 || dimension != std::floor(dimension) || !o.value("view").isArray()) {
            warn("invalid view fields"); return std::nullopt;
        }
        NamedView v{o.value("name").toString(), int(dimension), {}};
        const auto array = o.value("view").toArray();
        if (array.size() != v.dimension * v.dimension) { warn("invalid view matrix size"); return std::nullopt; }
        for (const auto &entry : array) {
            bool ok = false;
            const double number = entry.toString().toDouble(&ok);
            if (!entry.isString() || !ok || !std::isfinite(number)) { warn("invalid view matrix entry"); return std::nullopt; }
            v.view.append(number);
        }
        return v;
    };
    const QHash<QString, bool *> flags = {{"gradient", &p.gradientBackground}, {"perspective", &p.perspective},
        {"edge_classes", &p.edgeClasses}, {"vertex_markers", &p.vertexMarkers}, {"orientation_tint", &p.orientationTint},
        {"xray", &p.xray}, {"grid", &p.grid}, {"cube", &p.showCube}, {"triad", &p.showTriad}, {"animate", &p.animate}};
    for (auto it = object.begin(); it != object.end(); ++it) {
        const auto key = it.key(); const auto value = it.value();
        if (flags.contains(key)) {
            if (value.isBool()) *flags.value(key) = value.toBool(); else warn("invalid boolean " + key);
        } else if (key == "style" || key == "lighting" || key == "preset") {
            const auto &names = key == "style" ? styles : key == "lighting" ? lights : presets;
            const int index = value.isString() ? names.indexOf(value.toString()) : -1;
            if (index < 0) warn("unknown " + key + " " + value.toString());
            else if (key == "style") p.style = Style(index);
            else if (key == "lighting") p.lighting = Lighting(index);
            else p.preset = NavPreset(index);
        } else if (key == "shrink" || key == "section_plane") {
            if (!value.isDouble() || !std::isfinite(value.toDouble())) { warn("invalid number " + key); continue; }
            if (key == "shrink") p.shrink = qBound(0.0, value.toDouble(), 0.3);
            else if (value.toDouble() != std::floor(value.toDouble())) warn("invalid section plane");
            else p.sectionPlane = int(qBound(0.0, value.toDouble(), 10.0));
        } else if (key == "home") {
            if (!value.isNull()) p.home = parseView(value);
        } else if (key == "views") {
            if (!value.isArray()) { warn("invalid views array"); continue; }
            for (const auto &v : value.toArray()) if (auto parsed = parseView(v)) p.views.append(*parsed);
        } else warn("unknown key " + key);
    }
    return p;
}

bool ViewPresentation::operator==(const ViewPresentation &p) const
{
    if (style != p.style || lighting != p.lighting || preset != p.preset ||
        gradientBackground != p.gradientBackground || perspective != p.perspective ||
        edgeClasses != p.edgeClasses || vertexMarkers != p.vertexMarkers || orientationTint != p.orientationTint ||
        xray != p.xray || grid != p.grid || shrink != p.shrink || showCube != p.showCube || showTriad != p.showTriad ||
        animate != p.animate || sectionPlane != p.sectionPlane || home.has_value() != p.home.has_value() ||
        views.size() != p.views.size()) return false;
    if (home && !sameView(*home, *p.home)) return false;
    for (int i = 0; i < views.size(); ++i) if (!sameView(views[i], p.views[i])) return false;
    return true;
}
