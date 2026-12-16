#pragma once
// Editor workspace Task 20 (D-238, plan 5.2, mockup card G): find and replace
// scoped by the Evolver grammar. A match's scope comes from FeLexer: a match
// that starts in a comment is a comment; otherwise the region of its line
// decides (header declarations, element rows, read commands and .cmd
// scripts). Replace edits are text edits (IDE-7); a closed file is rewritten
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
struct SearchFile { QString path, text; bool script=false; };
struct SearchMatch {
    int line=0, column=0, length=0;   // UTF-16 columns in the line
    qsizetype begin=0;                 // UTF-16 offset in the file text
    SearchScope scope=SearchScope::Declarations;
    QString lineText, matched, replacement;
};
struct FileMatches { QString path; QVector<SearchMatch> matches; };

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
