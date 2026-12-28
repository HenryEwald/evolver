#include "learn/link.h"
#include "help/controlhelp.h"

#include <QUrl>

namespace Learn {

const QList<Page> &pages()
{
    static const QList<Page> list = {
        {"home", "Home", "house", "Continue a tutorial, or choose where to start."},
        {"tools", "Tools", "wrench", "Learn one tool at a time."},
        {"problems", "Problems", "droplet", "Solve a complete problem from start to finish."},
        {"topics", "Topics", "route", "Tutorials in learning order, topic by topic."},
        {"fix", "Fix something", "triangle-alert", "Start from what went wrong."},
        {"mine", "My tutorials", "user-round", "Tutorials you made, imported or saved."}};
    return list;
}

const Page *findPage(const QString &id)
{
    for (const auto &p : pages())
        if (p.id == id) return &p;
    return nullptr;
}

QString pageOf(const QString &id, const Index &index)
{
    if (const Entry *e = index.find(id)) {
        if (e->category == "tool") return "tools";
        if (e->category == "problem") return "problems";
        if (e->category == "fix") return "fix";
        return "home";
    }
    return Help::find(id) ? QString("tools") : QString();
}

Link parseLink(const QString &url, const Index &index)
{
    const QString scheme = "evolver-learn:";
    Link link;
    if (!url.startsWith(scheme, Qt::CaseInsensitive)) return link;
    QString target = QUrl::fromPercentEncoding(url.mid(scheme.size()).toUtf8()).trimmed();
    while (target.startsWith('/')) target.remove(0, 1);   // tolerate evolver-learn://id
    if (target.startsWith("page/")) {
        if (const Page *p = findPage(target.mid(5))) link.page = p->id;
    } else if (target.startsWith("control/")) {
        const QString id = target.mid(8);
        if (Help::find(id)) { link.control = id; link.page = "tools"; }
    } else if (index.find(target)) {
        link.lesson = target;
        link.page = pageOf(target, index);
    }
    return link;
}

} // namespace Learn
