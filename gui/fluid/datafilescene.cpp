// gui/fluid/datafilescene.cpp
#include "datafilescene.h"
#include "vanefield.h"
#include "orbit.h"
#include "evaluator.h"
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

// Hand-authored V25 owns BO and AX/AY/AZ. Preserve its declarations and
// procedures byte for byte. Design contributes removable header/read blocks.
bool handVaneField(const QByteArray &source)
{
    if(!source.contains("vanetank-zero-thickness.fe -- Phase A CLI hand reference")||
        source.contains("parameter vf_scale = "))return false; // already unlinked into ordinary source
    auto text=source;
    text.replace("\r\n","\n");
    return text.contains("\nquantity accel energy method facet_vector_integral global\nvector_integrand:\n"
        "q1: -BO*(AX*x+AY*y+AZ*z)^2/2*AX\nq2: -BO*(AX*x+AY*y+AZ*z)^2/2*AY\n"
        "q3: -BO*(AX*x+AY*y+AZ*z)^2/2*AZ\n");
}

void importVaneField(FluidDesign &d)
{
    if(!handVaneField(d.userText))return;
    auto literal=[&](QByteArray name){
        const auto key="\nparameter "+name+" = ";
        const auto at=d.userText.indexOf(key);
        if(at<0)return QString();
        auto line=d.userText.mid(at+key.size()).split('\n').first().trimmed();
        bool ok=false;
        const double value=line.toDouble(&ok);
        return ok&&std::isfinite(value)?QString::fromLatin1(line):QString();
    };
    d.gravity.bond=literal("BO");
    auto opposite=[&](QByteArray name){
        const auto value=literal(name);
        return value.isEmpty()?QString():QString::number(-value.toDouble(),'g',17);
    };
    // D-186: liquid settling is opposite to the hand file's gas acceleration.
    d.gravity.direction={opposite("AX"),opposite("AY"),opposite("AZ")};
}

namespace {
QByteArray vaneLoads(const FluidDesign &d,QStringList &errors)
{
    Evaluator e(d);
    auto value=[&](const QString &s){
        QString why;
        const double v=e.value(s,&why).value_or(NAN);
        if(!std::isfinite(v))errors<<"Invalid vane field input "+s+" "+why;
        return v;
    };
    auto vector=[&](Vec3Expr v){return Vec3{value(v.x),value(v.y),value(v.z)};};
    auto direction=[&](Vec3Expr v){
        auto a=vector(v);
        if(!(norm(a)>0)||!std::isfinite(norm(a)))errors<<"Vane field directions must be finite and nonzero";
        return unit(a);
    };
    const auto &a=d.acceleration;
    const bool si=d.units.system=="si";
    const bool gradient=a.model=="gradient"||a.model=="both";
    const bool uniform=d.gravity.enabled&&(a.model.isEmpty()||a.model=="uniform"||a.model=="both");
    const auto g=uniform?direction(d.gravity.direction):Vec3{0,0,-1};
    const double length=si?toSI(Quantity::Length,d.units.length,1):value(d.units.lengthScale);
    if(!(length>0)||!std::isfinite(length))errors<<"Vane field needs a positive length scale";
    // The reference is a gas bubble, unit nondimensional tension, RD=1.
    // One model coordinate equals one selected length unit in SI mode.
    double scale=1;
    if(si){
        const FluidSpec *liquid=nullptr;
        for(const auto &f:d.fluids)if(!f.ambient){liquid=&f;break;}
        if(!liquid||!d.ambient())errors<<"Vane field needs liquid and gas properties";
        else {
            const double rho=toSI(Quantity::Density,d.units.density,value(liquid->density));
            const double gas=toSI(Quantity::Density,d.units.density,value(d.ambient()->density));
            const double sigma=toSI(Quantity::Tension,d.units.tension,value(liquid->tension));
            scale=(rho-gas)*length*length/sigma;
            if(!(rho>gas&&gas>=0&&sigma>0&&scale>0&&std::isfinite(scale)))
                errors<<"Vane field requires a denser liquid, nonnegative gas density and positive surface tension";
        }
    }
    const double bond=uniform?value(si?d.gravity.magnitude:d.gravity.bond)*scale:0;
    if(si&&bond<0)errors<<"Gravity magnitude cannot be negative";
    if(a.spin.enabled)errors<<"The hand vane model does not implement steady spin";
    auto num=[&](double x){
        if(!std::isfinite(x))errors<<"Nonfinite vane load";
        return QByteArray::number(x,'g',17);
    };
    QByteArray header;
    auto param=[&](QByteArray key,double x){header+="parameter "+key+" = "+num(x)+"\n";};
    param("vf_si",si);param("vf_scale",scale);param("vf_length",length);
    if(gradient){
        const auto axis=direction(a.axis),normal=direction(a.normal),cm=vector(a.cm);
        double mu=NAN,radius=NAN;
        for(const auto &b:orbitBodies())if(a.body==b.name){mu=b.mu;radius=b.radius;}
        if(!a.mu.isEmpty())mu=value(a.mu);
        if(!a.bodyRadius.isEmpty())radius=value(a.bodyRadius);
        const double w=a.omega.isEmpty()?orbitOmega(mu,radius,value(a.altitude)):value(a.omega);
        if(!(w>=0))errors<<"Invalid orbital rate";
        param("gg_ax",axis.x);param("gg_ay",axis.y);param("gg_az",axis.z);
        param("gg_nx",normal.x);param("gg_ny",normal.y);param("gg_nz",normal.z);
        param("gg_cx",cm.x);param("gg_cy",cm.y);param("gg_cz",cm.z);
        param("gg_k",a.coefficient=="published"?1:.5);param("gg_t",a.tidal=="full");
        // Negative gas density contrast, as in zerovanegen.cpp.
        param("ggbond_gas",-scale*length*w*w);
        header+="quantity ggrad_gas energy method facet_vector_integral global\nvector_integrand:\n";
        const QByteArray s="(gg_ax*(x-gg_cx)+gg_ay*(y-gg_cy)+gg_az*(z-gg_cz))";
        const QByteArray m="(gg_nx*(x-gg_cx)+gg_ny*(y-gg_cy)+gg_nz*(z-gg_cz))";
        for(int k=0;k<3;k++){
            const char coord="xyz"[k];
            header+="q"+QByteArray::number(k+1)+": ggbond_gas*(-gg_k*"+s+"^3*gg_a"+coord+"+gg_t*"+m+"^3*gg_n"+coord+"/6)\n";
        }
    }
    // Keep the reference's kick, ramp and report procedures on their native variables.
    return header+"read\n{ BO := "+num(bond)+"; AX := "+num(-g.x)+"; AY := "+num(-g.y)+"; AZ := "+num(-g.z)+"; recalc; }\n";
}
}

QByteArray composeDatafile(const FluidDesign &design,const GeneratedText &generated,QStringList *problems)
{
    // D-259: a design holding only imported references still has a design
    // block; without it Save wrote an empty file and lost the import.
    if(problems)
        *problems<<generated.errors;
    if(!design.hasGeometry()&&!design.userText.isEmpty()){
        auto original=FluidDesign::empty();
        // Imported documents and their default materials get fresh IDs.
        // Ignore identity when deciding if a plain file needs metadata.
        original.id=design.id;original.name=design.name;
        for(int i=0;i<original.fluids.size()&&i<design.fluids.size();i++)
            original.fluids[i].id=design.fluids[i].id;
        original.userText=design.userText;
        importVaneField(original);
        const auto current=design.toJson(),base=original.toJson();
        const bool changed=current["gravity"]!=base["gravity"]||current["acceleration"]!=base["acceleration"]||
            current["units"]!=base["units"];
        if(changed&&handVaneField(design.userText)){
            QStringList errors;
            const auto loads=vaneLoads(design,errors);
            if(problems)*problems<<errors;
            return writeDesignFile(design.userText,errors.isEmpty()?loads:QByteArray(),&design,problems);
        }
        if(changed&&problems)
            *problems<<"This source-only datafile has no supported field mapping. Edit its loads in the datafile or add Design geometry.";
        // Study, mesh, material and other form edits still belong to Design.
        // Retain them on reopen even when the user owns the mesh and equations.
        if(current!=base)return writeDesignFile(design.userText,{},&design,problems);
    }
    return writeDesignFile(design.userText,generated.text,design.hasGeometry()?&design:nullptr,problems);
}
}
