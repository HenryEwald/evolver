// Editor workspace Task 6: byte-exact files (D-238, IDE-6, IDE-8).
#include "unit.h"
#include "ide/documentstate.h"
#include "ide/textedit.h"

#include <QDir>
#include <QFile>

using namespace Ide;

UNIT_SUITE(documentstate)
{
    const QDir fe(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe"));
    int files=0; QStringList bad;
    for(const auto &name:fe.entryList({"*.fe","*.cmd"},QDir::Files)) {
        QFile f(fe.filePath(name)); if(!f.open(QIODevice::ReadOnly)) { bad<<name; continue; }
        const QByteArray bytes=f.readAll(); ++files;
        const auto d=DocumentState::fromBytes(bytes,f.fileName());
        if(d.toBytes(d.text())!=bytes || d.dirty(d.text())) bad<<name;
    }
    u.check(files>70 && bad.isEmpty(),QString("every fe/*.fe and fe/*.cmd round-trips byte for byte (%1 files; failed: %2)")
            .arg(files).arg(bad.join(", ")));

    {   const QByteArray crlf="a 1\r\nb 2\r\nc 3\r\n";
        auto d=DocumentState::fromBytes(crlf);
        u.check(d.text()=="a 1\nb 2\nc 3\n" && d.newlineName()=="CRLF","CRLF reads as LF text");
        QString t=d.text(); t.replace("b 2","b 22");
        u.check(d.toBytes(t)=="a 1\r\nb 22\r\nc 3\r\n" && d.dirty(t),"an edit keeps CRLF and marks the file dirty");
        t.append("d 4\n");
        u.check(d.toBytes(t)=="a 1\r\nb 22\r\nc 3\r\nd 4\r\n","a new line takes the majority newline"); }
    {   const QByteArray mixed="a\nb\r\nc\n";
        const auto d=DocumentState::fromBytes(mixed);
        u.check(d.newlineName()=="Mixed" && d.toBytes(d.text())==mixed,"mixed newlines are kept per line"); }
    {   const QByteArray none="x 1\ny 2";
        const auto d=DocumentState::fromBytes(none);
        QString t=d.text(); t.replace("y 2","y 3");
        u.check(d.toBytes(t)=="x 1\ny 3","a file without a trailing newline stays without one"); }
    {   const QByteArray latin="// caf\xE9\nvertices\n";
        const auto d=DocumentState::fromBytes(latin);
        u.check((d.encodingName()=="System" || d.encodingName()=="Latin-1") && d.toBytes(d.text())==latin,
                "a Latin-1 comment byte survives ("+d.encodingName()+")"); }
    {   const QByteArray bom="\xEF\xBB\xBFvertices\n";
        const auto d=DocumentState::fromBytes(bom);
        u.check(d.encodingName()=="UTF-8 BOM" && d.text()=="vertices\n" && d.toBytes(d.text())==bom,"a BOM is kept"); }
    {   const QByteArray bytes="p 1\n";
        auto d=DocumentState::fromBytes(bytes);
        u.check(!d.inSync(d.text(),3),"never applied: not in sync");
        d.appliedSha256=DocumentState::sha256(bytes); d.appliedGeneration=3;
        u.check(d.inSync(d.text(),3),"applied bytes and generation: in sync");
        u.check(!d.inSync(d.text(),4),"another model generation: not in sync");
        u.check(!d.inSync("p 2\n",3),"changed text: not in sync");
        d.markSaved("p 2\n");
        u.check(!d.dirty("p 2\n") && d.dirty(d.text()),"markSaved moves the saved baseline"); }
    {   bool ok=false;
        const auto r=applyEdits("abcdef",{{4,5,"X"},{0,1,"YY"}},&ok);
        u.check(ok && r=="YYbcdXf","edits apply in any order");
        applyEdits("abcdef",{{0,3,"a"},{2,4,"b"}},&ok);
        u.check(!ok,"overlapping edits are refused"); }
}
