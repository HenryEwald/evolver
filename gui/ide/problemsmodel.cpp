// Editor workspace (D-238): see problemsmodel.h. Row wording follows the
// mockup's Problems panel.
#include "ide/problemsmodel.h"

#include <QHash>
#include <QSet>

#include <algorithm>
#include <climits>

namespace Ide {
namespace {

QString localOrigin(const QString &code)
{
    static const QHash<QString,QString> origins{
        {"IDE-L01","datafile keyword table"},{"IDE-L02","declarations"},{"IDE-L03","topology"},
        {"IDE-L04","topology"},{"IDE-L05","topology"},{"IDE-L06","topology"},{"IDE-L07","topology"},
        {"IDE-L08","topology"},{"IDE-L09","block shape"},{"IDE-L10","method catalog"},
        {"IDE-L11","read section"},{"IDE-L12","names"}};
    return QString::fromUtf8("local · ")+origins.value(code,QStringLiteral("checks"));
}

int lineLength(const QStringList &lines,int line)
{
    QString l=lines.value(line);
    if(l.endsWith(u'\r')) l.chop(1);
    return int(l.size());
}

}

QVector<Problem> mergeProblems(const QString &text,const QVector<LintIssue> &lint,const QVector<IndexDiagnostic> &imported,
                               const PreviewOutcome &preview,const QVector<EngineMessage> &session)
{
    QVector<Problem> out;
    const QStringList lines=text.split(u'\n');
    for(const auto &i:lint) out.append({i.severity,SourceLocal,i.code,i.message,localOrigin(i.code),i.range,i.fixes});
    for(const auto &d:imported)
        out.append({d.severity==0?LintError:LintWarning,SourceLocal,d.code,d.message,QString::fromUtf8("local · importer"),d.range,{}});
    auto whole=[&](int line) {
        if(line<=0 || line>lines.size()) return Range{-1,0,-1,0};
        return Range{line-1,0,line-1,lineLength(lines,line-1)};
    };
    if(preview.ran) {
        const QString origin=QString::fromUtf8("evolver-engine preview · %1 s").arg(preview.seconds,0,'f',1);
        const QVector<QPair<QString,QVector<TextEdit>>> show{{QStringLiteral("Show engine text"),{}}};
        bool located=false;
        for(const auto &m:preview.messages) {
            const bool error=m.severity!=u"warning";
            QString message;
            if(error && !preview.accepted)
                message=m.line>0?QString("Preview engine rejected the file at line %1 (engine message shown verbatim in "
                                         "Engine output).").arg(m.line)
                                :QStringLiteral("Preview engine rejected the file (engine message shown verbatim in Engine output).");
            else message=QString("Preview engine %1: %2").arg(error?"error":"warning",m.text.trimmed());
            if(error && !preview.accepted) located=true;
            out.append({error?LintError:LintWarning,SourceEngine,m.code,message,origin,whole(m.line),show});
        }
        if(!preview.accepted && !located)
            out.append({LintError,SourceEngine,QString(),QString("Preview engine did not accept the file: %1").arg(preview.failure),
                        origin,Range{-1,0,-1,0},show});
    }
    for(const auto &m:session)
        out.append({m.severity==u"warning"?LintWarning:LintError,SourceSession,m.code,m.text.trimmed(),
                    QStringLiteral("session engine"),whole(m.line),{}});
    // The same message at the same place from the same source once.
    QSet<QString> seen;
    QVector<Problem> unique;
    for(const auto &p:out) {
        const QString key=QString("%1|%2|%3|%4").arg(p.source).arg(p.range.line).arg(p.range.column).arg(p.message);
        if(seen.contains(key)) continue;
        seen.insert(key); unique.append(p);
    }
    // By place; a problem without a place last; then severity, then source.
    std::stable_sort(unique.begin(),unique.end(),[](const Problem &a,const Problem &b) {
        const int la=a.range.line<0?INT_MAX:a.range.line, lb=b.range.line<0?INT_MAX:b.range.line;
        if(la!=lb) return la<lb;
        if(a.range.column!=b.range.column) return a.range.column<b.range.column;
        if(a.severity!=b.severity) return a.severity<b.severity;
        return a.source<b.source;
    });
    return unique;
}

QVector<Problem> filterProblems(const QVector<Problem> &all,unsigned severities,unsigned sources)
{
    QVector<Problem> out;
    for(const auto &p:all) {
        // Session problems follow the engine toggle (the mockup has local and engine).
        const unsigned source=p.source==SourceSession?SourceEngine|SourceSession:unsigned(p.source);
        if((severities & (1u<<p.severity)) && (sources & source)) out.append(p);
    }
    return out;
}

ProblemCounts countProblems(const QVector<Problem> &all)
{
    ProblemCounts c;
    for(const auto &p:all) {
        if(p.severity==LintError) ++c.errors;
        else if(p.severity==LintWarning) ++c.warnings;
        else ++c.infos;
    }
    return c;
}

QString countsText(const ProblemCounts &c)
{
    return QString::fromUtf8("✖ %1  ⚠ %2  ⓘ %3").arg(c.errors).arg(c.warnings).arg(c.infos);
}

int rejectedLine(const PreviewOutcome &preview)
{
    if(!preview.ran || preview.accepted) return 0;
    for(const auto &m:preview.messages) if(m.severity!=u"warning" && m.line>0) return m.line;
    return 0;
}

}
