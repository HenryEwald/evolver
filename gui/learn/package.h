#pragma once
// D-297 Task 38: a shared tutorial, NAME.evtutorial: one JSON file that holds the
// lesson and the files it uses. A shared file is untrusted: read() checks all of
// it before it gives anything back, and it writes nothing. No widget, no engine.
#include "learn/draft.h"

namespace Learn {

// The files the lesson names, by path. Draft::files() may hold others, such as one that was replaced.
QMap<QString, QByteArray> usedFiles(const Draft &draft);

// Why `path` cannot name a file inside a tutorial's folder, on Windows too. Empty when it can.
QString pathProblem(const QString &path);

// What a datafile or command file can start outside the program, for example
// {"system (line 12)", "a pipe (line 30)"}. Comments and strings do not count.
QStringList outsideCommands(const QByteArray &script);

// What in the tutorial can say who made it: an absolute path, or one of `names`
// as a word. One text for each file, for example "cube.fe: C:\\Users\\Ann (line 2)".
QStringList personalDetails(const Draft &draft, const QStringList &names);
QStringList userNames();   // the account's, of three letters or more

namespace Package {
constexpr int Version = 1;
constexpr qint64 MaxBytes = 50 * 1024 * 1024;   // of the whole shared file
constexpr int MaxFiles = 200;
const QStringList &fileTypes();   // ".fe", ...

// The shared file, or nothing, with the reasons in `problems`, when read() would refuse it.
QByteArray write(const Draft &draft, QStringList *problems = nullptr);

// Replaces `draft` when there is no problem; otherwise leaves it as it was.
// `warnings` names each datafile or script that can run other programs: ask
// before going on. Both lists can quote the file, so show them as plain text.
// Library::add gives the lesson an id that is free.
bool read(const QByteArray &bytes, Draft *draft, QStringList *problems, QStringList *warnings);
} // namespace Package

} // namespace Learn
