#include "evaluator.h"
#include "units.h"
#include <QRegularExpression>
#include <QSet>
#include <functional>
#include <cmath>
namespace Fluid {
static QStringList identifiers(const QString &text) {
    static const QRegularExpression re("(?<![A-Za-z_0-9.])[A-Za-z_][A-Za-z_0-9]*");
    QStringList result; auto i=re.globalMatch(text);
    while(i.hasNext())result.append(i.next().captured().toLower());
    return result;
}
QStringList Evaluator::undefined(const QString &text) const {
    static const QSet<QString> allowed{"pi","e","sqr","sqrt","sin","cos","tan","asin","acos","atan","atan2","sinh","cosh","tanh","asinh","acosh","atanh","exp","log","ln","abs","ceil","floor","max","min","maximum","minimum","pow","elliptick","elliptice"};
    QSet<QString> names;for(const auto &p:model.parameters)names.insert(p.name.toLower());
    QStringList result;
    for(const auto &name:identifiers(text))if(!names.contains(name)&&!allowed.contains(name))result.append("undefined name "+name);
    return result;
}
Evaluator::Evaluator(const FluidDesign &d):model(Authoring::ModelDocument::linearSoapFilm()),unit(effectiveUnits(d.units).length) {
    QMap<QString,QString> defs;
    for(const auto &p:d.parameters) {
        if(defs.contains(p.name.toLower()))problems.append("duplicate parameter "+p.name);
        defs[p.name.toLower()]=p.expression;
        Authoring::Parameter param;param.authorId=p.id;param.name=p.name;param.value=p.expression;model.parameters.append(param);
    }
    QMap<QString,int> visited; QStringList path;
    std::function<void(const QString &)> walk=[&](const QString &name) {
        if(visited[name]==2)return;
        if(visited[name]==1) {problems.append("circular parameter definition: "+path.mid(path.indexOf(name)).join(" -> ")+" -> "+name);return;}
        visited[name]=1;path.append(name);
        for(const auto &dep:identifiers(defs[name]))if(defs.contains(dep))walk(dep);
        path.removeLast();visited[name]=2;
    };
    for(auto i=defs.cbegin();i!=defs.cend();++i) {walk(i.key());for(const auto &why:undefined(i.value()))problems.append("parameter "+i.key()+": "+why);}
    if(problems.isEmpty())for(const auto &p:model.parameters) {
        const auto v=model.advisoryValue(p.name);
        if(!v||!std::isfinite(*v))problems.append("non-numeric parameter "+p.name);
    }
}
std::optional<double> Evaluator::value(const QString &text,QString *why) const {
    if(why)why->clear();
    const QStringList errors=problems+undefined(text);
    if(!errors.isEmpty()){if(why)*why=errors.join("; ");return std::nullopt;}
    const auto result=model.advisoryValue(text);
    if(!result||!std::isfinite(*result)) {if(why)*why="non-numeric design expression: "+text;return std::nullopt;}
    return result;
}
std::optional<double> Evaluator::length(const QString &text,QString *why) const {
    const auto v=value(text,why);if(!v)return std::nullopt;
    const double result=toSI(Quantity::Length,unit,*v);
    if(!std::isfinite(result)){if(why)*why="unknown length unit "+unit;return std::nullopt;}
    return result;
}
QStringList Evaluator::diagnostics() const {return problems;}
}
