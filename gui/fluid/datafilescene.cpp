// gui/fluid/datafilescene.cpp
#include "datafilescene.h"
#include "units.h"
#include "vecmath.h"
#include "../authoring/editordocument.h"
#include "datafiledoc.h"
#include "generator.h"
#include <QMap>
#include <algorithm>
namespace Fluid {
namespace {
QString counted(qsizetype n, const QString &singular, const QString &plural)
{
    return QString::number(n) + " " + (n == 1 ? singular : plural);
}

void importProblems(DatafileScene &result, const QString &why, const QList<Authoring::SourceDiagnostic> &diagnostics)
{
    for (const auto &d : diagnostics) {
        const QString where = d.line > 0 ? QString("line %1: ").arg(d.line) : QString();
        result.problems << where + d.message;
    }
    if (result.problems.isEmpty())
        result.problems << (why.isEmpty() ? QString("The datafile text does not import.") : why);
}

void mapLines(DatafileScene &result, const QByteArray &text, const Authoring::EditorDocument &document)
{
    QVector<qsizetype> offsets;   // the first visible byte of each line that has one
    QVector<int> lines;
    qsizetype start = 0;
    int line = 0;
    while (start <= text.size()) {
        qsizetype end = text.indexOf('\n', start);
        if (end < 0)
            end = text.size();
        qsizetype at = start;
        while (at < end && (text[at] == ' ' || text[at] == '\t' || text[at] == '\r'))
            ++at;
        if (at < end) {
            offsets << at;
            lines << line;
        }
        start = end + 1;
        ++line;
    }
    result.lineOwners.resize(line);
    const auto owners = document.ownersAt(offsets, &result.ownerSteps);
    for (int i = 0; i < lines.size(); ++i) {
        const auto &owner = owners[i];
        if (owner == "the header")
            continue;
        result.lineOwners[lines[i]] = owner;
        const auto known = result.ownerLines.find(owner);
        if (known == result.ownerLines.end())
            result.ownerLines.insert(owner, qMakePair(lines[i], lines[i]));
        else
            known->second = lines[i];
    }
}

void bound(DesignScene &scene, bool &have, const Vec3 &p)
{
    const double v[] = {p.x, p.y, p.z};
    for (int k = 0; k < 3; ++k) {
        if (!have)
            scene.low[k] = scene.high[k] = v[k];
        else {
            scene.low[k] = qMin(scene.low[k], v[k]);
            scene.high[k] = qMax(scene.high[k], v[k]);
        }
    }
    have = true;
}
}

DatafileScene datafileScene(const QByteArray &fileText, const Theme::Tokens &tokens)
{
    DatafileScene result;
    Authoring::EditorDocument document;
    QString why;
    QList<Authoring::SourceDiagnostic> diagnostics;
    if (!document.openSource(fileText, QString(), &why, &diagnostics)) {
        importProblems(result, why, diagnostics);
        return result;
    }
    const auto &model = document.model();
    result.summary << counted(model.vertices.size(), "vertex", "vertices");
    result.summary << counted(model.edges.size(), "edge", "edges");
    result.summary << counted(model.facets.size(), "facet", "facets");
    result.summary << counted(model.bodies.size(), "body", "bodies");
    mapLines(result, fileText, document);
    QMap<Authoring::AuthorId, Vec3> vertices;
    for (const auto &v : model.vertices) {
        const auto coordinates = model.vertexPosition(v);
        double values[3] = {0, 0, 0};
        bool numeric = true;
        for (int k = 0; k < 3 && k < coordinates.size(); ++k) {
            const auto value = model.advisoryValue(coordinates[k]);
            if (!value) {
                numeric = false;
                break;
            }
            values[k] = *value;
        }
        if (!numeric) {
            result.problems << "vertex " + v.sourceLabel + ": a coordinate is not a number";
            continue;
        }
        vertices[v.authorId] = {values[0], values[1], values[2]};
    }
    bool have = false;
    QMap<Authoring::AuthorId, Authoring::Edge> edges;
    for (const auto &edge : model.edges) {
        edges[edge.authorId] = edge;
        if (!vertices.contains(edge.tail) || !vertices.contains(edge.head)) {
            result.problems << "edge " + edge.sourceLabel + ": an end vertex is missing or not numeric";
            continue;
        }
        const auto a = vertices.value(edge.tail);
        const auto b = vertices.value(edge.head);
        bound(result.scene, have, a);
        bound(result.scene, have, b);
        const std::array<float, 6> line = {float(a.x), float(a.y), float(a.z), float(b.x), float(b.y), float(b.z)};
        result.scene.lines << line;
        result.lineOwner << "edge " + edge.sourceLabel;
    }
    for (const auto &facet : model.facets) {
        QVector<Vec3> points;
        bool complete = true;
        for (const auto &ref : facet.boundary) {
            const auto edge = edges.value(ref.target);
            const auto id = ref.reversed ? edge.head : edge.tail;
            if (!vertices.contains(id)) {
                complete = false;
                break;
            }
            points << vertices.value(id);
        }
        if (!complete || points.size() < 3) {
            result.problems << "facet " + facet.sourceLabel + ": the boundary cannot be drawn";
            continue;
        }
        for (int i = 1; i + 1 < points.size(); ++i) {
            const Vec3 corner[3] = {points[0], points[i], points[i + 1]};
            DesignTriangle t{};
            t.feature = "datafile";
            t.face = int(result.triangleOwner.size());
            for (int j = 0; j < 3; ++j) {
                t.p[j][0] = float(corner[j].x);
                t.p[j][1] = float(corner[j].y);
                t.p[j][2] = float(corner[j].z);
                bound(result.scene, have, corner[j]);
            }
            const auto n = unit(cross(corner[1] - corner[0], corner[2] - corner[0]));
            t.n[0] = float(n.x);
            t.n[1] = float(n.y);
            t.n[2] = float(n.z);
            t.rgba[0] = float(tokens.raised.redF());
            t.rgba[1] = float(tokens.raised.greenF());
            t.rgba[2] = float(tokens.raised.blueF());
            t.rgba[3] = 0.35f;
            result.scene.triangles << t;
            result.triangleOwner << "facet " + facet.sourceLabel;
        }
    }
    return result;
}

QString ownerAtLine(const DatafileScene &d, int line)
{
    return d.lineOwners.value(line);
}

double datafileUnitScale(const QString &lengthUnit)
{
    const double metres = toSI(Quantity::Length, lengthUnit, 1.0);
    if (!std::isfinite(metres) || metres <= 0)
        return 1.0;
    return metres;
}

void scaleDatafileScene(DatafileScene &d, double scale)
{
    for (auto &t : d.scene.triangles) {
        for (int i = 0; i < 3; ++i) {
            for (int k = 0; k < 3; ++k)
                t.p[i][k] *= float(scale);
        }
    }
    for (auto &line : d.scene.lines) {
        for (auto &value : line)
            value *= float(scale);
    }
    for (int k = 0; k < 3; ++k) {
        d.scene.low[k] *= scale;
        d.scene.high[k] *= scale;
    }
}

void listOwners(DatafileScene &d)
{
    static const QStringList kinds={"parameter ","constraint ","boundary ","quantity ","method instance ","header array "};
    QVector<QPair<int,QString>> declared;
    for(auto it=d.ownerLines.cbegin();it!=d.ownerLines.cend();++it)
        for(const auto &kind:kinds)
            if(it.key().startsWith(kind))
                declared<<qMakePair(it.value().first,it.key());
    std::sort(declared.begin(),declared.end());
    d.declared.clear();
    for(const auto &entry:declared)
        d.declared<<entry.second;
    QStringList owners=d.ownerLines.keys();
    owners.sort();
    d.treeSignature=d.summary+owners;
}

const GeneratedText *GeneratedCache::find(const QString &designHash) const
{
    if (has && held == designHash)
        return &value;
    return nullptr;
}

void GeneratedCache::store(const QString &designHash, const GeneratedText &text)
{
    held = designHash;
    value = text;
    has = true;
}

const GeneratedText &GeneratedCache::get(const QString &designHash, const std::function<GeneratedText()> &generate)
{
    if (const auto *hit = find(designHash))
        return *hit;
    ++count;
    store(designHash, generate());
    return value;
}

// Moved from designpanel.cpp so the unit suite can test what Save writes.
GeneratedText generatedTextFor(const FluidDesign &design)
{
    return design.features.isEmpty()?GeneratedText():generatedTextOf(generate(design));
}

GeneratedText generatedTextOf(const GeneratedStudy &study)
{
    GeneratedText result;
    result.errors=study.errors;result.warnings=study.warnings;
    if(study.errors.isEmpty()) {
        result.text=emitDatafile(study);
        result.l0=study.scales.L0;
    }
    return result;
}

QByteArray composeDatafile(const FluidDesign &design,const GeneratedText &generated,QStringList *problems)
{
    // D-259: a design holding only imported references still has a design
    // block; without it Save wrote an empty file and lost the import.
    if(problems)
        *problems<<generated.errors;
    return writeDesignFile(design.userText,generated.text,design.hasGeometry()?&design:nullptr,problems);
}
}
