#include "historypolicy.h"
#include "commandhistory.h"
#include <QJsonArray>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace HistoryPolicy {
// D-269: a reloaded dump has the same coordinates, but the engine recomputes
// energies and volumes and starts replay without its earlier optimizer state,
// so numbers agree closely, not exactly. Structure must match.
bool matches(const QJsonValue &a,const QJsonValue &b,QString key)
{
    if(a==b) return true;
    if(a.isString() && b.isString()) {
        if(key!="total_energy" && key!="total_area" && key!="volume" &&
           key!="target_volume" && key!="pressure" && key!="scale_limit" && key!="value") return false;
        bool x=false,y=false;
        const double p=a.toString().toDouble(&x),q=b.toString().toDouble(&y);
        return x && y && std::abs(p-q)<=1e-9*std::max(std::abs(p),std::abs(q))+1e-12;
    }
    if(a.isArray() && b.isArray()) {
        const auto l=a.toArray(),r=b.toArray();
        if(l.size()!=r.size()) return false;
        for(int i=0;i<l.size();++i) if(!matches(l.at(i),r.at(i),key)) return false;
        return true;
    }
    if(a.isObject() && b.isObject()) {
        const auto l=a.toObject(),r=b.toObject();
        if(l.keys()!=r.keys()) return false;
        for(auto i=l.begin();i!=l.end();++i) {
            auto field=i.key();
            if(field=="value" && l["type"]!="real") field.clear();
            if(!matches(i.value(),r.value(i.key()),field)) return false;
        }
        return true;
    }
    return false;
}

// Only complete built-in operations and literal edits. Never replay a program,
// prompt, file command, expression or redefinable single-letter macro.
QString replayCommand(const QString &command,const QJsonObject &state)
{
    const auto text=command.trimmed();
    static const QRegularExpression shortForm("^(g|r|u|V)(?:[ \\t]+([0-9]+))?$");
    const auto match=shortForm.match(text);
    if(match.hasMatch() && state.value("redefined_letters").isArray() &&
       !state.value("redefined_letters").toArray().contains(match.captured(1))) {
        if(match.captured(1)=="g") return "go "+(match.captured(2).isEmpty()?QString("1"):match.captured(2));
        if(match.captured(2).isEmpty()) return "'"+match.captured(1)+"'";
    }
    static const QRegularExpression operation(QRegularExpression::anchoredPattern(
        R"((?:go[ \t]+[0-9]+|'[rgutV]'|hessian|hessian_seek|equiangulate|recalc|(?:conj_grad|hessian_normal|area_normalization) (?:on|off)))"));
    if(operation.match(text).hasMatch()) return text;
    // A name of the user takes the place of the solve command (D-285).
    static const QRegularExpression solve(QRegularExpression::anchoredPattern("solve(?:[ \\t]+[0-9]+)?"));
    if(solve.match(text).hasMatch() && state.value("second_order").toObject().value("solve_name_taken")==QJsonValue(false))
        return text;
    static const QRegularExpression assignment(QRegularExpression::anchoredPattern(
        R"(([a-zA-Z_]\w*|body\[[0-9]+\]\.(?:target|pressure)|vertex\[[0-9]+\]\.[xyz])[ \t]*:=[ \t]*[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?)"));
    const auto edit=assignment.match(text);
    if(!edit.hasMatch()) return {};
    const auto name=edit.captured(1);
    if(name.contains('[') || name=="scale" || name=="scale_limit" || name=="gravity_constant") return text;
    return {};
}

bool neutralCommand(const CommandHistory::Record &r)
{
    static const QRegularExpression dump(QRegularExpression::anchoredPattern(R"re(dump "[^"\r\n]+")re"));
    if(r.kind==CommandHistory::Kind::Camera ||
       ((r.origin=="Save snapshot" || r.origin=="Autosave" || r.origin=="Checkpoint") &&
        dump.match(r.command).hasMatch())) return true;
    // Only complete reports with literals or known built-in fields.
    static const QRegularExpression report(QRegularExpression::anchoredPattern(
        R"re((?:print[ \t]+[+-]?[0-9]+(?:\.[0-9]+)?)re"
        R"re(|(?:print|printf)[ \t]+"(?:[^"\\\r\n]|\\n)*"(?:[ \t]*,[ \t]*(?:total_energy|total_area))?)re"
        R"re(|print (?:total_energy|total_area|view_matrix)(?: >>> "[^"\\\r\n]+")?)re"
        R"re(|list[ \t]+(?:vertex|vertices|edges?|facets?|body|bodies)(?: where id < [0-9]+)?)re"
        R"re(|help(?:[ \t]+\w+)?))re"));
    return report.match(r.command.trimmed()).hasMatch();
}

bool resultsNeutral(const CommandHistory::Record &r,bool single)
{
    if(!single || r.group!=r.id || r.stopRequested || r.outcome!="ok" ||
       r.generation!=r.endGeneration || r.disposable) return false;
    static const QRegularExpression dump(QRegularExpression::anchoredPattern(R"re(dump "[^"\r\n]+")re"));
    // History's own state dump, the display switch and Results' own reads.
    if((r.kind==CommandHistory::Kind::SavedState && dump.match(r.command).hasMatch()) ||
       (r.kind==CommandHistory::Kind::Display && r.command=="autodisplay on") ||
       r.dependency==CommandHistory::Dependency::Results) return true;
    return neutralCommand(r);
}

Decision decide(const CommandHistory::Record &r,bool single,bool live,
                const QJsonObject &before,const QJsonObject &after)
{
    if(!live) return {Boundary,{}};
    if(!single || r.group!=r.id || r.stopRequested || r.outcome!="ok" ||
       r.generation!=r.endGeneration || before["detail_truncated"].toBool() ||
       after["detail_truncated"].toBool()) return {Save,{}};
    if(before==after) {
        if(neutralCommand(r)) return {Ignore,{}};
    }
    const auto command=replayCommand(r.command,before);
    return command.isEmpty()?Decision{Save,{}}:Decision{Replay,command};
}
}
