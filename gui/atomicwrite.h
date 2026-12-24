#pragma once

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QSaveFile>
#include <QUuid>

namespace AtomicWrite {
// A writer parameter lets the file gate exercise short writes on a real
// temporary file, including the cancellation path.
template<class Writer>
bool replace(const QString &path,const QByteArray &bytes,QString *problem,Writer write)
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
    if(!file.commit()) {
        *problem=path+": commit (rename over the file) failed ("+file.errorString()+")";
        return false;
    }
    return true;
}

inline bool replace(const QString &path,const QByteArray &bytes,QString *problem)
{
    return replace(path,bytes,problem,[](QSaveFile &file,const QByteArray &data) {
        return file.write(data);
    });
}

struct Part { QString path; QByteArray bytes; };
// FIX-224, FIX-225: write every file or none. All new bytes are stored beside
// their targets first. The earlier versions then move aside before the first
// new file takes its name, so a file that cannot be replaced is found while
// the old set is whole, and old and new files never stand side by side. A
// failure moves the earlier versions back.
inline bool replaceTogether(const QList<Part> &parts,bool overwrite,QString *problem)
{
    struct Step { QString path,staged,earlier; bool saved=false,installed=false; };
    QList<Step> steps;
    auto fail=[&](const QString &why) {
        *problem=why;
        for(auto &s:steps) if(s.installed) QFile::remove(s.path);
        for(auto &s:steps) {
            QFile::remove(s.staged);
            if(s.saved && !QFile::rename(s.earlier,s.path)) *problem+="; the earlier version is kept at "+s.earlier;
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
        QString why; if(!replace(steps.last().staged,part.bytes,&why)) return fail(why);
        if(exists) QFile::setPermissions(steps.last().staged,info.permissions());
    }
    for(auto &s:steps) if(!s.earlier.isEmpty()) {
        s.saved=QFile::rename(s.path,s.earlier);
        if(!s.saved) return fail(s.path+": is in use or cannot be replaced");
    }
    for(auto &s:steps) {
        s.installed=QFile::rename(s.staged,s.path); // refuses a file that appeared meanwhile
        if(!s.installed) return fail(s.path+": cannot be written");
    }
    for(auto &s:steps) if(s.saved) QFile::remove(s.earlier);
    return true;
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
