#include "discovery.h"
#include "version.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>
#include <limits>
#ifdef Q_OS_WIN
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#else
#include <signal.h>
#include <errno.h>
#endif
namespace Mcp {
QString agentDirectory() {
#ifdef Q_OS_WIN
    auto local=qEnvironmentVariable("LOCALAPPDATA");
    if(local.isEmpty()) local=QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return QDir(local).filePath("SurfaceEvolver/agents");
#else
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)).filePath("SurfaceEvolver/agents");
#endif
}
QString agentToken() { QByteArray bytes(32,Qt::Uninitialized); for(auto &v:bytes) v=char(QRandomGenerator::system()->generate()&255); return QString::fromLatin1(bytes.toHex()); }
bool agentProcessAlive(qint64 pid) {
    if(pid<=0 || pid>0xffffffffLL) return false;
#ifdef Q_OS_WIN
    const auto handle=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,DWORD(pid));
    if(!handle) return GetLastError()==ERROR_ACCESS_DENIED;
    DWORD code=0; const bool alive=GetExitCodeProcess(handle,&code) && code==STILL_ACTIVE; CloseHandle(handle); return alive;
#else
    if(pid>std::numeric_limits<pid_t>::max()) return false;
    return kill(pid_t(pid),0)==0 || errno==EPERM;
#endif
}
#ifdef Q_OS_WIN
static QString userSid() {
    HANDLE token=nullptr; if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token)) return {};
    DWORD length=0; GetTokenInformation(token,TokenUser,nullptr,0,&length); QByteArray bytes(int(length),Qt::Uninitialized);
    const bool ok=GetTokenInformation(token,TokenUser,bytes.data(),length,&length); CloseHandle(token); if(!ok) return {};
    LPWSTR sid=nullptr; if(!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER *>(bytes.data())->User.Sid,&sid)) return {};
    const auto result=QString::fromWCharArray(sid); LocalFree(sid); return result;
}
#endif
bool privateDiscoveryFile(const QString &path) {
    if(!QFileInfo(path).isFile() || QFileInfo(path).isSymLink()) return false;
#ifdef Q_OS_WIN
    PSID owner=nullptr; PACL acl=nullptr; PSECURITY_DESCRIPTOR descriptor=nullptr;
    if(GetNamedSecurityInfoW(const_cast<wchar_t *>(reinterpret_cast<const wchar_t *>(path.utf16())),SE_FILE_OBJECT,OWNER_SECURITY_INFORMATION|DACL_SECURITY_INFORMATION,&owner,nullptr,&acl,nullptr,&descriptor)!=ERROR_SUCCESS) return false;
    SECURITY_DESCRIPTOR_CONTROL control=0; DWORD revision=0; LPWSTR sid=nullptr; bool ok=false;
    if(owner && acl && acl->AceCount==1 && GetSecurityDescriptorControl(descriptor,&control,&revision) && (control&SE_DACL_PROTECTED) && ConvertSidToStringSidW(owner,&sid)) {
        void *raw=nullptr; if(GetAce(acl,0,&raw)) { const auto ace=static_cast<ACCESS_ALLOWED_ACE *>(raw); ok=ace->Header.AceType==ACCESS_ALLOWED_ACE_TYPE && EqualSid(owner,&ace->SidStart) && QString::fromWCharArray(sid)==userSid(); }
    }
    if(sid) LocalFree(sid);
    LocalFree(descriptor); return ok;
#else
    return !(QFile::permissions(path)&(QFileDevice::ReadGroup|QFileDevice::WriteGroup|QFileDevice::ReadOther|QFileDevice::WriteOther));
#endif
}
bool writeDiscovery(AgentDiscovery &record,QString *error,const QString &directory) {
    error->clear(); const auto dir=directory.isEmpty()?agentDirectory():directory;
    if(!QDir::isAbsolutePath(dir) || record.pid<=0 || record.pid>0xffffffffLL || record.pipe.isEmpty() || !QRegularExpression("^[0-9a-f]{64}$").match(record.token).hasMatch() || !QDir().mkpath(dir)) { *error="Invalid discovery record or directory"; return false; }
    record.path=QDir(dir).filePath(QString::number(record.pid)+".json");
    const auto bytes=QJsonDocument(QJsonObject{{"pipe",record.pipe},{"token",record.token},{"catalog",record.catalog},{"document",record.document},{"pid",record.pid}}).toJson(QJsonDocument::Compact);
    if(bytes.size()>65536) { *error="Discovery record exceeds 64 KiB"; return false; }
#ifdef Q_OS_WIN
    const auto sid=userSid(); PSECURITY_DESCRIPTOR descriptor=nullptr;
    const auto sddl="O:"+sid+"D:P(A;;FA;;;"+sid+")";
    if(sid.isEmpty() || !ConvertStringSecurityDescriptorToSecurityDescriptorW(reinterpret_cast<const wchar_t *>(sddl.utf16()),SDDL_REVISION_1,&descriptor,nullptr)) { *error="Cannot create private discovery ACL"; return false; }
    SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES),descriptor,FALSE};
    const auto handle=CreateFileW(reinterpret_cast<const wchar_t *>(record.path.utf16()),GENERIC_WRITE,FILE_SHARE_READ,&attributes,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr); LocalFree(descriptor);
    if(handle==INVALID_HANDLE_VALUE) { *error="Cannot create private discovery file ("+QString::number(GetLastError())+")"; return false; }
    DWORD count=0; const bool written=WriteFile(handle,bytes.constData(),DWORD(bytes.size()),&count,nullptr) && count==DWORD(bytes.size()) && FlushFileBuffers(handle); CloseHandle(handle);
#else
    QFile file(record.path); const bool opened=file.open(QIODevice::WriteOnly|QIODevice::NewOnly,QFileDevice::ReadOwner|QFileDevice::WriteOwner);
    if(!opened) { *error=file.errorString(); return false; } const bool written=file.write(bytes)==bytes.size() && file.flush(); file.close();
#endif
    if(!written || !QFile::setPermissions(record.path,QFileDevice::ReadOwner|QFileDevice::WriteOwner) || !privateDiscoveryFile(record.path)) { QFile::remove(record.path); *error="Private discovery write/permissions failed"; return false; }
    return true;
}
QVector<AgentDiscovery> discoverAgents(const QString &directory) {
    QVector<AgentDiscovery> records; QDir dir(directory.isEmpty()?agentDirectory():directory);
    for(const auto &info:dir.entryInfoList({"*.json"},QDir::Files|QDir::NoSymLinks)) {
        if(!privateDiscoveryFile(info.absoluteFilePath())) continue;
        QFile file(info.absoluteFilePath()); if(!file.open(QIODevice::ReadOnly) || file.size()>65536) continue;
        QJsonParseError error; const auto doc=QJsonDocument::fromJson(file.readAll(),&error); const auto o=doc.object(); if(error.error!=QJsonParseError::NoError) continue;
        const double pid=o["pid"].toDouble(-1); if(pid<=0 || pid>0xffffffffLL || pid!=qint64(pid) || info.fileName()!=QString::number(qint64(pid))+".json") continue;
        AgentDiscovery r{o["pipe"].toString(),o["token"].toString(),o["catalog"].toString(),o["document"].toString(),info.absoluteFilePath(),qint64(pid),info.lastModified().toMSecsSinceEpoch()};
        if(r.pipe.isEmpty() || !QRegularExpression("^[0-9a-f]{64}$").match(r.token).hasMatch()) continue;
        if(!agentProcessAlive(r.pid)) { file.close(); QFile::remove(r.path); continue; } records.append(r);
    }
    std::sort(records.begin(),records.end(),[](const auto &a,const auto &b) { return a.modified>b.modified; }); return records;
}
DiscoveryFile::~DiscoveryFile() { clear(); }
bool DiscoveryFile::publish(const QString &pipe,const QString &document,QString *error,const QString &directory) {
    clear(); record={pipe,agentToken(),catalogVersion(),document,{},QCoreApplication::applicationPid(),0};
    if(writeDiscovery(record,error,directory)) return true;
    record.path.clear(); return false;
}
void DiscoveryFile::clear() {
    if(!record.path.isEmpty() && privateDiscoveryFile(record.path)) { QFile file(record.path); if(file.open(QIODevice::ReadOnly)) { const auto o=QJsonDocument::fromJson(file.readAll()).object(); file.close(); if(o["token"]==record.token && o["pid"].toVariant().toLongLong()==record.pid) QFile::remove(record.path); } }
    record={};
}
}
