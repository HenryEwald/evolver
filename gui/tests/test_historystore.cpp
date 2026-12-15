#include "unit.h"
#include "historystore.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QUuid>

// FIX-073, card H1: only a proven abandoned History session is collected.
// Every case runs in a private temporary root, never the user's temp store.
namespace {
const QDateTime now=QDateTime::currentDateTime();

void age(const QString &path,qint64 seconds)
{
    QFile file(path);
    if(file.open(QIODevice::ReadWrite))
        file.setFileTime(now.addSecs(-seconds),QFileDevice::FileModificationTime);
}

bool write(const QString &path,const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
}

// A session folder as a window that crashed leaves it: marker, saved states
// and a lock file naming a process that no longer runs.
QString crashed(const QDir &root,qint64 seconds,bool lockFile=true)
{
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    root.mkpath(id);
    const QDir folder(root.filePath(id));
    write(folder.filePath("history-session.json"),QJsonDocument(QJsonObject{
        {"kind","evolver-history-session"},{"version",1},{"session",id}}).toJson());
    write(folder.filePath("state-1-1.dmp"),"// dump\n");
    for(const auto &name:folder.entryList(QDir::Files)) age(folder.filePath(name),seconds);
    if(lockFile) write(root.filePath(id+".lock"),"2147483000\nevolver-gui-unit\n\n");
    return folder.absolutePath();
}
}

UNIT_SUITE(historyStore) {
    constexpr qint64 day=24*60*60;
    QTemporaryDir scratch;
    const QDir root(scratch.filePath("evolver-history"));
    {
        QString why;
        auto session=HistoryStore::open(root.path(),&why);
        u.check(session.valid() && QFileInfo(session.folder).isDir() &&
                QFileInfo::exists(QDir(session.folder).filePath("history-session.json")) &&
                QFileInfo::exists(root.filePath(session.id+".lock")),"open creates a marked folder and holds its lock");
        u.check(HistoryStore::recognized("state-12-40.dmp") && HistoryStore::recognized("history-session.json") &&
                !HistoryStore::recognized("state-1.dmp") && !HistoryStore::recognized("notes.txt"),
                "only marker and saved-state names are recognized");
        const auto foreign=QDir(session.folder).filePath("notes.txt");
        write(QDir(session.folder).filePath("state-0-1.dmp"),"x");
        write(foreign,"keep");
        QStringList problems;
        u.check(!HistoryStore::removeFolder(session.folder,&problems) && QFile::exists(foreign) &&
                !QFile::exists(QDir(session.folder).filePath("state-0-1.dmp")) && problems.size()==1,
                "own cleanup removes saved states and leaves a foreign file");
        QFile::remove(foreign);
        problems.clear();
        u.check(HistoryStore::removeFolder(session.folder,&problems) && problems.isEmpty(),
                "own cleanup removes the folder once only History files remain");
    }
    {
        // Two live windows, one idle for three days, and a crashed owner.
        QString why;
        auto idle=HistoryStore::open(root.path(),&why);
        auto busy=HistoryStore::open(root.path(),&why);
        write(QDir(idle.folder).filePath("state-1-1.dmp"),"// dump\n");
        for(const auto &name:QDir(idle.folder).entryList(QDir::Files)) age(QDir(idle.folder).filePath(name),3*day);
        const auto dead=crashed(root,3*day);
        const auto recent=crashed(root,day);
        const auto unlocked=crashed(root,3*day,false);
        const auto sweep=HistoryStore::collect(root.path(),now,2*day,busy.id);
        u.check(QFileInfo(idle.folder).isDir() && QFileInfo(busy.folder).isDir(),"live windows keep their folders, idle or not");
        u.check(!QFileInfo::exists(dead) && !QFileInfo::exists(dead+".lock") && sweep.removed.contains(dead),
                "a crashed owner's expired folder and lock are collected");
        u.check(!QFileInfo::exists(unlocked),"an expired marked folder without a lock file is collected");
        u.check(QFileInfo(recent).isDir(),"a crashed owner's folder within retention is kept");
        u.check(sweep.removed.size()==2 && sweep.problems.isEmpty(),"nothing else is touched or reported");
        QStringList problems;
        HistoryStore::removeFolder(idle.folder,&problems);
        HistoryStore::removeFolder(busy.folder,&problems);
        HistoryStore::removeFolder(recent,&problems);
    }
    {
        // Unmarked neighbors, a foreign child, a wrong marker and a failed delete.
        const auto legacy=root.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces));
        root.mkpath(legacy);
        write(QDir(legacy).filePath("state-1-1.dmp"),"old build");
        age(QDir(legacy).filePath("state-1-1.dmp"),9*day);
        root.mkpath("project-backup");
        write(root.filePath("project-backup/data.fe"),"user");
        age(root.filePath("project-backup/data.fe"),9*day);
        const auto child=crashed(root,3*day);
        write(child+"/notes.txt","user notes");
        age(child+"/notes.txt",3*day);
        const auto wrong=crashed(root,3*day);
        write(QDir(wrong).filePath("history-session.json"),R"({"kind":"evolver-history-session","version":1,"session":"other"})");
        age(QDir(wrong).filePath("history-session.json"),3*day);
        const auto stuck=crashed(root,3*day);
        const auto readOnly=QDir(stuck).filePath("state-1-1.dmp");
        QFile::setPermissions(readOnly,QFile::ReadOwner);
        const auto sweep=HistoryStore::collect(root.path(),now,2*day);
        u.check(QFileInfo::exists(QDir(legacy).filePath("state-1-1.dmp")),"an unmarked legacy folder is left alone");
        u.check(QFileInfo::exists(root.filePath("project-backup/data.fe")),"a folder with another name is left alone");
        u.check(QFileInfo::exists(child+"/notes.txt") && QFileInfo::exists(child+"/state-1-1.dmp"),
                "a folder with a foreign child is left whole");
        u.check(QFileInfo::exists(QDir(wrong).filePath("state-1-1.dmp")),"a marker naming another session is not ownership");
        u.check(QFileInfo::exists(readOnly) && QFileInfo::exists(QDir(stuck).filePath("history-session.json")),
                "a failed delete keeps the marker for a later attempt");
        u.check(sweep.removed.isEmpty() && sweep.problems.size()==5,"each folder left behind has one reason");
        bool reasons=true;
        for(const auto &line:sweep.problems) reasons&=line.contains(": ");
        u.check(reasons,"reasons name the folder");
        QFile::setPermissions(readOnly,QFile::ReadOwner|QFile::WriteOwner);
        const auto again=HistoryStore::collect(root.path(),now,2*day);
        u.check(!QFileInfo::exists(stuck) && again.removed==QStringList{stuck},"a later sweep finishes the failed delete");
    }
#ifdef Q_OS_WIN
    {
        // A junction with a session name must not be followed out of the root.
        const QDir outside(scratch.filePath("outside"));
        outside.mkpath(".");
        write(outside.filePath("state-1-1.dmp"),"sentinel");
        write(outside.filePath("history-session.json"),"{}");
        age(outside.filePath("state-1-1.dmp"),9*day);
        const auto name=QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto link=QDir::toNativeSeparators(root.filePath(name));
        QProcess mklink;
        mklink.setStandardOutputFile(QProcess::nullDevice());
        mklink.start("cmd",{"/c","mklink","/J",link,QDir::toNativeSeparators(outside.path())});
        mklink.waitForFinished();
        const auto sweep=HistoryStore::collect(root.path(),now,2*day);
        u.check(QFileInfo(root.filePath(name)).isJunction() && QFileInfo::exists(outside.filePath("state-1-1.dmp")) &&
                sweep.removed.isEmpty(),"a junction is not followed");
        QDir().rmdir(root.filePath(name));
    }
#endif
    u.check(HistoryStore::collect(scratch.filePath("absent"),now).kept.isEmpty(),"a missing root is a no-op");
}
