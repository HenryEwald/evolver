#pragma once
// Editor workspace Task 20 (D-238, plan 5.2, mockup card G): find and replace
// scoped by the Evolver grammar. A match's scope comes from FeLexer: a match
// that starts in a comment is a comment; otherwise the region of its line
// decides (header declarations, element rows, read commands and .cmd
// scripts). A match that reaches into an unchecked scope is left out (FIX-239). Replace edits are text edits (IDE-7); a closed file is rewritten
// through DocumentState so every untouched byte stays (IDE-8).
#include "ide/textedit.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Ide {

struct SearchOptions {
    bool regex=false, caseSensitive=false, wholeWord=false;
    bool declarations=true, elements=true, read=true, comments=true;   // card G scopes
};
enum class SearchScope { Declarations, Elements, Read, Comments };
struct SearchFile { QString path, text; bool script=false; bool open=false; };
struct SearchMatch {
    int line=0, column=0, length=0;   // UTF-16 columns in the line
    qsizetype begin=0;                 // UTF-16 offset in the file text
    SearchScope scope=SearchScope::Declarations;
    QString lineText, matched, replacement;
};
// F2 (FIX-082): `digest` is textDigest of the text the matches were found in;
// a replacement commits only while the file's current text has that digest.
struct FileMatches { QString path; QVector<SearchMatch> matches; QByteArray digest; bool open=false; };
// FIX-095: which files a project search covered. `skipped` names each file or
// limit that kept the search from being complete, with the reason.
struct SearchManifest { bool complete=true; QStringList skipped; int files=0; };
constexpr int kProjectSearchFileLimit=5000;

QByteArray textDigest(const QString &text);
// Every file under `root` that a filter such as "*.fe fe/*.cmd" names, each
// once, sorted. "dir/pattern" is that folder only; "pattern" searches every
// folder. More than `limit` files marks the manifest incomplete.
QStringList searchPaths(const QString &root,const QString &filter,int limit,SearchManifest *);

// `error` gets the regex error when the pattern is invalid.
QVector<SearchMatch> searchText(const QString &text,bool script,const QString &query,const SearchOptions &,
                                const QString *replacement=nullptr,QString *error=nullptr);
QVector<FileMatches> search(const QVector<SearchFile> &files,const QString &query,const SearchOptions &,
                            const QString *replacement=nullptr,QString *error=nullptr);
// "\1" and "$1" insert a group in regex mode; "\\" is a backslash.
QString expandReplacement(const QString &templ,const QStringList &groups);
QVector<TextEdit> replaceEdits(const QVector<SearchMatch> &);
// The file's bytes with the matches replaced; newlines and encoding as before.
// F3: *ok is false and *failure names the character when the encoding cannot store the result.
QByteArray replaceInBytes(const QByteArray &bytes,const QString &path,const QVector<SearchMatch> &,bool *ok=nullptr,
                          QString *failure=nullptr);

}

namespace Ide {
// F2 (FIX-082): one file's share of a project edit (Replace all, Rename,
// Renumber): the edits and the digest of the text they were planned on.
// `path` is the title of an untitled document.
struct ProjectEdit { QString path; QByteArray digest; QVector<TextEdit> edits; };
// What a project edit did. `refused` means nothing changed; the counts are
// of changes actually made; each entry of the lists is "path: reason".
struct ProjectEditReport { bool refused=false; int files=0, edits=0; QStringList changed, conflicts, failed; };
}
