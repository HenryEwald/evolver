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
    // F3 (FIX-085): a forced Latin-1 buffer refuses a character it cannot store.
    {   const QByteArray latin="// caf\xE9\n// \x81\x8D\x8F\nvertices\n";       // bytes undefined in Windows-1252
        auto d=DocumentState::fromBytes(latin);
        u.check(d.toBytes(d.text())==latin,"legacy bytes round-trip ("+d.encodingName()+")");
        QString t=d.text(); t.replace("vertices","vertices Ā");
        QString failure; const QByteArray lossy=d.toBytes(t,&failure);
        u.check(failure.contains("line 3") && failure.contains("U+0100") && failure.contains(d.encodingName()),"the failure names line and character: "+failure);
        u.check(d.toBytes(t).isEmpty(),"without a failure slot an unstorable text has no bytes");
        u.check(d.dirty(t) && !lossy.contains("\xC4\x80"),"unstorable text stays dirty");
        d.appliedSha256=DocumentState::sha256(lossy); d.appliedGeneration=1;
        u.check(!d.inSync(t,1),"the substitute bytes never count as in sync");
        d.convertTo(DocumentState::Encoding::Utf8);
        QString none; const QByteArray utf=d.toBytes(t,&none);
        const auto back=DocumentState::fromBytes(utf);
        u.check(none.isEmpty() && back.encodingName()=="UTF-8" && back.text()==t,"a deliberate UTF-8 conversion reopens to the shown text"); }
    {   QString failure; const auto d=DocumentState::fromBytes("a\n");
        const QString t=QString::fromUtf8("a \xF0\x9F\x98\x80\n");
        u.check(!d.toBytes(t,&failure).isEmpty() && failure.isEmpty(),"UTF-8 stores characters beyond the BMP");
        QString lone=QStringLiteral("a "); lone.append(QChar(0xD800)); lone.append(u'\n');
        d.toBytes(lone,&failure);
        u.check(failure.contains("U+D800"),"an unpaired surrogate is refused: "+failure); }
    // A BOM followed by bytes that are not UTF-8 is legacy text, kept byte for byte.
    {   const QByteArray bad="\xEF\xBB\xBF// caf\xE9\nvertices\n";
        const auto d=DocumentState::fromBytes(bad);
        u.check(d.encodingName()!="UTF-8 BOM" && d.toBytes(d.text())==bad && !d.dirty(d.text()),
                "a malformed BOM file round-trips ("+d.encodingName()+")");
        const auto again=DocumentState::fromBytes(d.toBytes(d.text()+"x 1\n"));
        u.check(again.text()==d.text()+"x 1\n","an edited malformed BOM file reopens to the shown text"); }
    // Inserting above mixed newlines leaves every untouched line's newline alone.
    {   const QByteArray mixed="a\nb\r\nc\nd\r\n";
        auto d=DocumentState::fromBytes(mixed);
        u.check(d.toBytes("top\n"+d.text())=="top\na\nb\r\nc\nd\r\n","a leading insertion keeps each untouched line's newline");
        QString t=d.text(); t.replace("c\n","c\nnew\n");
        u.check(d.toBytes(t)=="a\nb\r\nc\nnew\nd\r\n","a middle insertion takes the majority newline and leaves the rest");
        QString edited=d.text(); edited.replace("b\n","B\n");
        u.check(d.toBytes(edited)=="a\nB\r\nc\nd\r\n","a changed line keeps the newline of the line it replaces");
        QString removed=d.text(); removed.remove(0,2);
        u.check(d.toBytes(removed)=="b\r\nc\nd\r\n","a deleted line leaves the others alone");
        const QString top="top\n"+d.text();
        const QByteArray once=d.toBytes(top);
        d.markSaved(top);
        u.check(!d.dirty(top) && d.toBytes(top)==once && d.toBytes(top+"e\n")==once+"e\n",
                "after a save the written layout is the baseline");
        u.check(DocumentState::fromBytes(once).text()==top,"the saved bytes reopen to the shown text"); }
    {   bool ok=false;
        const auto r=applyEdits("abcdef",{{4,5,"X"},{0,1,"YY"}},&ok);
        u.check(ok && r=="YYbcdXf","edits apply in any order");
        applyEdits("abcdef",{{0,3,"a"},{2,4,"b"}},&ok);
        u.check(!ok,"overlapping edits are refused"); }
}
