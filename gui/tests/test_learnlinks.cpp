// D-297 Task 12: Learn pages and evolver-learn: links.
#include "unit.h"
#include "help/controlhelp.h"
#include "learn/link.h"

using namespace Learn;

UNIT_SUITE(learnLinks)
{
    QStringList ids;
    for (const auto &p : pages()) {
        ids << p.id;
        const auto link = parseLink("evolver-learn:page/" + p.id);
        u.check(link.valid() && link.page == p.id && link.id().isEmpty(), "page link " + p.id);
        u.check(!p.title.isEmpty() && !p.icon.isEmpty() && !p.note.isEmpty(), "page " + p.id + " has a title, icon and note");
    }
    u.check(ids == QStringList({"home", "tools", "problems", "topics", "fix", "mine"}), "pages in rail order");

    for (const auto &e : bundled().entries()) {
        const auto link = parseLink("evolver-learn:" + e.id);
        u.check(link.lesson == e.id && link.control.isEmpty() && findPage(link.page), "lesson link " + e.id);
    }
    u.check(parseLink("evolver-learn:design-tour").page == "tools", "a tool lesson is on Tools");
    u.check(parseLink("evolver-learn:aae518-project5-course").page == "problems", "a problem lesson is on Problems");

    const QString control = Help::catalog().value(0).id;
    const auto link = parseLink("evolver-learn:control/" + control);
    u.check(!control.isEmpty() && link.control == control && link.lesson.isEmpty() && link.id() == control
                && link.page == "tools", "a control link names the catalog entry");

    u.check(parseLink("EVOLVER-LEARN://page/fix").page == "fix", "scheme in capitals and slashes are tolerated");
    u.check(parseLink("evolver-learn:page%2Ftopics").page == "topics", "percent encoding is read");
    for (const QString &bad : {"evolver-learn:", "evolver-learn:no-such-lesson", "evolver-learn:page/", "evolver-learn:page/nope",
                               "evolver-learn:control/", "evolver-learn:control/no.such", "evolver-settings:theme",
                               "https://example.com/design-tour", "design-tour", ""})
        u.check(!parseLink(bad).valid(), "refused: " + bad);
    u.check(pageOf("no-such-lesson").isEmpty() && pageOf(control) == "tools", "pageOf knows lessons and controls only");
}
