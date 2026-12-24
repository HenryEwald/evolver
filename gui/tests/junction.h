#pragma once
#include <QDir>
#include <QFileInfo>
#include <QProcess>

#ifdef Q_OS_WIN
// A disposable directory junction. It is removed as a link, so a recursive
// delete of its parent can never reach the target.
struct TestJunction {
    QString link;
    TestJunction(const QString &at, const QString &target) : link(at)
    {
        QProcess mklink;
        mklink.setStandardOutputFile(QProcess::nullDevice());
        mklink.start("cmd", {"/c", "mklink", "/J", QDir::toNativeSeparators(at), QDir::toNativeSeparators(target)});
        mklink.waitForFinished();
    }
    ~TestJunction() { if (made()) QDir().rmdir(link); }
    TestJunction(const TestJunction &) = delete;
    TestJunction &operator=(const TestJunction &) = delete;
    bool made() const { return QFileInfo(link).isJunction(); }
};
#endif
