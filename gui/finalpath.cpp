#include "finalpath.h"
#include <QDir>
#include <QFileInfo>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#endif
QString finalPath(const QString &path)
{
#ifdef Q_OS_WIN
    if(path.isEmpty()) return {};
    QString native=QDir::toNativeSeparators(QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
    // Win32 needs the long form near MAX_PATH; Qt adds it for its own calls.
    if(native.size()>=248 && !native.startsWith("\\\\?\\"))
        native=native.startsWith("\\\\")?"\\\\?\\UNC\\"+native.mid(2):"\\\\?\\"+native;
    const HANDLE file=CreateFileW(native.toStdWString().c_str(),0,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr);
    if(file==INVALID_HANDLE_VALUE) return {};
    std::wstring buffer(32768,L'\0');
    const DWORD size=GetFinalPathNameByHandleW(file,buffer.data(),DWORD(buffer.size()),FILE_NAME_NORMALIZED);
    CloseHandle(file);
    if(!size || size>=buffer.size()) return {};
    auto result=QString::fromWCharArray(buffer.data(),int(size));
    if(result.startsWith("\\\\?\\UNC\\")) result="\\\\"+result.mid(8);
    else if(result.startsWith("\\\\?\\")) result=result.mid(4);
    return QDir::cleanPath(QDir::fromNativeSeparators(result));
#else
    return QFileInfo(path).canonicalFilePath();
#endif
}
