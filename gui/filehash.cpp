#include "filehash.h"
#include <QByteArray>
#include <QCryptographicHash>
#include <QFile>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <bcrypt.h>
#endif

namespace {
class Sha256
{
public:
    Sha256()
    {
#ifdef Q_OS_WIN
        // The provider stays open for the life of the program.
        static const BCRYPT_ALG_HANDLE provider=[] {
            BCRYPT_ALG_HANDLE opened=nullptr;
            return BCryptOpenAlgorithmProvider(&opened,BCRYPT_SHA256_ALGORITHM,nullptr,0)==0?opened:nullptr;
        }();
        if(provider && BCryptCreateHash(provider,&system,nullptr,0,nullptr,0,0)!=0) system=nullptr;
#endif
    }
    ~Sha256()
    {
#ifdef Q_OS_WIN
        if(system) BCryptDestroyHash(system);
#endif
    }
    Q_DISABLE_COPY(Sha256)
    bool add(char *data,qint64 length)
    {
#ifdef Q_OS_WIN
        if(system) return BCryptHashData(system,reinterpret_cast<PUCHAR>(data),ULONG(length),0)==0;
#endif
        portable.addData(QByteArrayView(data,length));
        return true;
    }
    QByteArray result()
    {
#ifdef Q_OS_WIN
        if(system) {
            QByteArray digest(32,'\0');
            return BCryptFinishHash(system,reinterpret_cast<PUCHAR>(digest.data()),32,0)==0?digest:QByteArray();
        }
#endif
        return portable.result();
    }
private:
#ifdef Q_OS_WIN
    BCRYPT_HASH_HANDLE system=nullptr;
#endif
    QCryptographicHash portable{QCryptographicHash::Sha256};
};
}

QString fileSha256(const QString &path,qint64 *bytes)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly|QIODevice::Unbuffered)) return {};
    Sha256 hash;
    QByteArray block(1<<20,Qt::Uninitialized);
    qint64 total=0;
    for(;;) {
        const auto got=file.read(block.data(),block.size());
        if(got<0 || (got>0 && !hash.add(block.data(),got))) return {};
        if(got==0) break;
        total+=got;
    }
    if(bytes) *bytes=total;
    return QString::fromLatin1(hash.result().toHex());
}
