#pragma once

#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QSaveFile>
#include <QThread>
#include <QUuid>

namespace AtomicWrite {
// Empty when there is no such file.
inline QString fileVersion(const QString &path)
{
    const QFileInfo info(path);
    return info.isFile()?QString("%1 %2").arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch()):QString();
}

// One try. `version` is the file it may replace, as fileVersion() gave it.
template<class Writer>
bool replaceOnce(const QString &path,const QByteArray &bytes,QString *problem,Writer write,const QString &version,bool *renameRefused)
{
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if(!file.open(QIODevice::WriteOnly)) {
        *problem=path+": could not open for writing ("+file.errorString()+")";
        return false;
    }
    if(const qint64 written=write(file,bytes);written!=bytes.size()) {
        *problem=path+": incomplete write, "+QString::number(written)+" of "+QString::number(bytes.size())+" bytes ("+file.errorString()+")";
        file.cancelWriting();
        return false;
    }
    if(fileVersion(path)!=version) {
        *problem=path+": another program changed the file during the save";
        file.cancelWriting();
        return false;
    }
    if(!file.commit()) {
        *renameRefused=true;
        *problem=path+": commit (rename over the file) failed ("+file.errorString()+")";
        return false;
    }
    return true;
}

// A writer parameter lets the file gate exercise short writes on a real
// temporary file, including the cancellation path.
// FIX-071, FIX-152: Windows refuses to rename over a file that another program
// (virus scanner, search indexer, backup) has open, and such a program opens a
// file just after it was written. It lets go within milliseconds, so a refused
// rename is tried again for up to a second, unless that program changed the
// file: the caller checked the version it replaces. A failed commit removes
// the temporary file, so each try writes it again. Nothing else is retried.
constexpr int commitPatienceMs=1000;
template<class Writer>
bool replace(const QString &path,const QByteArray &bytes,QString *problem,Writer write)
{
    const QString version=fileVersion(path);
    QElapsedTimer patience;
    patience.start();
    for(;;) {
        bool renameRefused=false;
        QString why;
        if(replaceOnce(path,bytes,&why,write,version,&renameRefused)) return true;
        *problem=why;
        if(!renameRefused || version.isEmpty() || patience.elapsed()>=commitPatienceMs) return false;
        QThread::msleep(20);
        problem->clear();
    }
}

inline bool replace(const QString &path,const QByteArray &bytes,QString *problem)
{
    return replace(path,bytes,problem,[](QSaveFile &file,const QByteArray &data) {
        return file.write(data);
    });
}

// The problem text without the leading file name, for a message that names the file itself.
inline QString reason(const QString &path,const QString &problem)
{
    QString why=problem.startsWith(path+": ")?problem.mid(path.size()+2):problem;
    if(!why.isEmpty()) why[0]=why[0].toUpper();
    return why;
}

// A rename to a name that is free, with the patience of replace() (FIX-442).
// It stops when the file it waits for changes.
inline bool move(const QString &from,const QString &to)
{
    const QString version=fileVersion(from);
    QElapsedTimer patience;
    patience.start();
    while(!QFile::rename(from,to)) {
        if(patience.elapsed()>=commitPatienceMs || QFileInfo::exists(to) || fileVersion(from)!=version) return false;
        QThread::msleep(20);
    }
    return true;
}

struct Part { QString path; QByteArray bytes; };
// FIX-224, FIX-225: write every file or none. All new bytes are stored beside
// their targets first. The earlier versions then move aside before the first
// new file takes its name, so a file that cannot be replaced is found while
// the old set is whole, and old and new files never stand side by side. A
// failure moves the earlier versions back.
template<class Writer>
bool replaceTogether(const QList<Part> &parts,bool overwrite,QString *problem,Writer write)
{
    struct Step { QString path,staged,earlier; bool saved=false,installed=false; };
    QList<Step> steps;
    auto fail=[&](const QString &why) {
        *problem=why;
        for(auto &s:steps) if(s.installed) QFile::remove(s.path);
        for(auto &s:steps) {
            QFile::remove(s.staged);
            if(s.saved && !move(s.earlier,s.path)) *problem+="; the earlier version is kept at "+s.earlier;
        }
        return false;
    };
    const QString mark=QUuid::createUuid().toString(QUuid::Id128).left(12);
    for(const auto &part:parts) {
        QFileInfo info(part.path);
        // Replace the file a link points to, as QSaveFile does.
        const QString path=info.isSymLink() && info.exists()?info.canonicalFilePath():part.path; info.setFile(path);
        const bool exists=info.exists();
        if(exists && (!overwrite || !info.isFile() || !info.isWritable())) return fail(path+": cannot be replaced");
        steps.append({path,path+".new-"+mark,exists?path+".earlier-"+mark:QString()});
        QString why;
        if(!replace(steps.last().staged,part.bytes,&why,write)) return fail(why.replace(steps.last().staged,path));
        if(exists) QFile::setPermissions(steps.last().staged,info.permissions());
    }
    for(auto &s:steps) if(!s.earlier.isEmpty()) {
        s.saved=move(s.path,s.earlier);
        if(!s.saved) return fail(s.path+": is in use or cannot be replaced");
    }
    for(auto &s:steps) {
        s.installed=move(s.staged,s.path); // refuses a file that appeared meanwhile
        if(!s.installed) return fail(s.path+": cannot be written");
    }
    for(auto &s:steps) if(s.saved) QFile::remove(s.earlier);
    return true;
}

inline bool replaceTogether(const QList<Part> &parts,bool overwrite,QString *problem)
{
    return replaceTogether(parts,overwrite,problem,[](QSaveFile &file,const QByteArray &data) {
        return file.write(data);
    });
}

// FIX-081: an unused name beside `path` for the version a save replaces, so
// two replaces in one second keep two copies.
inline QString externalCopyPath(const QString &path)
{
    const QString base=path+".external-"+QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
    QString name=base;
    for(int n=2;QFileInfo::exists(name);++n) name=base+"-"+QString::number(n);
    return name;
}
}
