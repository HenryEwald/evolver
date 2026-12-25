// gui/tests/test_atomicwrite.cpp
// FIX-071, FIX-152: a save meets another program that has the file open.
#include "unit.h"
#include "atomicwrite.h"
#include "mcp/runstore.h"
#include "research/project.h"
#include <QDir>
#include <QTemporaryDir>
#include <thread>
#ifdef Q_OS_WIN
#include <windows.h>

namespace {
QByteArray bytesOf(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray(); }

// Opens the file as a virus scanner or indexer does, without letting others
// delete or rename it, and lets go after `ms`, or in release() when ms is 0.
class Reader {
public:
    Reader(const QString &path,int ms)
        : handle(CreateFileW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(path).utf16()),
                             GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr))
    {
        held=handle!=INVALID_HANDLE_VALUE;
        if(held && ms) worker=std::thread([this,ms] { Sleep(ms); CloseHandle(handle); });
    }
    ~Reader() { if(worker.joinable()) worker.join(); }
    void release() { CloseHandle(handle); }
    bool held=false;
private:
    HANDLE handle;
    std::thread worker;
};
}

UNIT_SUITE(atomicWriteBusy)
{
    QTemporaryDir temp;
    const QDir dir(temp.path());
    const QString path=dir.filePath(QStringLiteral("save-\u03bb.evw"));
    QString why;
    u.check(AtomicWrite::replace(path,"original",&why),"first save: "+why);
    {
        Reader reader(path,150);
        const bool saved=AtomicWrite::replace(path,"second",&why);
        u.check(reader.held && saved && why.isEmpty(),"a save waits for a program that reads the file for 150 ms and reports no problem: "+why);
    }
    u.check(bytesOf(path)=="second","the new bytes are in the file");
    {
        Reader reader(path,1500);
        QElapsedTimer clock;
        clock.start();
        const bool saved=AtomicWrite::replace(path,"third",&why);
        u.check(reader.held && !saved && why.contains("commit"),"a file that stays open is refused with the reason: "+why);
        u.check(clock.elapsed()<1450,QString("the refusal comes while the file is still open, after %1 ms").arg(clock.elapsed()));
    }
    u.check(bytesOf(path)=="second" && dir.entryList(QDir::Files).size()==1,"a refused save keeps the old bytes and leaves no other file");
    {
        // The first rename is refused. During the second try the program
        // stores its own version and lets go, so the rename would succeed.
        Reader reader(path,0);
        int tries=0;
        const bool saved=AtomicWrite::replace(path,"fourth",&why,[&](QSaveFile &file,const QByteArray &data) {
            if(++tries==2) {
                reader.release();
                QFile theirs(path);
                if(theirs.open(QIODevice::WriteOnly)) theirs.write("theirs, longer");
            }
            return file.write(data);
        });
        u.check(tries==2 && reader.held && !saved && why.contains("changed"),"a file that the other program changed is not replaced: "+why);
    }
    u.check(bytesOf(path)=="theirs, longer","the other program's version stays");
    int writes=0;
    u.check(!AtomicWrite::replace(path,"short",&why,[&writes](QSaveFile &file,const QByteArray &data) { ++writes; return file.write(data.left(2)); }) &&
            writes==1,"an incomplete write is not tried again");

    // FIX-442: a pair is replaced with the same patience, and whole or not at all.
    const QString first=dir.filePath("pair.csv"),second=first+".json";
    auto pair=[&](const QByteArray &bytes) { why.clear(); return AtomicWrite::replaceTogether({{first,bytes},{second,bytes+"-record"}},true,&why); };
    u.check(pair("one"),"write a pair: "+why);
    for(const auto &busy:{first,second}) {
        Reader reader(busy,150);
        const bool saved=pair("two");
        u.check(reader.held && saved && bytesOf(first)=="two" && bytesOf(second)=="two-record","a pair waits for a program that reads one of its files: "+why);
        u.check(pair("one"),"write it again: "+why);
    }
    const auto files=dir.entryList(QDir::Files);
    {
        Reader reader(second,1500);
        u.check(reader.held && !pair("three"),"a pair with a file that stays open is refused: "+why);
        u.check(bytesOf(first)=="one" && bytesOf(second)=="one-record" && dir.entryList(QDir::Files)==files,"the refused pair is unchanged and leaves no other file");
    }
    {
        dir.mkdir("project");
        Mcp::RunStore store(dir.filePath("project"));
        QString folder;
        const auto run=store.create("replay_cli",&folder);
        u.check(store.writeArtifact(run,"note.json","one"),"write a run file: "+store.error());
        Reader reader(store.artifactPath(run,"note.json"),150);
        const bool saved=store.writeArtifact(run,"note.json","two",true);
        u.check(reader.held && saved && bytesOf(store.artifactPath(run,"note.json"))=="two","a run file save waits too: "+store.error());
    }

    const QByteArray manifest="{\"kind\":\"evolver-research-project\",\"format_version\":1,\"id\":\"t\",\"targets\":"
        "[{\"id\":\"T\",\"gate\":{\"kind\":\"abs\"},\"trace\":{\"approved_by\":\"someone\"}}]}";
    const QString project=dir.filePath("research.json");
    u.check(AtomicWrite::replace(project,manifest,&why),"write a research project: "+why);
    auto loaded=Research::loadProject(temp.path(),&why);
    u.check(loaded.has_value(),"load it: "+why);
    if(!loaded) return;
    loaded->targets[0].trace.remove("approved_by");
    {
        Reader reader(project,150);
        const bool saved=Research::saveProject(*loaded,&why);
        u.check(reader.held && saved,"a research project save waits too: "+why);
    }
    loaded=Research::loadProject(temp.path(),&why);
    u.check(loaded && !loaded->targets[0].trace.contains("approved_by"),"the approval is gone from the file");
}
#endif
