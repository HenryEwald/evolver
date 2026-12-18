#pragma once
// T1 (FIX-084): when the Inspector's element read is settled.
//
// The desktop keeps one element read in flight (Shell::pumpElementQueries).
// Every ready publication reaches Shell::applyElementPage, but only the reply
// to that read may retire it: its own page, its own reply without a page, the
// engine stopping, a new model generation or the read's deadline. An
// unrelated ready snapshot (a command boundary, another client's read) leaves
// the read pending. The page count alone never decides ownership.
#include <QtGlobal>

namespace ElementRead {

enum class Outcome {
    Pending,             // nothing for this read yet
    Applied,             // the read's own page arrived
    Foreign,             // a page arrived for another read; this one still waits
    AnsweredWithoutPage, // the read's own reply carried no page
    Retired              // the engine stopped or the generation moved
};

struct Publication {
    bool ready = false;         // the engine is at a ready boundary
    bool newPage = false;       // Engine::elementPages moved since the last look
    quint64 pageRequest = 0;    // Engine::elementPageRequest
    quint64 stateRequest = 0;   // Engine::stateRequest: the read this snapshot answers
    bool engineGone = false;    // failed or finished
    bool generationMoved = false;
};

// `waiting` is the request ID of the read in flight, or 0.
inline Outcome settle(quint64 waiting, const Publication &p)
{
    if (waiting && (p.engineGone || p.generationMoved)) return Outcome::Retired;
    if (p.newPage) return waiting && p.pageRequest == waiting ? Outcome::Applied : Outcome::Foreign;
    if (waiting && p.ready && p.stateRequest == waiting) return Outcome::AnsweredWithoutPage;
    return Outcome::Pending;
}

// How long a read may stay unanswered. A legacy refusal carries no request
// ID, so this deadline is what lets the next read go.
constexpr int deadlineMs = 10000;

} // namespace ElementRead
