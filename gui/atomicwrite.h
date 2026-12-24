#pragma once

#include <QDateTime>
#include <QFileInfo>
#include <QSaveFile>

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
