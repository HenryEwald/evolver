#include "historystore.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUuid>

namespace HistoryStore {
namespace {
const char marker[]="history-session.json";
const char markerKind[]="evolver-history-session";

#ifdef Q_OS_WIN
constexpr auto sensitivity=Qt::CaseInsensitive;
#else
constexpr auto sensitivity=Qt::CaseSensitive;
#endif

bool sessionName(const QString &name)
{
    const QUuid id(name);
    return !id.isNull() && id.toString(QUuid::WithoutBraces)==name;
}

QSharedPointer<QLockFile> claim(const QString &root,const QString &id)
{
    auto lock=QSharedPointer<QLockFile>::create(QDir(root).filePath(id+".lock"));
    lock->setStaleLockTime(0);  // a window can stay open indefinitely
    return lock->tryLock()?lock:QSharedPointer<QLockFile>();
}

bool marked(const QString &folder,const QString &id)
{
    QFile file(QDir(folder).filePath(marker));
    if(!file.open(QIODevice::ReadOnly) || file.size()>4096) return false;
    const auto document=QJsonDocument::fromJson(file.readAll()).object();
    return document.value("kind")==QLatin1String(markerKind) &&
           document.value("version").toInt()==1 && document.value("session")==id;
}

QString native(const QString &path) { return QDir::toNativeSeparators(path); }
}

Session open(const QString &root,QString *why)
{
    Session session;
    if(!QDir().mkpath(root)) {
        *why="History could not create "+native(root)+".";
        return {};
    }
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto lock=claim(root,id);
    const auto folder=QDir(root).absoluteFilePath(id);
    if(!lock || !QDir().mkdir(folder)) {
        *why="History could not create "+native(folder)+".";
        return {};
    }
    QFile file(QDir(folder).filePath(marker));
    const QJsonObject document{{"kind",markerKind},{"version",1},{"session",id},
        {"pid",QCoreApplication::applicationPid()},
        {"created",QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
    const auto bytes=QJsonDocument(document).toJson(QJsonDocument::Compact);
    if(!file.open(QIODevice::WriteOnly|QIODevice::NewOnly) || file.write(bytes)!=bytes.size() ||
       !file.flush()) {
        file.close();
        QFile::remove(file.fileName());
        QDir().rmdir(folder);
        *why="History could not write its owner marker in "+native(folder)+".";
        return {};
    }
    file.close();
    session.root=QDir(root).absolutePath();
    session.id=id;
    session.folder=folder;
    session.lock=lock;
    return session;
}

bool recognized(const QString &name)
{
    static const QRegularExpression state(QRegularExpression::anchoredPattern(R"(state-[0-9]+-[0-9]+\.dmp)"));
    return name==QLatin1String(marker) || state.match(name).hasMatch();
}

bool removeFolder(const QString &folder,QStringList *problems)
{
    const QDir directory(folder);
    if(!directory.exists()) return true;
    bool markerSeen=false;
    for(const auto &entry:directory.entryInfoList(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot)) {
        if(entry.isSymLink() || entry.isJunction() || !entry.isFile() || !recognized(entry.fileName())) {
            problems->append(native(entry.absoluteFilePath())+": not written by History, left in place");
            continue;
        }
        // The marker goes last so a folder left half removed is still recognizably ours.
        if(entry.fileName()==QLatin1String(marker)) { markerSeen=true; continue; }
        if(!QFile::remove(entry.absoluteFilePath()) && entry.exists())
            problems->append(native(entry.absoluteFilePath())+": could not be deleted");
    }
    if(markerSeen && directory.entryList(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot).size()==1 &&
       !QFile::remove(directory.filePath(marker)))
        problems->append(native(directory.filePath(marker))+": could not be deleted");
    if(directory.entryList(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot).isEmpty() &&
       !QDir().rmdir(folder))
        problems->append(native(folder)+": could not be deleted");
    return !QFileInfo::exists(folder);
}

Sweep collect(const QString &root,const QDateTime &now,qint64 retention,const QString &skip)
{
    Sweep sweep;
    const auto canonicalRoot=QFileInfo(root).canonicalFilePath();
    if(canonicalRoot.isEmpty()) return sweep;
    const auto cutoff=now.addSecs(-retention);
    for(const auto &entry:QDir(root).entryInfoList(QDir::Dirs|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot)) {
        const auto name=entry.fileName();
        const auto path=entry.absoluteFilePath();
        if(name.compare(skip,sensitivity)==0) continue;
        auto keep=[&](const QString &why) {
            sweep.kept.append(path);
            if(!why.isEmpty()) sweep.problems.append(native(path)+": "+why);
        };
        if(entry.isSymLink() || entry.isJunction()) { keep("a link, not followed"); continue; }
        if(QFileInfo(entry.canonicalFilePath()).absolutePath().compare(canonicalRoot,sensitivity)!=0) {
            keep("resolves outside the History folder");
            continue;
        }
        if(!sessionName(name)) { keep("not a History session folder"); continue; }
        if(!marked(path,name)) { keep("no owner marker (an older build or another program), left in place"); continue; }
        const auto entries=QDir(path).entryInfoList(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot);
        bool recent=false;
        for(const auto &item:entries) recent|=item.lastModified()>cutoff;
        if(recent) { keep({}); continue; }
        const auto lock=claim(root,name);
        if(!lock) { keep({}); continue; }   // its window is still open
        QString foreign;
        for(const auto &item:entries)
            if(item.isSymLink() || item.isJunction() || !item.isFile() || !recognized(item.fileName()))
                foreign=item.fileName();
        if(!foreign.isEmpty()) { keep("contains "+foreign+", which History did not write"); continue; }
        if(removeFolder(path,&sweep.problems)) sweep.removed.append(path);
        else sweep.kept.append(path);
    }
    return sweep;
}

}  // namespace HistoryStore
