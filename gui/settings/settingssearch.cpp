// gui/settings/settingssearch.cpp: D-275 settings search (plan Task 7).
#include "settings/settingssearch.h"
#include "settings/settingsstore.h"
#include <QColor>
#include <QRegularExpression>
#include <QUrl>
#include <algorithm>

namespace Settings {

namespace {
// Each group lists words that find one another.
const QList<QStringList> &synonyms()
{
    static const QList<QStringList> table={
        {"colour","color"},
        {"dark","theme"},
        {"light","theme"},
        {"digits","precision"},
        {"zoom","scale"},
        {"orbit","rotate","mouse"},
        {"key","shortcut"},
        {"font","text"},
        {"animation","motion"},
        {"wire","wireframe","edges"},
    };
    return table;
}

QStringList alternatives(const QString &word)
{
    QStringList out{word};
    for(const auto &group : synonyms())
        if(group.contains(word)) for(const auto &w : group) if(!out.contains(w)) out<<w;
    return out;
}

// (start, length) of every word in text that starts with one of the alternatives.
QList<QPair<int,int>> spans(const QString &text,const QStringList &alts)
{
    static const QRegularExpression wordRe(QStringLiteral("[\\p{L}\\p{N}]+"));
    QList<QPair<int,int>> out;
    auto it=wordRe.globalMatch(text);
    while(it.hasNext()) {
        const auto m=it.next();
        const auto word=m.captured();
        for(const auto &a : alts)
            if(word.startsWith(a,Qt::CaseInsensitive)) { out<<qMakePair(int(m.capturedStart()),int(a.size()));break; }
    }
    return out;
}

QJsonValue stateAt(const QJsonObject &state,const QString &path)
{
    QJsonValue v=state;
    for(const auto &part : path.split('.')) {
        if(!v.isObject()) return {};
        v=v.toObject().value(part);
    }
    return v;
}

bool engineModified(const Spec &spec,const QJsonObject &engineState)
{
    if(spec.statePath.isEmpty() || !spec.defaultValue.isValid()) return false;
    const auto v=stateAt(engineState,spec.statePath);
    if(v.isUndefined() || v.isNull()) return false;
    const auto value=v.toVariant();
    if(spec.type==Type::Real || spec.type==Type::Int) return value.toDouble()!=spec.defaultValue.toDouble();
    if(spec.type==Type::Bool) return value.toBool()!=spec.defaultValue.toBool();
    return value.toString()!=spec.defaultValue.toString();
}

QString categoryTitle(const QString &id)
{
    for(const auto &c : categories()) if(c.id==id) return c.title;
    return {};
}
} // namespace

QList<Match> search(const QString &query,const SettingsStore &store,const QJsonObject &engineState)
{
    bool onlyModified=false,onlyEngine=false,onlyRestart=false;
    QStringList words;
    for(const auto &token : query.split(' ',Qt::SkipEmptyParts)) {
        const auto t=token.toLower();
        if(t=="@modified") onlyModified=true;
        else if(t=="@engine") onlyEngine=true;
        else if(t=="@restart") onlyRestart=true;
        else words<<t;
    }

    QList<Match> out;
    for(const auto &spec : all()) {
        if(onlyEngine && spec.scope!=Scope::Engine) continue;
        if(onlyRestart && spec.scope!=Scope::EngineStartup) continue;
        if(onlyModified) {
            const bool modified=spec.scope==Scope::Engine?engineModified(spec,engineState):store.isModified(spec.key);
            if(!modified) continue;
        }
        Match match;match.spec=&spec;
        QString choiceText;
        for(const auto &c : spec.choices) choiceText+=c.label+' ';
        const auto category=categoryTitle(spec.category);
        bool all=true;
        for(const auto &word : words) {
            const auto alts=alternatives(word);
            const auto inTitle=spans(spec.title,alts);
            const auto inSummary=spans(spec.summary,alts);
            int best=0;
            if(!inTitle.isEmpty()) best=inTitle.first().first==0?100:60;
            else if(!spans(spec.keywords,alts).isEmpty()) best=40;
            else if(!spans(choiceText,alts).isEmpty()) best=30;
            else if(!inSummary.isEmpty()) best=20;
            else if(!spans(category,alts).isEmpty()) best=10;
            if(best==0) { all=false;break; }
            match.score+=best;
            match.titleSpans+=inTitle;
            match.summarySpans+=inSummary;
        }
        if(all) out<<match;
    }
    std::stable_sort(out.begin(),out.end(),[](const Match &a,const Match &b) { return a.score>b.score; });
    return out;
}

} // namespace Settings

namespace Settings {

QString highlightHtml(const QString &text,QList<QPair<int,int>> spans,const QColor &background,const QColor &foreground)
{
    std::sort(spans.begin(),spans.end());
    QString out;
    int at=0;
    for(const auto &span : std::as_const(spans)) {
        int start=qMax(span.first,at),end=qMin(int(text.size()),span.first+span.second);
        if(end<=start) continue;
        // A span that overlaps the previous one starts where that one ended.
        out+=text.mid(at,start-at).toHtmlEscaped();
        out+=QString("<span style=\"background-color:%1;color:%2\">").arg(background.name(),foreground.name());
        out+=text.mid(start,end-start).toHtmlEscaped();
        out+="</span>";
        at=end;
    }
    out+=text.mid(at).toHtmlEscaped();
    return out;
}

} // namespace Settings

namespace Settings {

Link parseLink(const QString &text)
{
    Link link;
    const QString scheme="evolver-settings:";
    if(!text.startsWith(scheme,Qt::CaseInsensitive)) return link;
    QString target=QUrl::fromPercentEncoding(text.mid(scheme.size()).toUtf8()).trimmed();
    while(target.startsWith('/')) target.remove(0,1);   // tolerate evolver-settings://key
    if(target.startsWith('@')) {
        const auto id=target.mid(1);
        for(const auto &c : categories()) if(c.id==id) { link.category=id;break; }
    } else if(find(target)) {
        link.key=target;
    }
    return link;
}

Link parseLink(const QUrl &url)
{
    return parseLink(url.toString(QUrl::FullyEncoded));
}

} // namespace Settings
