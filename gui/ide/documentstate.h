#pragma once
// Editor workspace (D-238): one open file. IDE-8: open, edit and save keep the
// encoding, each line's newline, the trailing newline and every untouched
// byte. IDE-6: "in sync" means the bytes are the applied bytes and the session
// still holds the model generation that Apply produced.
#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QVector>

namespace Ide {

class DocumentState {
public:
    enum class Encoding { Utf8, Utf8Bom, System, Latin1 };
    static DocumentState fromBytes(const QByteArray &bytes,const QString &path={});
    QString text() const { return initialText; }      // editor text, LF newlines
    QByteArray toBytes(const QString &text) const;    // original encoding and per-line newlines
    QString encodingName() const;                     // "UTF-8", "UTF-8 BOM", "System" or "Latin-1"
    QString newlineName() const;                      // "LF", "CRLF" or "Mixed"
    Encoding encoding() const { return enc; }
    static QByteArray sha256(const QByteArray &bytes);

    QString path;
    quint64 revision=0;
    QByteArray appliedSha256; quint64 appliedGeneration=0;
    QByteArray savedSha256; QDateTime diskStamp;

    bool dirty(const QString &text) const { return sha256(toBytes(text))!=savedSha256; }
    bool inSync(const QString &text,quint64 sessionGeneration) const {
        return !appliedSha256.isEmpty() && sessionGeneration==appliedGeneration &&
               sha256(toBytes(text))==appliedSha256;
    }
    // After a successful save of `text`: the saved bytes become the baseline
    // newline map, so later saves keep what this one wrote.
    void markSaved(const QString &text);
private:
    Encoding enc=Encoding::Utf8;
    QVector<QByteArray> endings;      // newline bytes after original line i
    QByteArray majority="\n";
    QString initialText;
    void readNewlines(const QByteArray &body);
};

}
