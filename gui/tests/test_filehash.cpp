#include "unit.h"
#include "filehash.h"
#include <QCryptographicHash>
#include <QFile>
#include <QTemporaryDir>

UNIT_SUITE(fileHash)
{
    QTemporaryDir folder;
    // Sizes about the block of one mebibyte that the file is read in.
    for(const qint64 size : {0,1,55,64,(1<<20)-1,1<<20,(1<<20)+1,(5<<20)+7}) {
        QByteArray data(size,'\0');
        for(qint64 i=0;i<size;++i) data[i]=char((i*131)^(i>>9));
        const auto path=folder.filePath(QString::number(size));
        QFile file(path);
        const bool written=file.open(QIODevice::WriteOnly) && file.write(data)==size;
        file.close();
        qint64 bytes=-1;
        const auto hash=fileSha256(path,&bytes);
        u.check(written && bytes==size && hash==QString::fromLatin1(
            QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex()),
            "the hash of "+QString::number(size)+" bytes is SHA-256");
    }
    u.check(fileSha256(folder.filePath("missing")).isEmpty(),"a missing file has no hash");
}
