#include "unit.h"
#include "junction.h"
#include "testwritepolicy.h"
#include <QTemporaryDir>

// U2 step 4: test mode confines document writes to its profile and starts
// every child engine with --sandbox; an ordinary session changes nothing.
UNIT_SUITE(testWritePolicy)
{
    const QString saved = TestWritePolicy::profileRoot();
    QTemporaryDir directory;
    const QString profile = directory.filePath("profile"), outside = directory.filePath("outside/model.fe");
    QDir().mkpath(profile);
    TestWritePolicy::setProfile({});
    QString why;
    u.check(!TestWritePolicy::writeRefused(outside, &why), "an ordinary session refuses no write");
    u.check(TestWritePolicy::engineOptions({"-p1", "-x"}) == QStringList({"-p1", "-x"}),
            "an ordinary session starts engines without --sandbox");
    TestWritePolicy::setProfile(profile);
    u.check(TestWritePolicy::writeRefused(outside, &why) && why.contains("Nothing was written"),
            "test mode refuses a write outside the profile");
    u.check(!TestWritePolicy::writeRefused(QDir(profile).filePath("workspace/model.fe"), &why),
            "test mode allows a write inside the profile");
    u.check(TestWritePolicy::engineOptions({"-p1", "-x"}) == QStringList({"-p1", "-x", "--sandbox"}),
            "test mode starts a disposable or sweep engine with --sandbox");
    u.check(TestWritePolicy::engineOptions({"--sandbox", "-p2"}).count("--sandbox") == 1,
            "a relaunch that already has --sandbox keeps one");
#ifdef Q_OS_WIN
    {
        // FIX-194: a junction under the profile must not lead a write outside.
        QDir().mkpath(directory.filePath("outside"));
        const TestJunction out(QDir(profile).filePath("out"), directory.filePath("outside")),
            alias(directory.filePath("alias"), profile);
        u.check(out.made() && alias.made(), "disposable junctions");
        u.check(TestWritePolicy::writeRefused(QDir(profile).filePath("out/model.fe"), &why)
                    && TestWritePolicy::writeRefused(QDir(profile).filePath("out/new/model.fe"), &why),
                "test mode refuses a write through a junction that leaves the profile");
        TestWritePolicy::setProfile(directory.filePath("alias"));
        u.check(!TestWritePolicy::writeRefused(directory.filePath("alias/workspace/model.fe"), &why),
                "test mode allows a profile that is itself behind a junction");
    }
#endif
    TestWritePolicy::setProfile(saved);
}
