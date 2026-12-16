#pragma once
// Editor workspace (D-238): one open file. IDE-8: open, edit and save keep the
// encoding, each line's newline, the trailing newline and every untouched
// byte. IDE-6: "in sync" means the bytes are the applied bytes and the session
// still holds the model generation that Apply produced.
// F3 (FIX-085): text the file's encoding cannot store is never serialized
// silently. toBytes names the failure; a failed text is dirty, never in sync,
// and callers refuse to save, preview or write it.
#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Ide {

class DocumentState {
public:
    enum class Encoding { Utf8, Utf8Bom, System, Latin1 };
    static DocumentState fromBytes(const QByteArray &bytes,const QString &path={});
    QString text() const { return initialText; }      // editor text, LF newlines
    // Original encoding and per-line newlines. When the encoding cannot store
    // a character, *failure names it and its line, and the returned bytes are
    // a lossy substitute that must not be written, previewed or hashed as the
    // document's bytes.
    QByteArray toBytes(const QString &text,QString *failure=nullptr) const;
    QString encodingName() const;                     // "UTF-8", "UTF-8 BOM", "System" or "Latin-1"
    QString newlineName() const;                      // "LF", "CRLF" or "Mixed"
    Encoding encoding() const { return enc; }
    // A deliberate conversion chosen by the user (F3). The newline map stays.
    void convertTo(Encoding e) { enc=e; }
    static QByteArray sha256(const QByteArray &bytes);

    QString path;
    quint64 revision=0;
    QByteArray appliedSha256; quint64 appliedGeneration=0;
    QByteArray savedSha256; QDateTime diskStamp;

    bool dirty(const QString &text) const {
        QString failure; const QByteArray b=toBytes(text,&failure);
        return !failure.isEmpty() || sha256(b)!=savedSha256;
    }
    bool inSync(const QString &text,quint64 sessionGeneration) const {
        if(appliedSha256.isEmpty() || sessionGeneration!=appliedGeneration) return false;
        QString failure; const QByteArray b=toBytes(text,&failure);
        return failure.isEmpty() && sha256(b)==appliedSha256;
    }
    // After a successful save of `text`: the saved bytes become the baseline
    // newline map, so later saves keep what this one wrote.
    void markSaved(const QString &text);
private:
    Encoding enc=Encoding::Utf8;
    QVector<QByteArray> endings;      // newline bytes after original line i
    QStringList lines;                // original LF lines, kept only for mixed newlines
    QByteArray majority="\n";
    QString initialText;
    void readNewlines(const QByteArray &body);
    void rememberLines(const QString &text);
    QVector<QByteArray> alignEndings(const QStringList &now) const;
};

}
