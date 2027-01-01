#include "version.h"
namespace Mcp {
QString serverVersion() { return QStringLiteral("0.2.0"); }
QString catalogVersion() { return QStringLiteral("1.72.0"); }

QStringList instructionGuides()
{
    return {"index", "ui-assist", "tutorials", "editor", "design", "sketch-operations", "cad-import", "fluid-statics",
            "physics", "study", "critical-fill", "limit-search", "mesh-target", "topology", "moments", "jobs", "research", "matlab-contract", "testing"};
}

QString serverInstructions()
{
    return QStringLiteral(
        "Surface Evolver 2.70a desktop. Three workspaces: Evolve (engine session), Design (fluid design document), "
        "Editor (datafiles). The engine is the numerical authority; quote values from state_get, results_get and "
        "checks_get, never from screenshots.\n"
        "Start: session_open, then read evolver://guide/index.\n"
        "Live help: loop on chat_wait. Each message carries workspace, selection, editor range and lesson step. "
        "Answer with chat_reply. Point at things with ui_highlight, ui_callout and editor_mark using ids from "
        "ui_snapshot; read ui_describe before you explain or press a control.\n"
        "Changing things: check consent in chat_wait (the user sets Agent may in the Agent dock or Preferences > "
        "Automation; default ask). \"explain\" allows no change. \"ask\" requires ui_plan_propose and approval. Then use "
        "ui_act, design_edit or action_run so the user sees each step. Never complete a tutorial step or press Check "
        "answer.\n"
        "Learning: when the user wants to learn a tool or task, call learn_search with one to three key words and read evolver://guide/tutorials before "
        "you write an explanation or a tutorial.\n"
        "Broken things: when a tool, control or feature fails or cannot be used, call issue_record right away, then "
        "continue or stop. Before you finish, call session_summary; it lists every recorded issue under \"Recorded for "
        "fixing\".\n"
        "Read evolver://guide/research for research workflow and provenance. Use explicit sessions and the documented "
        "project budget.\n"
        "Guides: ") + instructionGuides().join(", ") + ".";
}
}
