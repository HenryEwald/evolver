// Editor workspace (D-238, IDE-8): byte-exact files. See documentstate.h.
#include "ide/documentstate.h"

#include <QCryptographicHash>
#include <QStringDecoder>
#include <QStringEncoder>

namespace Ide {
namespace {
const QByteArray bom("\xEF\xBB\xBF",3);

// Strict UTF-8 (no overlongs, no surrogates, at most U+10FFFF).
bool validUtf8(const QByteArray &b)
{
    const auto *p=reinterpret_cast<const unsigned char *>(b.constData());
    const qsizetype n=b.size();
    for(qsizetype i=0;i<n;) {
        const unsigned c=p[i];
        int extra=c<0x80?0:(c>>5)==0x6?1:(c>>4)==0xE?2:(c>>3)==0x1E?3:-1;
        if(extra<0 || i+extra>=n) return false;
        unsigned cp=extra==0?c:extra==1?(c&0x1F):extra==2?(c&0x0F):(c&0x07);
        for(int k=1;k<=extra;++k) { if((p[i+k]&0xC0)!=0x80) return false; cp=(cp<<6)|(p[i+k]&0x3F); }
        if((extra==1 && cp<0x80) || (extra==2 && (cp<0x800 || (cp>=0xD800 && cp<=0xDFFF))) ||
           (extra==3 && (cp<0x10000 || cp>0x10FFFF))) return false;
        i+=extra+1;
    }
    return true;
}

QString decode(const QByteArray &body,DocumentState::Encoding enc)
{
    if(enc==DocumentState::Encoding::System) { QStringDecoder d(QStringDecoder::System); return d(body); }
    if(enc==DocumentState::Encoding::Latin1) { QStringDecoder d(QStringDecoder::Latin1); return d(body); }
    QStringDecoder d(QStringDecoder::Utf8); return d(body);
}
QByteArray encode(const QString &text,DocumentState::Encoding enc)
{
    if(enc==DocumentState::Encoding::System) { QStringEncoder e(QStringEncoder::System); return e(text); }
    if(enc==DocumentState::Encoding::Latin1) { QStringEncoder e(QStringEncoder::Latin1); return e(text); }
    QStringEncoder e(QStringEncoder::Utf8); return e(text);
}
}

QByteArray DocumentState::sha256(const QByteArray &bytes)
{
    return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256);
}

void DocumentState::readNewlines(const QByteArray &body)
{
    endings.clear(); int lf=0,crlf=0;
    for(qsizetype i=0;i<body.size();++i) if(body[i]=='\n') {
        const bool cr=i>0 && body[i-1]=='\r';
        endings.append(cr?QByteArray("\r\n"):QByteArray("\n")); cr?++crlf:++lf;
    }
    majority=crlf>lf?QByteArray("\r\n"):QByteArray("\n");
}

DocumentState DocumentState::fromBytes(const QByteArray &bytes,const QString &path)
{
    DocumentState d; d.path=path;
    QByteArray body=bytes;
    if(body.startsWith(bom)) { d.enc=Encoding::Utf8Bom; body.remove(0,3); }
    else {
        d.enc=Encoding::Utf8;
        // Not UTF-8: the local 8-bit codepage when it reproduces the bytes
        // (it may itself be UTF-8 on Windows), otherwise Latin-1, which
        // always does.
        if(!validUtf8(body)) d.enc=encode(decode(body,Encoding::System),Encoding::System)==body?
                                   Encoding::System:Encoding::Latin1;
    }
    d.readNewlines(body);
    QString text=decode(body,d.enc);
    // Strip the \r of each CRLF; the editor works in LF and toBytes restores it.
    QString lf; lf.reserve(text.size());
    for(qsizetype i=0;i<text.size();++i) {
        if(text[i]==u'\r' && i+1<text.size() && text[i+1]==u'\n') continue;
        lf.append(text[i]);
    }
    d.initialText=lf;
    d.savedSha256=sha256(bytes);
    return d;
}

QByteArray DocumentState::toBytes(const QString &text) const
{
    // One encoder for the whole text: each line is complete, so no state
    // carries over between lines.
    QStringEncoder e(enc==Encoding::System?QStringEncoder::System:
                     enc==Encoding::Latin1?QStringEncoder::Latin1:QStringEncoder::Utf8);
    QByteArray out; if(enc==Encoding::Utf8Bom) out=bom;
    out.reserve(out.size()+text.size()+text.size()/16+16);
    const QStringView all(text);
    qsizetype start=0;
    for(qsizetype i=0;;++i) {
        const qsizetype nl=all.indexOf(u'\n',start);
        out+=QByteArray(e.encode(all.mid(start,(nl<0?all.size():nl)-start)));
        if(nl<0) break;
        out+=i<endings.size()?endings[i]:majority;
        start=nl+1;
    }
    return out;
}

void DocumentState::markSaved(const QString &text)
{
    const QByteArray bytes=toBytes(text);
    QByteArray body=bytes; if(enc==Encoding::Utf8Bom) body.remove(0,3);
    readNewlines(body);
    savedSha256=sha256(bytes);
}

QString DocumentState::encodingName() const
{
    return enc==Encoding::Utf8?QStringLiteral("UTF-8"):enc==Encoding::Utf8Bom?QStringLiteral("UTF-8 BOM"):
           enc==Encoding::System?QStringLiteral("System"):QStringLiteral("Latin-1");
}

QString DocumentState::newlineName() const
{
    bool cr=false,lf=false;
    for(const auto &e:endings) (e.size()==2?cr:lf)=true;
    if(cr && lf) return QStringLiteral("Mixed");
    return cr?QStringLiteral("CRLF"):QStringLiteral("LF");
}

}
