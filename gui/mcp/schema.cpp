#include "schema.h"
#include <cmath>
namespace Mcp {
QJsonObject objectSchema(const QJsonObject &properties,const QStringList &required)
{ return {{"type","object"},{"properties",properties},{"required",QJsonArray::fromStringList(required)},{"additionalProperties",false}}; }
QJsonObject prop(const QString &type,const QString &description) { return {{"type",type},{"description",description}}; }
QJsonObject enumProp(const QStringList &values,const QString &description)
{ auto p=prop("string",description); p["enum"]=QJsonArray::fromStringList(values); return p; }
bool validateArgs(const QJsonObject &schema,const QJsonObject &args,QString *error)
{
    error->clear();
    for(const auto &v:schema.value("required").toArray()) if(!args.contains(v.toString())) { *error="Missing required argument: "+v.toString(); return false; }
    const auto properties=schema.value("properties").toObject();
    for(auto it=args.begin();it!=args.end();++it) {
        if(!properties.contains(it.key())) {
            if(schema.value("additionalProperties")==QJsonValue(false)) { *error="Unknown argument: "+it.key(); return false; }
            continue;
        }
        const auto p=properties.value(it.key()).toObject(); const auto v=it.value();
        auto matches=[&](const QString &type) { return type.isEmpty() || (type=="string" && v.isString()) || (type=="number" && v.isDouble()) ||
            (type=="integer" && v.isDouble() && v.toDouble()==std::floor(v.toDouble())) ||
            (type=="boolean" && v.isBool()) || (type=="object" && v.isObject()) || (type=="array" && v.isArray()) || (type=="null" && v.isNull()); };
        bool ok=false;
        if(p.value("type").isArray()) { for(const auto &type:p.value("type").toArray()) ok=matches(type.toString()) || ok; }
        else ok=matches(p.value("type").toString());
        if(p.contains("enum") && !p.value("enum").toArray().contains(v)) ok=false;
        if(!ok) { *error="Invalid argument: "+it.key(); return false; }
    }
    return true;
}
QJsonValue compactNumber(const QString &engineDecimal,bool full)
{
    if(full) return engineDecimal;
    bool ok=false; const double value=engineDecimal.toDouble(&ok);
    if(!ok || !std::isfinite(value)) return QJsonValue(QJsonValue::Null);
    return QString::number(value,'g',10).toDouble();
}
QJsonObject table(const QStringList &columns,const QMap<QString,QString> &units,const QVector<QJsonArray> &rows)
{
    QJsonObject u; for(auto it=units.begin();it!=units.end();++it) u[it.key()]=it.value();
    QJsonArray r; for(const auto &row:rows) r.append(row);
    return {{"columns",QJsonArray::fromStringList(columns)},{"units",u},{"rows",r}};
}
}
