#pragma once
// Architecture E4: the identity and terminal state that owner-specific jobs
// share. Each job keeps its own schedule, physics, policy and artifacts; this
// only says which start a late callback belongs to and how a run ended.
#include <QString>
#include <QtGlobal>

namespace Jobs {

enum class Terminal { None, Done, Partial, Failed, Cancelled };

// One rule for every runner. An error ends Failed, or Cancelled when the
// user asked to stop. Any missing or failed part makes the result Partial,
// also after a cancellation, because some parts did complete. Otherwise a
// cancelled run is Cancelled. Only a run with none of these is Done.
inline Terminal classify(bool cancelled, bool error, bool partial)
{
    if (error) return cancelled ? Terminal::Cancelled : Terminal::Failed;
    if (partial) return Terminal::Partial;
    return cancelled ? Terminal::Cancelled : Terminal::Done;
}

// A run of independent parts, such as sweep points (U3). A failed part is
// Partial. A Stop or an error after at least one part ran is Partial,
// because that part's evidence remains; a Stop before any part ran is
// Cancelled (D-272). An error with no Stop is Partial even before any part,
// so a budget refusal keeps the word its callers already read.
inline Terminal classifyParts(bool cancelled, bool error, int failed, int completed)
{
    const bool partial = failed > 0 || (completed > 0 && (cancelled || error)) || (error && !cancelled);
    return classify(cancelled, false, partial);
}

// The words the MCP job states already use.
inline QString terminalWord(Terminal t)
{
    switch (t) {
    case Terminal::Done: return QStringLiteral("done");
    case Terminal::Partial: return QStringLiteral("partial");
    case Terminal::Failed: return QStringLiteral("failed");
    case Terminal::Cancelled: return QStringLiteral("cancelled");
    case Terminal::None: break;
    }
    return {};
}

// The word a persisted run status.json uses: "ok" for Done, otherwise the
// job word, so a run folder and its job never disagree.
inline QString persistedWord(Terminal t)
{
    return t == Terminal::Done ? QStringLiteral("ok") : terminalWord(t);
}

// Identity of one start. A callback carries the token it was issued with and
// is dropped once a later start or a cancellation has replaced it. settle()
// succeeds exactly once per start, so a job reports one terminal state.
struct Ticket {
    quint64 token = 0;
    Terminal terminal = Terminal::None;
    quint64 begin() { terminal = Terminal::None; return ++token; }
    bool current(quint64 t) const { return t == token && terminal == Terminal::None; }
    bool settle(quint64 t, Terminal how)
    {
        if (!current(t) || how == Terminal::None) return false;
        terminal = how;
        return true;
    }
    // Ends the current start, if any, and retires its token.
    bool cancel()
    {
        const bool live = terminal == Terminal::None && token;
        if (live) terminal = Terminal::Cancelled;
        ++token;
        return live;
    }
};

}
