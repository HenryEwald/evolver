// Run the production classifier and proximity tests on a native CLI listing.
// Input uses the same facet/vertex records as the MCP interface acquisition.
#include "../../../gui/mcp/interfaceacquire.h"
#include "../../../gui/fluid/interfaceevents.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>
#include <iostream>

int main(int argc, char **argv)
{
    if (argc != 4) return 2;
    QFile file(QString::fromLocal8Bit(argv[3]));
    Fluid::InterfaceInput input;
    QString error;
    if (!file.open(QIODevice::ReadOnly) || !Mcp::parseInterfaceFile(file.readAll(), input, &error)) {
        std::cerr << (error.isEmpty() ? file.errorString() : error).toStdString() << '\n';
        return 1;
    }
    auto profile = std::make_shared<Fluid::PrismProfile>();
    profile->shape = Fluid::PrismProfile::Shape::Ellipse;
    profile->A = std::stod(argv[1]);
    profile->B = std::stod(argv[2]);
    profile->inradius = profile->B;
    profile->patchNames = {"end +u", "side +v", "end -u", "side -v"};
    profile->patchKinds = {Fluid::PatchEnd, Fluid::PatchSide, Fluid::PatchEnd, Fluid::PatchSide};
    input.profile = profile;
    const auto result = Fluid::classifyInterface(input);
    Fluid::EventInput event;
    event.vertices = input.vertices;
    event.facets = input.facets;
    event.profile = profile;
    for (const auto &loop : result.loops) event.loops.append(loop.vertices);
    const auto distances = Fluid::detectEvents(event);
    const auto ratio = [](double v) { return std::isfinite(v) ? QJsonValue(v) : QJsonValue(); };
    const QJsonObject output{
        {"class", result.cls}, {"signature", Fluid::interfaceSignature(result, *profile)},
        {"errors", QJsonArray::fromStringList(result.errors)}, {"events", QJsonArray::fromStringList(distances.events)},
        {"mean_edge", distances.meanEdge}, {"min_wall_ratio", ratio(distances.minWallRatio)},
        {"min_self_ratio", ratio(distances.minSelfRatio)}, {"min_loop_ratio", ratio(distances.minLoopRatio)}
    };
    std::cout << QJsonDocument(output).toJson(QJsonDocument::Compact).constData();
}
