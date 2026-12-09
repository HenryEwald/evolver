// D-258 Task 3: lint of the compiled-in control help catalog.
//
// Coverage: every ActionSpec and tutorial target has an entry. References:
// `related` ids, the `manual` file and anchor under doc/, and `sources`
// paths all resolve in the source tree. Completeness: entries of a workspace
// listed in gui/help/complete-workspaces.txt have no TODO and a `short` of
// at most Help::ShortLimit characters. `short` need not equal
// ActionSpec.summary (decision at Task 3: it is its own tooltip text).
#include "unit.h"
#include "actions.h"
#include "help/controlhelp.h"
#include "tutorial/lesson.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>

namespace {

const QString root = QStringLiteral(EVOLVER_SOURCE_ROOT);

// "n bad: a, b, c ..." for a check name; the first ten offenders only.
QString offenders(const QStringList &bad)
{
    if (bad.isEmpty()) return QString();
    return QString(" (%1 bad: %2%3)").arg(bad.size()).arg(QStringList(bad.mid(0, 10)).join(", "),
                                                         bad.size() > 10 ? " ..." : "");
}

QString readText(const QString &path)
{
    static QHash<QString, QString> cache;
    auto it = cache.find(path);
    if (it != cache.end()) return *it;
    QFile f(path);
    const QString text = f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()) : QString();
    cache.insert(path, text);
    return text;
}

// A source reference with its "#anchor" or ":symbol" removed.
QString sourcePath(const QString &source)
{
    QString path = source.section('#', 0, 0);
    return path.section(':', 0, 0);
}

QStringList completeWorkspaces()
{
    QFile f(root + "/gui/help/complete-workspaces.txt");
    QStringList out;
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return out;
    for (const QString &line : QString::fromUtf8(f.readAll()).split('\n')) {
        const QString w = line.section('#', 0, 0).trimmed();
        if (!w.isEmpty()) out << w;
    }
    return out;
}

} // namespace

UNIT_SUITE(controlHelpLint)
{
    const QList<Help::Entry> &catalog = Help::catalog();
    u.check(!catalog.isEmpty(), QString("catalog loads (%1 entries)").arg(catalog.size()));
    u.check(QFileInfo::exists(root + "/gui/help/complete-workspaces.txt"), "complete-workspaces.txt exists");

    QStringList bad;
    for (const ActionSpec &a : Actions::all())
        if (!Help::findByObject(a.id)) bad << a.id;
    u.check(bad.isEmpty(), "every ActionSpec id has an entry" + offenders(bad));

    bad.clear();
    for (const Tutorial::TargetInfo &t : Tutorial::targets())
        if (!Help::find(t.id)) bad << t.id;
    u.check(bad.isEmpty(), "every tutorial target id has an entry" + offenders(bad));

    bad.clear();
    for (const Help::Entry &e : catalog)
        for (const QString &r : e.related)
            if (!Help::find(r)) bad << e.id + "->" + r;
    u.check(bad.isEmpty(), "related ids exist" + offenders(bad));

    bad.clear();
    for (const Help::Entry &e : catalog) {
        if (e.manual.isEmpty()) continue;
        const QString file = e.manual.section('#', 0, 0), anchor = e.manual.section('#', 1);
        const QString path = root + "/doc/" + file;
        if (file.isEmpty() || !QFileInfo::exists(path)) { bad << e.id + ":" + e.manual; continue; }
        if (anchor.isEmpty()) continue;
        const QString text = readText(path);
        if (!text.contains(QString("name=\"%1\"").arg(anchor), Qt::CaseInsensitive)
            && !text.contains(QString("id=\"%1\"").arg(anchor), Qt::CaseInsensitive))
            bad << e.id + ":" + e.manual;
    }
    u.check(bad.isEmpty(), "manual files and anchors exist under doc/" + offenders(bad));

    bad.clear();
    for (const Help::Entry &e : catalog)
        for (const QString &s : e.sources)
            if (s != "TODO" && !QFileInfo::exists(root + "/" + sourcePath(s))) bad << e.id + ":" + s;
    u.check(bad.isEmpty(), "sources paths exist" + offenders(bad));

    const QStringList complete = completeWorkspaces();
    const QSet<QString> valid{"evolve", "design", "editor", "research", "global"};
    bad.clear();
    for (const QString &w : complete) if (!valid.contains(w)) bad << w;
    u.check(bad.isEmpty(), "complete-workspaces.txt names valid workspaces" + offenders(bad));

    bad.clear();
    for (const Help::Entry &e : catalog)
        if (complete.contains(e.workspace)) {
            const QStringList why = Help::incompleteReasons(e);
            if (!why.isEmpty()) bad << e.id + "[" + why.join('/') + "]";
        }
    u.check(bad.isEmpty(), QString("complete workspaces (%1) have no TODO and short <= %2")
                .arg(complete.isEmpty() ? "none" : complete.join(", ")).arg(Help::ShortLimit) + offenders(bad));

    // The completeness rule itself.
    Help::Entry e;
    e.what = "W"; e.shortText = "S"; e.sources = {"doc/single.htm#r"};
    u.check(Help::incompleteReasons(e).isEmpty(), "finished entry is complete");
    e.what = "TODO"; e.how = "TODO later"; e.sources = {"TODO"}; e.shortText = QString(81, 'x');
    u.check(Help::incompleteReasons(e) == QStringList({"what", "how", "sources", "short"}),
            "TODO fields and a long short are incomplete");
    u.check(sourcePath("src/trirevis.c:refine") == "src/trirevis.c"
            && sourcePath("doc/single.htm#r") == "doc/single.htm", "source references strip anchor and symbol");
}
