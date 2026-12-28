#pragma once
// D-297 Task 12: the pages of the Learn window and evolver-learn: links.
// Pure logic: no widget, no engine.
#include "learn/index.h"

namespace Learn {

struct Page { QString id, title, icon, note; };
const QList<Page> &pages();   // in rail order; the first is Home
const Page *findPage(const QString &id);

// The page that shows a lesson or a help catalog entry; empty when `id` is
// neither. A lesson with no category is on Home.
QString pageOf(const QString &id, const Index &index = bundled());

// evolver-learn:<lesson id>, evolver-learn:page/<page> or
// evolver-learn:control/<catalog id>. `page` is empty for anything else, and
// for a target that does not exist.
struct Link {
    QString page, lesson, control;
    bool valid() const { return !page.isEmpty(); }
    QString id() const { return lesson.isEmpty() ? control : lesson; }
};
Link parseLink(const QString &url, const Index &index = bundled());

} // namespace Learn
