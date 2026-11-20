#pragma once
// Editor workspace Task 19 (D-238, plan 5.2, mockup card H): the pure part of
// Go to anything. One query language over files, symbols, elements, lines,
// editor commands and manual topics, ranked by a fuzzy subsequence match.
// Element rows are found by their integer labels only (IDE-2).
#include "ide/feindex.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace Ide {

struct GoToCandidate {
    QString kind;                // badge: file, symbol kinds, vertex/edge/face/body, line, command, topic
    QString label, detail;
    QString path; int line=-1, column=0;
    QString command;             // a command id, a manual "file#anchor", or empty
    int elementType=-1, elementLabel=-1;    // SymbolKind of an element row and its label
};

// Fuzzy subsequence score, case-insensitive: matched characters, a bonus at
// word starts and for runs, a penalty per skipped character. -1: no match.
int fuzzyScore(QStringView query,QStringView text,QVector<int> *positions=nullptr);
struct RankedMatch { int candidate=0, score=0; QVector<int> positions; };
// Best first; equal scores keep the input order (stable).
QVector<RankedMatch> rankMatches(const QString &query,const QVector<GoToCandidate> &candidates);

enum class GoToMode { Files, Symbols, Elements, Line, Commands, Topics };
struct GoToQuery { GoToMode mode=GoToMode::Files; QString text; int elementType=-1; int label=-1; int line=-1; };
GoToQuery parseGoToQuery(const QString &);

struct GoToSources {
    QVector<GoToCandidate> files, symbols, elements, commands, topics;
    QString currentPath; int lineCount=0;
};
// The rows shown for a query, best first, at most `limit`.
QVector<GoToCandidate> goToResults(const QString &query,const GoToSources &,int limit=50);

// Candidates of one indexed file. `lines` give vertex rows their coordinates
// as written (card H: "(1, 1, 1)").
QVector<GoToCandidate> symbolCandidates(const FeIndex &,const QString &path);
QVector<GoToCandidate> elementCandidates(const FeIndex &,const QString &path,const QStringList &lines);

}
