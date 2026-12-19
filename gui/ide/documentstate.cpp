// Editor workspace (D-238, IDE-8): byte-exact files. See documentstate.h.
#include "ide/documentstate.h"

#include <QCryptographicHash>
#include <QStringDecoder>
#include <QStringEncoder>

#include <algorithm>
#include <vector>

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
QByteArray encode(QStringView text,DocumentState::Encoding enc)
{
    if(enc==DocumentState::Encoding::System) { QStringEncoder e(QStringEncoder::System); return e(text); }
    if(enc==DocumentState::Encoding::Latin1) { QStringEncoder e(QStringEncoder::Latin1); return e(text); }
    QStringEncoder e(QStringEncoder::Utf8); return e(text);
}

// The first character of `line` the encoding cannot store, or -1. Checked
// directly, not through encoder error flags, so no substitution passes.
qsizetype unstorable(QStringView line,DocumentState::Encoding enc)
{
    using E=DocumentState::Encoding;
    if(enc==E::Latin1) {
        for(qsizetype i=0;i<line.size();++i) if(line[i].unicode()>0xFF) return i;
        return -1;
    }
    // Every encoding: an unpaired surrogate has no byte form.
    for(qsizetype i=0;i<line.size();++i) {
        const QChar c=line[i];
        if(c.isHighSurrogate() && i+1<line.size() && line[i+1].isLowSurrogate()) { ++i; continue; }
        if(c.isSurrogate()) return i;
    }
    if(enc!=E::System) return -1;
    if(decode(encode(line,enc),enc)==line) return -1;
    for(qsizetype i=0;i<line.size();++i) {
        const qsizetype n=line[i].isHighSurrogate() && i+1<line.size()?2:1;
        const QStringView c=line.mid(i,n);
        if(decode(encode(c,enc),enc)!=c) return i;
        i+=n-1;
    }
    return 0;
}

QString describe(QStringView line,qsizetype at,int lineNumber,const QString &encoding)
{
    const bool pair=line[at].isHighSurrogate() && at+1<line.size() && line[at+1].isLowSurrogate();
    const char32_t cp=pair?QChar::surrogateToUcs4(line[at],line[at+1]):char32_t(line[at].unicode());
    const QString shown=line[at].isSurrogate() && !pair?QString():
                        QStringLiteral(" “")+QString::fromUcs4(&cp,1)+QStringLiteral("”");
    return QStringLiteral("line %1 has U+%2%3, which the file's %4 encoding cannot store")
        .arg(lineNumber).arg(QString::number(uint(cp),16).toUpper().rightJustified(4,QLatin1Char('0')),shown,encoding);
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

// Mixed newlines only: the line texts that own each ending, so an edit above
// an untouched line cannot move a newline onto it (F3).
void DocumentState::rememberLines(const QString &text)
{
    lines.clear();
    if(newlineName()==QStringLiteral("Mixed")) lines=text.split(u'\n');
}

// Insertion policy (F3): an untouched line keeps its own newline; a changed
// line keeps the newline of the old line it replaces, in order within one
// changed block; an inserted line takes the file's majority newline. Lines
// are matched by a longest common subsequence after the shared head and tail;
// a very large changed block falls back to replacing in order.
QVector<QByteArray> DocumentState::alignEndings(const QStringList &now) const
{
    const qsizetype n=lines.size(), m=now.size();
    auto oldEnding=[&](qsizetype i) { return i<endings.size()?endings[i]:majority; };
    QVector<QByteArray> out(qMax<qsizetype>(m-1,0),majority);
    auto put=[&](qsizetype j,qsizetype i) { if(j<out.size()) out[j]=oldEnding(i); };
    qsizetype head=0; while(head<n && head<m && lines[head]==now[head]) { put(head,head); ++head; }
    qsizetype tail=0;
    while(tail<n-head && tail<m-head && lines[n-1-tail]==now[m-1-tail]) { put(m-1-tail,n-1-tail); ++tail; }
    const qsizetype a=n-head-tail, b=m-head-tail;
    // Pairs of matched lines inside the changed block, then gaps between them.
    std::vector<std::pair<qsizetype,qsizetype>> match;
    if(a>0 && b>0 && double(a)*double(b)<=1.0e6) {
        std::vector<std::vector<int>> L(a+1,std::vector<int>(b+1,0));
        for(qsizetype i=a-1;i>=0;--i) for(qsizetype j=b-1;j>=0;--j)
            L[i][j]=lines[head+i]==now[head+j]?L[i+1][j+1]+1:std::max(L[i+1][j],L[i][j+1]);
        for(qsizetype i=0,j=0;i<a && j<b;) {
            if(lines[head+i]==now[head+j]) { match.push_back({i,j}); ++i; ++j; }
            else if(L[i+1][j]>=L[i][j+1]) ++i; else ++j;
        }
    }
    match.push_back({a,b});
    qsizetype pi=0,pj=0;
    for(const auto &[mi,mj]:match) {
        for(qsizetype k=0;k<mj-pj;++k) if(k<mi-pi) put(head+pj+k,head+pi+k);
        if(mi<a) put(head+mj,head+mi);
        pi=mi+1; pj=mj+1;
    }
    return out;
}

DocumentState DocumentState::fromBytes(const QByteArray &bytes,const QString &path)
{
    DocumentState d; d.path=path;
    QByteArray body=bytes;
    // A BOM is UTF-8 only when the rest is: otherwise the whole file, BOM
    // bytes included, is legacy text that must survive byte for byte (F3).
    if(body.startsWith(bom) && validUtf8(body.mid(3))) { d.enc=Encoding::Utf8Bom; body.remove(0,3); }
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
    d.rememberLines(lf);
    d.savedSha256=sha256(bytes);
    return d;
}

QByteArray DocumentState::toBytes(const QString &text,QString *failure) const
{
    if(failure) failure->clear();
    const bool mixed=!lines.isEmpty();
    const QVector<QByteArray> aligned=mixed?alignEndings(text.split(u'\n')):QVector<QByteArray>();
    // One encoder for the whole text: each line is complete, so no state
    // carries over between lines.
    QStringEncoder e(enc==Encoding::System?QStringEncoder::System:
                     enc==Encoding::Latin1?QStringEncoder::Latin1:QStringEncoder::Utf8);
    QByteArray out; if(enc==Encoding::Utf8Bom) out=bom;
    out.reserve(out.size()+text.size()+text.size()/16+16);
    const QStringView all(text);
    qsizetype start=0;
    bool failed=false;
    for(qsizetype i=0;;++i) {
        const qsizetype nl=all.indexOf(u'\n',start);
        const QStringView line=all.mid(start,(nl<0?all.size():nl)-start);
        if(!failed) {
            const qsizetype bad=unstorable(line,enc);
            if(bad>=0) { failed=true; if(failure) *failure=describe(line,bad,int(i+1),encodingName()); }
        }
        out+=QByteArray(e.encode(line));
        if(nl<0) break;
        out+=mixed?aligned.value(i,majority):i<endings.size()?endings[i]:majority;
        start=nl+1;
    }
    if(failed && !failure) return {};
    return out;
}

void DocumentState::markSaved(const QString &text)
{
    const QByteArray bytes=toBytes(text);
    QByteArray body=bytes; if(enc==Encoding::Utf8Bom) body.remove(0,3);
    readNewlines(body);
    rememberLines(text);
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
