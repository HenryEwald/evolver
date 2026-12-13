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
        *problem=path+": "+file.errorString();
        return false;
    }
    if(write(file,bytes)!=bytes.size()) {
        *problem=path+": incomplete write ("+file.errorString()+")";
        file.cancelWriting();
        return false;
    }
    if(!file.commit()) {
        *problem=path+": replacement failed ("+file.errorString()+")";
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
