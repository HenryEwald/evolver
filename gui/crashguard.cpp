#include "crashguard.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <atomic>
#include <mutex>
#include <thread>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dbghelp.h>
#endif

struct McpCrashGuard::State {
    explicit State(const QString &profile) : directory(QDir(profile).filePath("crash")) {}
    QDir directory;
    QTimer heartbeat;
    QJsonArray recent;
    QByteArray snapshot="[]\n";
    std::mutex snapshots;

#ifdef Q_OS_WIN
    static State *active;
    std::atomic<quint64> lastBeat{GetTickCount64()};
    HANDLE stop=nullptr;
    std::thread watcher;
    LPTOP_LEVEL_EXCEPTION_FILTER previous=nullptr;
    UINT errorMode=0;
    std::mutex dumping;
    std::atomic<int> serial{0};

    static LONG WINAPI unhandled(EXCEPTION_POINTERS *exception)
    {
        if (active) active->dump("crash",exception);
        return EXCEPTION_EXECUTE_HANDLER;
    }

    void dump(const QString &kind,EXCEPTION_POINTERS *exception=nullptr)
    {
        const auto now=QDateTime::currentDateTimeUtc();
        const auto id=now.toString("yyyyMMdd-HHmmss-zzz") + "-" +
            QString::number(GetCurrentProcessId()) + "-" + QString::number(++serial);
        const QDir target(directory.filePath(id));
        if (!directory.mkpath(id)) return;
        QByteArray calls;
        {
            // The fault may have occurred while publishing a new snapshot.
            // Use the last completed snapshot when the publisher is free.
            const std::unique_lock<std::mutex> lock(snapshots,std::try_to_lock);
            calls=lock ? snapshot : QByteArray("[]\n");
        }
        auto write=[&](const QString &name,const QByteArray &bytes) {
            QFile file(target.filePath(name));
            if (file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) file.write(bytes);
        };
        write("calls.json",calls);
        const auto dumpFile=QDir::toNativeSeparators(target.filePath(kind+".dmp")).toStdWString();
        const HANDLE file=CreateFileW(dumpFile.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        bool written=false;
        DWORD dumpError=0;
        if (file!=INVALID_HANDLE_VALUE) {
            MINIDUMP_EXCEPTION_INFORMATION info{GetCurrentThreadId(),exception,FALSE};
            // DbgHelp calls are single-threaded. A best-effort dump avoids
            // deadlocking the crashing GUI if the hang writer owns DbgHelp.
            const std::unique_lock<std::mutex> lock(dumping,std::try_to_lock);
            if (lock) {
                written=MiniDumpWriteDump(GetCurrentProcess(),GetCurrentProcessId(),file,MiniDumpNormal,
                                          exception ? &info : nullptr,nullptr,nullptr);
                if (!written) dumpError=GetLastError();
            } else dumpError=ERROR_BUSY;
            CloseHandle(file);
        } else dumpError=GetLastError();
        QJsonObject metadata{{"kind",kind},{"pid",qint64(GetCurrentProcessId())},
            {"timestamp",now.toString(Qt::ISODateWithMs)},{"dump_written",written}};
        if (exception) metadata["exception_code"]=QString("0x%1").arg(exception->ExceptionRecord->ExceptionCode,8,16,QChar('0'));
        else metadata["unresponsive_ms"]=qint64(GetTickCount64()-lastBeat.load());
        if (!written) metadata["dump_error"]=qint64(dumpError);
        write(kind+".json",QJsonDocument(metadata).toJson());
    }

    void watch()
    {
        quint64 recorded=0;
        while (WaitForSingleObject(stop,250)==WAIT_TIMEOUT) {
            const auto beat=lastBeat.load();
            if (beat!=recorded && GetTickCount64()-beat>=10000) {
                recorded=beat;
                dump("hang");
            }
        }
    }
#endif
};

#ifdef Q_OS_WIN
McpCrashGuard::State *McpCrashGuard::State::active=nullptr;
#endif

McpCrashGuard::McpCrashGuard(const QString &profile,QObject *parent)
    : QObject(parent),state(std::make_unique<State>(profile))
{
    setObjectName("mcpCrashGuard");
#ifdef Q_OS_WIN
    state->directory.mkpath(".");
    state->active=state.get();
    state->previous=SetUnhandledExceptionFilter(State::unhandled);
    state->errorMode=GetErrorMode();
    SetErrorMode(state->errorMode | SEM_NOGPFAULTERRORBOX);
    state->stop=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if (state->stop) {
        connect(&state->heartbeat,&QTimer::timeout,this,[this] { state->lastBeat.store(GetTickCount64()); });
        state->heartbeat.start(250);
        state->watcher=std::thread([this] { state->watch(); });
    }
#endif
}

McpCrashGuard::~McpCrashGuard()
{
#ifdef Q_OS_WIN
    state->heartbeat.stop();
    if (state->stop) {
        SetEvent(state->stop);
        state->watcher.join();
        CloseHandle(state->stop);
    }
    SetUnhandledExceptionFilter(state->previous);
    SetErrorMode(state->errorMode);
    state->active=nullptr;
#endif
}

void McpCrashGuard::observe(const QString &tool,const QJsonObject &arguments,const QString &outcome)
{
    if (state->recent.size()==50) state->recent.removeFirst();
    state->recent.append(QJsonObject{{"tool",tool},{"arguments",arguments},{"outcome",outcome}});
    const auto snapshot=QJsonDocument(state->recent).toJson();
    const std::lock_guard<std::mutex> lock(state->snapshots);
    state->snapshot=snapshot;
}

void McpCrashGuard::verifyCrash()
{
#ifdef Q_OS_WIN
    RaiseException(EXCEPTION_ACCESS_VIOLATION,EXCEPTION_NONCONTINUABLE,0,nullptr);
#endif
}

void McpCrashGuard::verifyHang()
{
#ifdef Q_OS_WIN
    Sleep(12000);
#endif
}
