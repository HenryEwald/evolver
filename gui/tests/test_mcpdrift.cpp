#include "unit.h"
#include "mcp/hosttools.h"
#include "mcp/sessions.h"
#include "mcp/jobs.h"
#include "mcp/version.h"
#include <QFile>
#include <QJsonArray>
#include <QRegularExpression>
#include <QTemporaryDir>

// D-258 Task 24: the registered tools match gui/mcp/tools.csv, and every
// tool and guide the server instructions name exists.
UNIT_SUITE(mcpDrift)
{
    using namespace Mcp;
    QFile csv(QStringLiteral(EVOLVER_SOURCE_ROOT) + "/gui/mcp/tools.csv");
    u.check(csv.open(QIODevice::ReadOnly | QIODevice::Text), "tools.csv opens");
    QMap<QString, QString> rows;
    const auto lines = QString::fromUtf8(csv.readAll()).split('\n', Qt::SkipEmptyParts);
    for (int i = 1; i < lines.size(); ++i) {
        const auto cells = lines[i].trimmed().split(',');
        if (cells.size() < 2) continue;
        u.check(!rows.contains(cells[0]), "tools.csv names " + cells[0] + " once");
        rows.insert(cells[0], cells[1]);
    }
    u.check(rows.size() > 0, "tools.csv has rows");

    QTemporaryDir tmp;
    Policy policy;
    policy.addRoot(tmp.path(), true);
    EnginePool pool(policy, []() -> HeadlessWorkspace * { return nullptr; });
    SessionManager sessions(pool, policy, tmp.path());
    JobManager jobs;
    ToolRegistry tools;
    ResourceRegistry resources;
    registerHostTools(tools, resources, sessions, pool, jobs, {});
    const auto toolsets = QSet<QString>(rows.begin(), rows.end());
    tools.setEnabledToolsets(toolsets);

    QSet<QString> registered;
    for (const auto &v : tools.listJson()) registered.insert(v.toObject().value("name").toString());
    for (auto it = rows.begin(); it != rows.end(); ++it) {
        const auto *spec = tools.find(it.key());
        u.check(spec, "tools.csv row is registered: " + it.key());
        if (spec) u.check(spec->toolset == it.value(), "toolset of " + it.key() + " is " + it.value());
    }
    for (const auto &name : registered) u.check(rows.contains(name), "registered tool is in tools.csv: " + name);

    const QString text = serverInstructions();
    QSet<QString> named;
    auto m = QRegularExpression("\\b[a-z]+(?:_[a-z]+)+\\b").globalMatch(text);
    while (m.hasNext()) named.insert(m.next().captured());
    for (const auto &name : named) u.check(rows.contains(name), "instructions name a real tool: " + name);
    u.check(text.contains("Read evolver://guide/research for research workflow and provenance. Use explicit sessions and "
                          "the documented project budget."),
            "instructions keep the research sentence");
    for (const auto &guide : instructionGuides()) {
        QString why;
        const auto read = resources.read("evolver://guide/" + guide, &why);
        const auto contents = read ? read->value("contents").toArray() : QJsonArray{};
        u.check(contents.size() == 1 && !contents[0].toObject().value("text").toString().isEmpty(),
                "guide exists and has text: " + guide);
    }
}
