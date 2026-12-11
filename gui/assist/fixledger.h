#pragma once
// D-258 Task 9: the fix ledger (plan section 4.7).
//
// A Markdown file of tools, controls and features found broken or unusable,
// in the entry format at the top of planning/gui/fix-ledger.md. The MCP tool
// issue_record and the help card's Report broken append through this class.
// Existing text is never rewritten: a new entry goes at the end, and a second
// report of an open entry with the same target and observation adds one
// "Seen again" line to that entry.
#include <QList>
#include <QString>
#include <QStringList>

struct FixEntry {
    QString id, date, build, target, kind, tried,
            observed, expected, errorText, workaround, status /*open|fixed*/, session;
    QString buildHash, capture, card, triage;
    QStringList reproSteps;
    // "Seen again" lines, each "date, build, session".
    QStringList seenAgain;
};

class FixLedger {
public:
    explicit FixLedger(QString path);
    QString path() const { return file; }
    // Returns the new FIX-nnn, or the id of the open entry with the same
    // target and observation. Empty with `error` set when the entry lacks a
    // target or observation, has an unknown kind, or the file cannot be
    // written. An empty date becomes today and an empty status "open".
    QString record(FixEntry e, QString *error);
    // Every entry in file order; status is "fixed" when the Status line
    // starts with "fixed", else "open".
    QList<FixEntry> entries() const;
    QList<FixEntry> open() const;
    // Entries reported, or seen again, by this session.
    QList<FixEntry> forSession(const QString &session) const;
    // Import reproduced entries with new destination IDs. Keep source files as evidence.
    int mergeReproduced(const QStringList &sources, QString *error);

private:
    QString recordImpl(FixEntry entry, QString *error, bool importing);
    QString file;
};

// The ledger of a repository checkout, <root>/planning/gui/fix-ledger.md,
// where <root> is the first folder above `from` (default: the executable's
// folder) that holds planning/gui/DECISIONS.md. Otherwise fix-ledger.md in
// the automation data folder, which the desktop and evolver-mcp share.
QString defaultFixLedgerPath(const QString &from = QString());
// D-258 Task 10: the path chosen in Preferences > Automation (setting
// automation/fixLedger of evolver-gui, read by both hosts), else the default.
QString configuredFixLedgerPath();
// "<executable> built <date>" for an entry's Build line.
QString fixLedgerBuild();
QString fixLedgerBuildHash();
