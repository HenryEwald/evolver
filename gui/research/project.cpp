#include "project.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include "testwritepolicy.h"
#include <QSet>
#include <cmath>
namespace Research {
namespace {
QJsonValue decode(const QByteArray &bytes) { return QJsonDocument::fromJson("["+bytes+"]").array().at(0); }
QByteArray encode(const QJsonValue &v) { auto bytes=QJsonDocument(QJsonArray{v}).toJson(QJsonDocument::Compact); return bytes.mid(1,bytes.size()-2); }
void white(const QByteArray &s,int &i) { while(i<s.size() && (s[i]==' ' || s[i]=='\n' || s[i]=='\r' || s[i]=='\t')) ++i; }
int endValue(const QByteArray &s,int start) {
    int depth=0; bool string=false,escape=false;
    for(int i=start;i<s.size();++i) {
        const char c=s[i];
        if(string) { if(escape) escape=false; else if(c=='\\') escape=true; else if(c=='"') { string=false; if(!depth) return i+1; } continue; }
        if(c=='"') string=true;
        else if(c=='{' || c=='[') ++depth;
        else if(c=='}' || c==']') { if(!depth) return i; if(--depth==0) return i+1; }
        else if(!depth && (c==',' || c==' ' || c=='\n' || c=='\r' || c=='\t')) return i;
    } return s.size();
}
// Qt sorts object keys. Retain the loaded ordering recursively, including
// unknown nested fields; a semantically unchanged file keeps every byte.
QByteArray ordered(const QByteArray &raw,const QJsonValue &value) {
    if(raw.isEmpty()) return encode(value);
    const auto before=decode(raw); if(before==value) return raw;
    if(before.isObject() && value.isObject()) {
        const auto object=value.toObject(); QSet<QString> seen; QList<QByteArray> fields; int i=1;
        while(i<raw.size()) {
            white(raw,i); if(i>=raw.size() || raw[i]=='}') break;
            const int keyEnd=endValue(raw,i); const auto keyBytes=raw.mid(i,keyEnd-i); const auto key=decode(keyBytes).toString();
            i=keyEnd; white(raw,i); ++i; white(raw,i); const int end=endValue(raw,i);
            if(object.contains(key)) { fields.append(keyBytes+": "+ordered(raw.mid(i,end-i),object[key])); seen.insert(key); }
            i=end; white(raw,i); if(i<raw.size() && raw[i]==',') ++i;
        }
        for(auto p=object.begin();p!=object.end();++p) if(!seen.contains(p.key())) fields.append(encode(p.key())+": "+encode(p.value()));
        return "{\n  "+fields.join(",\n  ")+"\n}";
    }
    if(before.isArray() && value.isArray()) {
        QList<QByteArray> previous,items; int i=1;
        while(i<raw.size()) { white(raw,i); if(i>=raw.size() || raw[i]==']') break; const int end=endValue(raw,i); previous.append(raw.mid(i,end-i)); i=end; white(raw,i); if(i<raw.size() && raw[i]==',') ++i; }
        const auto array=value.toArray();
        for(int n=0;n<array.size();++n) {
            QByteArray old=n<previous.size()?previous[n]:QByteArray();
            const auto id=array[n].toObject()["id"].toString();
            if(!id.isEmpty()) for(const auto &candidate:previous) if(decode(candidate).toObject()["id"]==id) { old=candidate; break; }
            items.append(ordered(old,array[n]));
        } return "[\n"+items.join(",\n")+"\n]";
    } return encode(value);
}
void put(QJsonObject &o,const QString &key,const QJsonValue &value,const QJsonValue &empty={}) { if(o.contains(key) || value!=empty) o[key]=value; }
QStringList strings(const QJsonValue &v) { QStringList out; for(const auto &item:v.toArray()) out.append(item.toString()); return out; }
QJsonObject targetJson(const Target &t) {
    auto o=t.original;
    put(o,"id",t.id,QString()); put(o,"chapter",t.chapter,QString()); put(o,"tool",t.tool,QString()); put(o,"what",t.what,QString()); put(o,"result",t.result,QString()); put(o,"status",t.status,QString());
    put(o,"review",t.review.isEmpty()?QJsonValue(QJsonValue::Null):QJsonValue(t.review));
    put(o,"figures",QJsonArray::fromStringList(t.figures),QJsonArray{}); put(o,"variants",QJsonArray::fromStringList(t.variants),QJsonArray{});
    put(o,"published",t.published,QJsonObject{}); put(o,"trace",t.trace.isEmpty()?QJsonValue(QJsonValue::Null):QJsonValue(t.trace));
    auto gate=t.gate.original; put(gate,"kind",t.gate.kind,QString());
    if(!gate["tolerance"].isObject()) put(gate,"tolerance",t.gate.tolerance?QJsonValue(*t.gate.tolerance):QJsonValue(QJsonValue::Null));
    put(gate,"fixed_at",t.gate.fixedAt.isEmpty()?QJsonValue(QJsonValue::Null):QJsonValue(t.gate.fixedAt)); put(o,"gate",gate,QJsonObject{});
    return o;
}
bool number(const QJsonValue &value,double *out) {
    bool ok=value.isDouble(); *out=ok?value.toDouble():value.toString().toDouble(&ok); return ok && std::isfinite(*out);
}
Evaluation gateEvaluation(const Target &target,const QJsonObject &gate,const QJsonObject &result) {
    const auto kind=gate["kind"].toString();
    if(kind=="review") return {"needs_review","human review required"};
    if(kind=="overlay_approved") return target.trace["approved_by"].toString().trimmed().isEmpty()?Evaluation{"needs_review","trace overlay approval required"}:Evaluation{"matched","trace overlay approved"};
    const auto metrics=result["metrics"].toObject();
    if(kind=="topology_class") {
        const auto actual=result["topology_class"],reference=target.published["class"];
        if(actual.isUndefined() || actual.isNull() || reference.isUndefined() || reference.isNull()) return {"needs_review","machine-readable topology class/reference required"};
        return {actual==reference?"matched":"discrepancy","topology class comparison"};
    }
    if(kind=="interval_overlap") {
        const auto a=result["interval"].toArray(); double lo,hi,rl,rh;
        if(a.size()!=2 || !number(a[0],&lo) || !number(a[1],&hi) || !number(target.published["low"],&rl) || !number(target.published["high"],&rh) || lo>hi || rl>rh) return {"needs_review","valid result/reference intervals required"};
        return {std::max(lo,rl)<=std::min(hi,rh)?"matched":"discrepancy","interval overlap comparison"};
    }
    if(kind!="abs" && kind!="rel") return {"needs_review","unsupported gate kind: "+kind};
    const auto tolerances=gate["tolerance"];
    if(tolerances.isNull() || tolerances.isUndefined()) return {"needs_review","tolerance not fixed yet"};
    if(metrics.isEmpty()) return {"needs_review","numeric metrics required"};
    QStringList keys=metrics.keys(); if(tolerances.isObject()) { keys=tolerances.toObject().keys(); if(keys.isEmpty()) return {"needs_review","tolerance not fixed yet"}; }
    bool mismatch=false;
    for(const auto &key:keys) {
        const auto metric=metrics[key].toObject(); double value,reference,tolerance;
        const auto expected=target.published["value"].isUndefined()?metric["reference"]:target.published["value"];
        if(!number(tolerances.isObject()?tolerances.toObject()[key]:tolerances,&tolerance) || tolerance<0) return {"needs_review","invalid tolerance: "+key};
        if(!number(metric["value"],&value) || !number(expected,&reference)) return {"needs_review","finite metric/reference required: "+key};
        const auto unit=metric["unit"].toString(),refUnit=target.published["unit"].toString(metric["reference_unit"].toString());
        if(unit.isEmpty() || unit!=refUnit) return {"needs_review","matching metric/reference units required: "+key};
        double difference=std::abs(value-reference);
        if(kind=="rel") { if(reference==0 && difference!=0) mismatch=true; else if(reference!=0) difference/=std::abs(reference); }
        const bool strict=gate["criteria"].toString().contains('<'); mismatch=mismatch || (strict?difference>=tolerance:difference>tolerance);
    }
    return {mismatch?"discrepancy":"matched","all required numeric metrics compared"};
}
}
std::optional<Project> loadProject(const QString &directory,QString *error) {
    error->clear(); QFile file(QDir(directory).filePath("research.json"));
    if(!file.open(QIODevice::ReadOnly) || file.size()>16*1024*1024) { *error="Cannot read bounded research.json: "+file.errorString(); return {}; }
    const auto bytes=file.readAll(); QJsonParseError parse; const auto document=QJsonDocument::fromJson(bytes,&parse); const auto o=document.object();
    if(parse.error!=QJsonParseError::NoError || !document.isObject() || o["kind"]!="evolver-research-project" || o["format_version"]!=1 || o["id"].toString().isEmpty() || !o["targets"].isArray()) { *error="Invalid research project v1: "+parse.errorString(); return {}; }
    Project p; p.directory=QDir(directory).absolutePath(); p.original=o; p.originalBytes=bytes; p.id=o["id"].toString(); p.title=o["title"].toString(); p.source=o["source"].toObject(); p.budget=o["budget"].toObject(); p.assumptions=o["assumptions"].toArray(); p.discrepancies=o["discrepancies"].toArray(); QSet<QString> ids;
    for(const auto &v:o["targets"].toArray()) {
        const auto t=v.toObject(); Target target; target.original=t; target.id=t["id"].toString();
        if(target.id.isEmpty() || ids.contains(target.id) || !t["gate"].isObject()) { *error="Invalid/duplicate target or missing gate"; return {}; } ids.insert(target.id);
        target.chapter=t["chapter"].toString(); target.tool=t["tool"].toString(); target.what=t["what"].toString(); target.result=t["result"].toString(); target.status=t["status"].toString(); target.review=t["review"].toString(); target.figures=strings(t["figures"]); target.variants=strings(t["variants"]); target.published=t["published"].toObject(); target.trace=t["trace"].toObject();
        target.gate.original=t["gate"].toObject(); target.gate.kind=target.gate.original["kind"].toString(); target.gate.fixedAt=target.gate.original["fixed_at"].toString(); if(target.gate.original["tolerance"].isDouble()) target.gate.tolerance=target.gate.original["tolerance"].toDouble(); p.targets.append(target);
    } return p;
}
QByteArray projectBytes(const Project &p) {
    auto object=p.original; object["kind"]="evolver-research-project"; object["format_version"]=1; object["id"]=p.id; put(object,"title",p.title,QString()); put(object,"source",p.source,QJsonObject{}); put(object,"budget",p.budget,QJsonObject{}); put(object,"assumptions",p.assumptions,QJsonArray{}); put(object,"discrepancies",p.discrepancies,QJsonArray{});
    QJsonArray targets; for(const auto &t:p.targets) targets.append(targetJson(t)); object["targets"]=targets;
    if(!p.originalBytes.isEmpty() && object==p.original) return p.originalBytes;
    auto raw=p.originalBytes; const QByteArray bom=QByteArray::fromHex("efbbbf"); const bool hasBom=raw.startsWith(bom); if(hasBom) raw.remove(0,3);
    return (hasBom?bom:QByteArray())+ordered(raw.trimmed(),object)+"\n";
}
bool saveProject(const Project &p,QString *error) {
    error->clear(); QSet<QString> ids; for(const auto &t:p.targets) { if(t.id.isEmpty() || ids.contains(t.id)) { *error="Invalid/duplicate target ID"; return false; } ids.insert(t.id); }
    const auto path=QDir(p.directory).filePath("research.json");
    if(TestWritePolicy::writeRefused(path,error)) return false;
    QFile current(path);
    if((!current.exists() && !p.originalBytes.isEmpty()) || (current.exists() && (!current.open(QIODevice::ReadOnly) || current.size()>16*1024*1024 || current.readAll()!=p.originalBytes))) { *error="research.json changed on disk; reload before saving"; return false; }
    current.close(); const auto bytes=projectBytes(p); if(!p.originalBytes.isEmpty() && bytes==p.originalBytes) return true; QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()) { *error="Cannot save research.json: "+file.errorString(); return false; } return true;
}
Evaluation evaluateTarget(const Target &target,const QJsonObject &resultFile) {
    auto gate=target.gate.original; gate["kind"]=target.gate.kind;
    if(!gate["tolerance"].isObject()) gate["tolerance"]=target.gate.tolerance?QJsonValue(*target.gate.tolerance):QJsonValue(QJsonValue::Null);
    if(resultFile.contains("target") && resultFile["target"]!=target.id) return {"needs_review","result target mismatch"};
    if(QStringList{"failed","cancelled","partial"}.contains(resultFile["status"].toString())) return {"needs_review","result did not complete successfully"};
    if(!target.variants.isEmpty()) {
        Evaluation all{"matched","all required variants matched"}; auto single=target; single.variants.clear();
        for(const auto &variant:target.variants) {
            const auto evidence=resultFile["variants"].toObject()[variant];
            const auto e=evidence.isObject()?evaluateTarget(single,evidence.toObject()):Evaluation{"needs_review","missing variant: "+variant};
            if(e.status=="discrepancy" || (e.status!="matched" && all.status=="matched")) all={e.status,variant+": "+e.detail};
        } return all;
    }
    auto evaluation=gateEvaluation(target,gate,resultFile);
    for(const auto &v:gate["additional"].toArray()) { const auto additional=gateEvaluation(target,v.toObject(),resultFile); if(additional.status=="discrepancy") evaluation=additional; else if(additional.status!="matched" && evaluation.status=="matched") evaluation=additional; }
    return evaluation;
}
}
