#include "install.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryFile>

namespace Install {

QString root()
{
    const QDir dir(QCoreApplication::applicationDirPath());
    if(QFileInfo(dir.filePath("evolver-engine.exe")).isFile() &&
       QFileInfo(dir.filePath("fe/cube.fe")).isFile() &&
       QFileInfo(dir.filePath("doc/commands.htm")).isFile())
        return dir.absolutePath();
    return QString();
}

QString samplesDirectory()
{
    const auto r=root();
    return r.isEmpty()?QString():QDir(r).filePath("fe");
}

QString documentationDirectory()
{
    const auto r=root();
    return r.isEmpty()?QString():QDir(r).filePath("doc");
}

QString sourceDocumentationDirectory()
{
    if(!root().isEmpty()) return QString();
    QDir dir(QCoreApplication::applicationDirPath());
    for(int up=0;up<4;++up) {
        if(QFileInfo(dir.filePath("doc/commands.htm")).isFile())
            return QDir(dir.filePath("doc")).absolutePath();
        if(!dir.cdUp()) break;
    }
    return QString();
}

QString evolverPath(const QString &workingDirectory)
{
    const QDir work(workingDirectory);
    QStringList entries{work.filePath("fe"),work.filePath("doc")};
    for(const auto &packaged : {samplesDirectory(),documentationDirectory(),sourceDocumentationDirectory()})
        if(!packaged.isEmpty() && !entries.contains(packaged,Qt::CaseInsensitive))
            entries<<packaged;
    for(auto &entry : entries) entry=QDir::toNativeSeparators(entry);
    return entries.join(QDir::listSeparator());
}

static bool writable(const QString &directory)
{
    // QFileInfo::isWritable() ignores NTFS ACLs, so Program Files would look
    // writable; creating a file is the reliable test.
    QTemporaryFile probe(QDir(directory).filePath(".evolver-write-probe-XXXXXX"));
    return probe.open();
}

QString defaultWorkingDirectory(const QString &current)
{
    const auto r=root();
    if(r.isEmpty()) return current;
    const auto here=QFileInfo(current).absoluteFilePath();
    if(QString::compare(QDir::cleanPath(here),QDir::cleanPath(r),Qt::CaseInsensitive)!=0 &&
       writable(here)) return current;
    const auto documents=QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const auto mine=QDir(documents.isEmpty()?QDir::homePath():documents).filePath("Surface Evolver");
    QDir().mkpath(mine);
    return QFileInfo(mine).isDir()?mine:current;
}

QString openDirectory(const QString &current)
{
    const auto samples=samplesDirectory();
    if(samples.isEmpty() || !QDir(current).entryList({"*.fe"},QDir::Files).isEmpty())
        return current;
    return samples;
}

}
