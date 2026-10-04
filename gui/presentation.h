#pragma once
#include <QJsonObject>
#include <QJsonArray>
#include <QStringList>
#include <QVector>
#include <optional>
struct NamedView { QString name; int dimension = 0; QVector<double> view; };
struct ViewPresentation {
    enum class Style { Engine, Shaded, ShadedEdges, Wireframe, HiddenLine };
    enum class Lighting { Studio, Legacy };
    enum class NavPreset { Evolver, Fusion, Ansys };
    Style style = Style::Engine;
    Lighting lighting = Lighting::Studio;
    NavPreset preset = NavPreset::Evolver;
    bool gradientBackground = true, perspective = false;
    bool edgeClasses = false, vertexMarkers = false, orientationTint = false, xray = false, grid = false;
    double shrink = 0.0;                 // 0 .. 0.3
    bool showCube = true, showTriad = true, animate = true;
    std::optional<NamedView> home;
    QVector<NamedView> views;
    int sectionPlane = 0;                // engine clip plane owned by the section tool, 0 = none
    static ViewPresentation legacy();    // Engine style, Legacy lighting, flat background, options off
    static ViewPresentation studio();    // default
    QJsonObject toJson() const;
    static ViewPresentation fromJson(const QJsonObject &, QStringList *warnings);
    bool operator==(const ViewPresentation &) const;
};
QString styleName(ViewPresentation::Style); std::optional<ViewPresentation::Style> styleFromName(const QString &);
