#pragma once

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
}
