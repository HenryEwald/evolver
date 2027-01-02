#include "package.h"
#include "../filehash.h"
#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSet>
#include <QtEndian>

namespace Update {
namespace {
const QByteArray magic("EVOLVER-UPDATE-1\n");
constexpr qint64 largestFile = 512ll * 1024 * 1024, largestIndex = 8ll * 1024 * 1024;

bool fail(QString *error, const QString &text)
{
    if (error) *error = text;
    return false;
}
bool isSha(const QString &text)
{
    static const QRegularExpression sha(R"(^[0-9a-f]{64}\z)");
    return sha.match(text).hasMatch();
}
} // namespace

bool safePath(const QString &path)
{
    if (path.isEmpty() || path.size() > 400) return false;
    static const QRegularExpression bad(R"([\x00-\x1f<>:"|?*\\])");
    static const QRegularExpression device(R"(^(con|prn|aux|nul|com[0-9]|lpt[0-9])(\..*)?\z)", QRegularExpression::CaseInsensitiveOption);
    if (path.contains(bad)) return false;
    const auto parts = path.split('/');
    for (const auto &part : parts)
        if (part.isEmpty() || part.endsWith('.') || part.endsWith(' ') || device.match(part).hasMatch()) return false;
    return parts.first().compare(".update", Qt::CaseInsensitive) != 0;
}

Manifest readManifest(const QString &file, QString *error)
{
    QFile in(file);
    if (!in.open(QIODevice::ReadOnly) || in.size() > largestIndex) {
        fail(error, "Cannot read " + QDir::toNativeSeparators(file) + ".");
        return {};
    }
    Manifest manifest;
    QSet<QString> seen;
    auto text = QString::fromUtf8(in.readAll());
    if (text.startsWith(QChar(0xfeff))) text.remove(0, 1);
    for (const auto &raw : text.split('\n')) {
        const auto line = raw.endsWith('\r') ? raw.chopped(1) : raw;
        if (line.isEmpty()) continue;
        const auto hash = line.left(64);
        const auto path = line.mid(66).replace('\\', '/');
        if (!isSha(hash) || line.mid(64, 2) != "  " || !safePath(path) || seen.contains(path.toLower())) {
            fail(error, QFileInfo(file).fileName() + " has a line that is not valid.");
            return {};
        }
        seen.insert(path.toLower());
        manifest.insert(path, hash);
    }
    if (manifest.isEmpty()) fail(error, QFileInfo(file).fileName() + " is empty.");
    return manifest;
}

bool pack(const QString &stage, const QString &cadStage, const QString &version, const QString &out, QString *error)
{
    QJsonArray files;
    QList<QPair<QString, qint64>> sources;
    const auto add = [&](const QString &root, const char *name, bool cad) {
        QString why;
        auto manifest = readManifest(QDir(root).filePath(name), &why);
        if (manifest.isEmpty()) return fail(error, why);
        manifest.insert(name, fileSha256(QDir(root).filePath(name)));
        for (auto it = manifest.cbegin(); it != manifest.cend(); ++it) {
            const auto source = QDir(root).filePath(it.key());
            qint64 size = 0;
            if (fileSha256(source, &size) != it.value()) return fail(error, it.key() + " does not match its manifest.");
            if (size > largestFile) return fail(error, it.key() + " is too large.");
            files.append(QJsonObject{{"path", it.key()}, {"sha256", it.value()}, {"size", size}, {"cad", cad}});
            sources.append({source, size});
        }
        return true;
    };
    if (!add(stage, mainManifest, false) || (!cadStage.isEmpty() && !add(cadStage, cadManifest, true))) return false;
    // The index precedes the data and names packed sizes, so the data goes to
    // a second file first.
    QFile blobs(out + ".tmp");
    if (!blobs.open(QIODevice::ReadWrite | QIODevice::Truncate)) return fail(error, "Cannot write " + out + ".");
    const auto drop = qScopeGuard([&] { blobs.close(); blobs.remove(); });
    for (int i = 0; i < sources.size(); ++i) {
        QFile in(sources[i].first);
        if (!in.open(QIODevice::ReadOnly)) return fail(error, "Cannot read " + sources[i].first + ".");
        const auto packed = qCompress(in.readAll(), 9);
        if (blobs.write(packed) != packed.size()) return fail(error, "Cannot write " + out + ".");
        auto item = files[i].toObject();
        item["packed"] = packed.size();
        files[i] = item;
    }
    const auto index = QJsonDocument(QJsonObject{{"version", version}, {"files", files}}).toJson(QJsonDocument::Compact);
    QSaveFile save(out);
    if (!save.open(QIODevice::WriteOnly)) return fail(error, "Cannot write " + out + ".");
    const quint32 length = qToBigEndian(quint32(index.size()));
    save.write(magic);
    save.write(reinterpret_cast<const char *>(&length), 4);
    save.write(index);
    blobs.seek(0);
    while (!blobs.atEnd()) {
        const auto chunk = blobs.read(1 << 20);
        if (chunk.isEmpty() || save.write(chunk) != chunk.size()) return fail(error, "Cannot write " + out + ".");
    }
    return save.commit() || fail(error, save.errorString());
}

static bool readIndex(QFile &in, Index *index, QString *error)
{
    const auto bad = [&] { return fail(error, "The update package is not valid."); };
    quint32 length = 0;
    if (in.read(magic.size()) != magic || in.read(reinterpret_cast<char *>(&length), 4) != 4) return bad();
    length = qFromBigEndian(length);
    if (length == 0 || length > largestIndex) return bad();
    const auto bytes = in.read(length);
    const auto root = QJsonDocument::fromJson(bytes).object();
    index->version = root.value("version").toString();
    index->offset = in.pos();
    index->files.clear();
    qint64 end = index->offset;
    QSet<QString> seen;
    for (const auto &value : root.value("files").toArray()) {
        const auto o = value.toObject();
        PackedFile f{o.value("path").toString(), o.value("sha256").toString(), o.value("size").toInteger(-1),
                     o.value("packed").toInteger(-1), o.value("cad").toBool()};
        if (!safePath(f.path) || !isSha(f.sha256) || f.size < 0 || f.size > largestFile || f.packed < 4 ||
            f.packed > largestFile || seen.contains(f.path.toLower())) return bad();
        seen.insert(f.path.toLower());
        end += f.packed;
        index->files << f;
    }
    if (bytes.size() != qsizetype(length) || index->files.isEmpty() || end != in.size()) return bad();
    return true;
}

bool readIndex(const QString &package, Index *index, QString *error)
{
    QFile in(package);
    return in.open(QIODevice::ReadOnly) ? readIndex(in, index, error) : fail(error, "Cannot read the update package.");
}

bool unpack(const QString &package, const QString &target, const QString &version, QString *error,
            const Progress &progress, const std::atomic<bool> *cancel)
{
    QFile in(package);
    if (!in.open(QIODevice::ReadOnly)) return fail(error, "Cannot read the update package.");
    Index index;
    if (!readIndex(in, &index, error)) return false;
    if (index.version != version) return fail(error, "The update package holds version " + index.version + ", not " + version + ".");
    const QDir root(target);
    if (root.exists() && !root.isEmpty()) return fail(error, "The update folder is not empty.");
    Manifest found[2];
    qint64 total = 0, done = 0;
    for (const auto &f : index.files) total += f.packed;
    for (const auto &f : index.files) {
        if (cancel && *cancel) return fail(error, "Cancelled.");
        const auto blob = in.read(f.packed);
        // qUncompress allocates what the first four bytes ask for.
        if (blob.size() != f.packed || qFromBigEndian<quint32>(blob.constData()) != quint32(f.size))
            return fail(error, "The update package is damaged at " + f.path + ".");
        const auto data = qUncompress(blob);
        if (data.size() != f.size ||
            QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()) != f.sha256)
            return fail(error, "The update package is damaged at " + f.path + ".");
        const auto path = root.filePath(f.path);
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile outFile(path);
        if (!outFile.open(QIODevice::WriteOnly | QIODevice::NewOnly) || outFile.write(data) != data.size() || !outFile.flush())
            return fail(error, "Cannot write " + QDir::toNativeSeparators(path) + ": " + outFile.errorString());
        found[f.cad].insert(f.path, f.sha256);
        done += f.packed;
        if (progress) progress(double(done) / total);
    }
    // What was packed is what the release's own manifests list.
    for (int cad = 0; cad < 2; ++cad) {
        if (cad && found[cad].isEmpty()) continue;
        const char *name = cad ? cadManifest : mainManifest;
        if (!found[cad].remove(name) || readManifest(root.filePath(name), nullptr) != found[cad])
            return fail(error, "The update package does not match its manifest.");
    }
    return true;
}

} // namespace Update
