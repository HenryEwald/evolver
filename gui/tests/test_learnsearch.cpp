// D-297 Task 7: Learn search.
#include "unit.h"
#include "ide/manualindex.h"
#include "learn/search.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using Learn::Match;

namespace {

// Tutorials from the plan's appendix that are not written yet. Once one is
// bundled, the bundled lesson takes its place here.
struct Planned { const char *id, *category, *group, *title; };
const Planned planned[] = {
    {"converge", "tool", "Run and solve", "Run to convergence"},
    {"undo-check", "tool", "Run and solve", "Undo, History and checkpoints"},
    {"stability", "tool", "Hessian and stability", "Hessian tools: is this surface stable?"},
    {"hessian-step", "tool", "Hessian and stability", "Hessian step and Hessian seek"},
    {"eigenmodes", "tool", "Hessian and stability", "Eigenvalue probe, modes and perturbation"},
    {"refine", "tool", "Mesh and elements", "Refine and clean a mesh"},
    {"export", "tool", "View and export", "Export images, STL and datafiles"},
    {"cavity", "tool", "Build geometry", "Import a cavity and find a leak"},
    {"fluid", "tool", "Set up physics", "Place fluid and set contact angles"},
    {"loads", "tool", "Set up physics", "Gravity, tide and Bond number"},
    {"sweep", "tool", "Solve and study", "Sweep a parameter"},
    {"sessile", "problem", "Drops", "Drop on a flat plate"},
    {"pendant", "problem", "Drops", "Hanging drop and when it falls"},
    {"inclined", "problem", "Drops", "Drop on a tilted plate"},
    {"catenoid", "problem", "Films and foams", "Soap film between two rings"},
    {"fix-up", "fix", "Evolve", "Energy goes up or the surface jumps"},
    {"fix-vol", "fix", "Evolve", "Volume does not hold"},
    {"fix-spike", "fix", "Evolve", "Spikes or slivers in the mesh"},
    {"fix-hess", "fix", "Evolve", "Hessian step fails or makes it worse"},
    {"fix-refine", "fix", "Evolve", "The answer changes when I refine"},
    {"fix-load", "fix", "Editor", "A datafile will not load"},
    {"fix-wall", "fix", "Design", "Liquid passes through a wall"},
};

QByteArray lessonJson(const Planned &p)
{
    const QJsonObject read{{"kind", "read"}, {"title", "T"}, {"text", "X"}};
    return QJsonDocument(QJsonObject{{"format_version", 3}, {"kind", "evolver-tutorial"}, {"id", p.id}, {"title", p.title},
                                     {"summary", "S"}, {"objective", "O"}, {"category", p.category}, {"group", p.group},
                                     {"modules", QJsonArray{"a"}}, {"library", QJsonObject{{"a", read}}}}).toJson();
}

QString listOf(const QList<Match> &found, int most = 5)
{
    QStringList s;
    for (const auto &m : found.mid(0, most)) s << QString("%1:%2 (%3)").arg(int(m.kind)).arg(m.id).arg(m.score);
    return s.join(", ");
}

} // namespace

UNIT_SUITE(learnSearch)
{
    const auto &bundled = Learn::bundled();
    const auto manual = Ide::ManualIndex::load(QStringLiteral(EVOLVER_SOURCE_ROOT "/doc"));
    QStringList paths;
    for (const auto &e : bundled.entries()) paths << e.path;
    for (const auto &p : planned) paths << QString("/planned/") + p.id;
    const auto files = Tutorial::fileSystemReader();
    const auto full = Learn::Index::build(paths, ":/tutorials/topics.json", [&](const QString &path, QByteArray *bytes) {
        for (const auto &p : planned)
            if (path == QString("/planned/") + p.id) { *bytes = lessonJson(p); return true; }
        return files(path, bytes);
    }, nullptr);
    u.check(full.entries().size() >= bundled.entries().size() + 1 && bundled.synonyms().size() >= 10, "the test index and the synonyms load");
    bool groups = true;
    for (const auto &g : bundled.synonyms()) groups &= g.size() >= 2 && !g.contains(QString());
    u.check(groups, "each synonym group has two phrases or more");

    // Twenty questions as a user types them, with the tutorial that must come first.
    const QList<QPair<QString, QString>> questions = {
        {"hessian", "hessian-step"},
        {"drop falls", "pendant"},
        {"leak", "cavity"},
        {"my volume drifts", "fix-vol"},
        {"contact angel", "fluid"},
        {"wetting", "fluid"},
        {"blow up", "fix-up"},
        {"why does the energy go up?", "fix-up"},
        {"is my surface stable", "stability"},
        {"eigenvalues", "eigenmodes"},
        {"how do I refine the mesh", "refine"},
        {"mesh has spikes", "fix-spike"},
        {"datafile won't load", "fix-load"},
        {"hessian step fails", "fix-hess"},
        {"liquid goes through the wall", "fix-wall"},
        {"save a picture", "export"},
        {"bond number", "loads"},
        {"soap film", "catenoid"},
        {"elliptic tube", "p5-elliptic-end-drop"},
        {"first run", "evolve-first-run"},
    };
    qint64 worst = 0;
    for (const auto &[question, id] : questions) {
        QList<Match> found;
        qint64 best = -1;   // of three, so another program's load does not count
        for (int i = 0; i < 3; ++i) {
            QElapsedTimer timer;
            timer.start();
            found = Learn::search(question, full, 8, &manual);
            const auto ns = timer.nsecsElapsed();
            best = best < 0 ? ns : qMin(best, ns);
        }
        worst = qMax(worst, best);
        u.check(!found.isEmpty() && found[0].kind == Match::Tutorial && found[0].id == id,
                QString("\"%1\" finds %2: %3").arg(question, id, listOf(found)));
        // What a user gets with today's tutorials.
        const auto today = Learn::search(question, bundled, 8, &manual);
        u.check(!today.isEmpty(), QString("\"%1\" finds something today: %2").arg(question, listOf(today)));
    }
    u.check(worst < 20000000, QString("MEASURED slowest search %1 ms, under 20").arg(double(worst) / 1e6, 0, 'f', 2));

    // Kinds in order, best first within each, and the limit.
    const auto all = Learn::search("hessian", full, 1000, &manual);
    bool ordered = true, spans = true;
    int kinds[3] = {0, 0, 0};
    for (int i = 0; i < all.size(); ++i) {
        ++kinds[all[i].kind];
        if (i) ordered &= all[i - 1].kind < all[i].kind || (all[i - 1].kind == all[i].kind && all[i - 1].score >= all[i].score);
        for (const auto &s : all[i].titleSpans)
            spans &= all[i].title.mid(s.first, s.second).compare("hessian", Qt::CaseInsensitive) == 0;
        for (const auto &s : all[i].summarySpans)
            spans &= all[i].summary.mid(s.first, s.second).startsWith("hessian", Qt::CaseInsensitive);
        spans &= all[i].summarySpans.isEmpty() == !all[i].summary.contains("hessian", Qt::CaseInsensitive);
        spans &= !all[i].title.isEmpty() && all[i].score > 0;
    }
    u.check(ordered && kinds[0] && kinds[1] && kinds[2], QString("tutorials, then controls, then manual pages: %1, %2, %3")
                .arg(kinds[0]).arg(kinds[1]).arg(kinds[2]));
    u.check(spans, "title and summary spans cover the matched word");
    u.check(Learn::search("hessian", full, 3, &manual).size() == 3 && Learn::search("hessian", full, 0).isEmpty(), "the limit holds");
    bool noManual = true;
    for (const auto &m : Learn::search("hessian", full, 1000)) noManual &= m.kind != Match::Manual;
    u.check(noManual, "no manual pages without a manual");

    auto control = [&](const QString &question) {
        for (const auto &m : Learn::search(question, bundled, 1000))
            if (m.kind == Match::Control) return m;
        return Match{};
    };
    u.check(control("contact angel").title.startsWith("Contact angle") && control("wetting").title.startsWith("Contact angle"),
            "a typing mistake and a synonym reach the control: " + control("contact angel").id + ", " + control("wetting").id);
    u.check(control("contact angles").title == "Contact angles" || control("contact angles").title == "Contact angle", "plural and singular meet");
    u.check(control("bond number").id == "design.designBondNumber" && !control("bond number").summary.isEmpty(), "a control has its short text");
    bool page = false, pageText = true;
    for (const auto &m : all)
        if (m.kind == Match::Manual) {
            page |= m.id == "commands.htm#hessian";
            pageText &= m.summary.size() <= 160;
        }
    u.check(page && pageText, "a manual page has its address and a short summary");
    QSet<QString> titles;
    bool menu = false, twice = false;
    for (const auto &m : Learn::search("tutorial", bundled, 1000)) menu |= m.id.startsWith("global.tutorialOpen.");
    for (const auto &m : all) {
        if (m.kind != Match::Control) continue;
        const auto key = m.title + '\n' + m.summary;
        twice |= m.title == "Hessian step" && titles.contains(key);
        titles.insert(key);
    }
    u.check(!menu && !twice, "a control on two surfaces is listed once, the Tutorials menu not at all");

    u.check(Learn::search("", full, 8).isEmpty() && Learn::search(" ?! ", full, 8).isEmpty()
                && Learn::search("zzzqqq", full, 8, &manual).isEmpty(), "no words or an unknown word find nothing");
    u.check(Learn::search("HESSIAN", full, 1)[0].id == Learn::search("hessian", full, 1)[0].id, "case does not matter");
    u.check(!Learn::search("hess", full, 8).isEmpty(), "the start of a word is enough");
}
