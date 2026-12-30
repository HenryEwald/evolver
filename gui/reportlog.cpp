#include "reportlog.h"
#include "appsettings.h"
#include "help/controlhelp.h"
#include "help/helpfilter.h"
#include "shell.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace ReportLog {
namespace {
QStringList events;
QString folder;
#ifdef Q_OS_WIN
// The exception filter cannot safely allocate, wait for the UI thread, or
// invoke Qt. Publish a bounded copy while the application is healthy.
wchar_t crashPath[32768];
char snapshot[8192];
DWORD length=0;
volatile LONG busy=0;
LPTOP_LEVEL_EXCEPTION_FILTER previous=nullptr;

LONG WINAPI capture(EXCEPTION_POINTERS *fault)
{
    HANDLE file=CreateFileW(crashPath,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file!=INVALID_HANDLE_VALUE) {
        char line[]="Unhandled Windows exception 0x00000000\r\n";
        DWORD code=fault->ExceptionRecord->ExceptionCode;
        for(int i=0;i<8;++i) {
            line[sizeof(line)-4-i]="0123456789ABCDEF"[code&15];
            code>>=4;
        }
        DWORD written;
        WriteFile(file,line,sizeof(line)-1,&written,nullptr);
        if(InterlockedCompareExchange(&busy,1,0)==0) {
            WriteFile(file,snapshot,length,&written,nullptr);
            InterlockedExchange(&busy,0);
        }
        CloseHandle(file);
    }
    return previous?previous(fault):EXCEPTION_CONTINUE_SEARCH;
}
#endif

void record(const QString &text)
{
    events.append(QDateTime::currentDateTimeUtc().toString(Qt::ISODate)+" "+text);
    while(events.size()>30) events.removeFirst();
#ifdef Q_OS_WIN
    const auto bytes=session().toUtf8().left(sizeof(snapshot));
    if(InterlockedCompareExchange(&busy,1,0)==0) {
        length=DWORD(bytes.size());
        memcpy(snapshot,bytes.constData(),length);
        InterlockedExchange(&busy,0);
    }
#endif
}

class Activity : public QObject {
    Shell &shell;
public:
    explicit Activity(Shell &s) : QObject(&s),shell(s) {}
    bool eventFilter(QObject *object,QEvent *event) override {
        if(event->type()==QEvent::MouseButtonPress && shell.controlHelp) {
            auto widget=qobject_cast<QWidget *>(object);
            if(widget && widget->window()==&shell)
                if(auto entry=shell.controlHelp->entryFor(widget,false))
                    record("Control "+entry->id);
        }
        return false;
    }
};
}

void start(Shell &shell)
{
    const bool interactive=qApp->property("interactiveStartup").toBool();
    const auto root=interactive?QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                               :QFileInfo(appSettings().fileName()).absolutePath();
    if(!root.isEmpty() && (interactive || QSettings::defaultFormat()==QSettings::IniFormat))
        folder=QDir(root).filePath("diagnostics");
    record("Desktop started");
    qApp->installEventFilter(new Activity(shell));
#ifdef Q_OS_WIN
    if(interactive && !folder.isEmpty() && QDir().mkpath(folder)) {
        auto path=QDir::toNativeSeparators(folder+"/desktop.log");
        if(path.size()<32768) {
            crashPath[path.toWCharArray(crashPath)]=0;
            previous=SetUnhandledExceptionFilter(capture);
        }
    }
#endif
}

QString session()
{
    return "Desktop v"+qApp->applicationVersion()+"\n"+events.join('\n');
}

void diagnostic(const QString &severity,const QString &code)
{
    bool valid=false;
    const auto number=code.toInt(&valid);
    record(QString(severity=="error"?"Engine error":"Engine diagnostic")+
           (valid?" "+QString::number(number):QString()));
}

void command(bool success)
{
    record(success?"Command completed":"Command did not complete successfully");
}

void engineStopped(int exitCode)
{
    record("Engine stopped unexpectedly, exit code "+QString::number(exitCode));
    if(folder.isEmpty() || !QDir().mkpath(folder)) return;
    QSaveFile file(folder+"/engine.log");
    const auto data=session().toUtf8();
    if(file.open(QIODevice::WriteOnly) && file.write(data)==data.size()) file.commit();
}

QString lastFailure()
{
    if(folder.isEmpty()) return {};
    auto files=QDir(folder).entryInfoList({"desktop.log","engine.log"},QDir::Files|QDir::NoSymLinks,QDir::Time);
    for(const auto &info:files) {
        QFile file(info.absoluteFilePath());
        if(file.open(QIODevice::ReadOnly) && file.size()>0)
            return info.lastModified().toUTC().toString(Qt::ISODate)+" "+info.baseName()+"\n"+
                   QString::fromUtf8(file.read(8500));
    }
    return {};
}
}
