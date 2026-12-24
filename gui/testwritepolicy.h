#pragma once
// Test mode keeps every document write inside the test profile (control-sweep
// finding 1: Editor Save rewrote fe/cube.fe in place). main.cpp sets the
// profile once; each save path asks writeRefused before it opens the file.
#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QStringList>
#include "finalpath.h"

namespace TestWritePolicy {

inline QString &profileRoot()
{
    static QString root;
    return root;
}

inline void setProfile(const QString &profile)
{
    profileRoot()=profile.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(profile).absoluteFilePath());
}

// U2 step 4: every engine a test-mode GUI starts (the session engine, a
// relaunch, disposable validation, a seed sweep) refuses external processes.
// --sandbox does not confine the engine's own file writes; those follow its
// working directory.
inline QStringList engineOptions(QStringList options)
{
    if (!profileRoot().isEmpty() && !options.contains("--sandbox")) options.append("--sandbox");
    return options;
}

// True, with why set, when test mode is on and path lies outside the profile.
inline bool writeRefused(const QString &path, QString *why)
{
    const QString &root=profileRoot();
    if (root.isEmpty()) return false;
    const QString absolute=QDir::cleanPath(QFileInfo(path).absoluteFilePath());
#ifdef Q_OS_WIN
    const auto sensitivity=Qt::CaseInsensitive;
#else
    const auto sensitivity=Qt::CaseSensitive;
#endif
    // Check existing ancestors too. A junction under the profile can lead
    // outside even when the destination file has not been created yet.
    const QString canonicalRoot=finalPath(root);
    if (!canonicalRoot.isEmpty() && (absolute.compare(root,sensitivity)==0 ||
                                    absolute.startsWith(root+'/',sensitivity))) {
        QFileInfo ancestor(absolute);
        while (!ancestor.exists() && !ancestor.isSymLink() && !ancestor.isJunction()) {
            const QString parent=ancestor.absolutePath();
            if (parent==ancestor.absoluteFilePath()) break;
            ancestor.setFile(parent);
        }
        const QString resolved=finalPath(ancestor.absoluteFilePath());
        if (resolved.compare(canonicalRoot,sensitivity)==0 ||
            resolved.startsWith(canonicalRoot+'/',sensitivity)) return false;
    }
    if (why) *why="Test mode writes only inside the test profile; "+QDir::toNativeSeparators(absolute)+
        " is outside it. Nothing was written. Use Save As into "+
        QDir::toNativeSeparators(QDir(root).filePath("workspace"))+".";
    return true;
}

}  // namespace TestWritePolicy
