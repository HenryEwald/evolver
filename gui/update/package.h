#pragma once
// D-314: the update package. One file holds a whole release: a JSON index and
// every staged file, compressed by itself. The program that reads packages
// also writes them (evolver-gui.exe --pack-update), so there is one format and
// no archive library. No window and no network here.
#include <QByteArray>
#include <QList>
#include <QMap>
#include <QString>
#include <atomic>
#include <functional>

namespace Update {

constexpr char mainManifest[] = "MANIFEST.sha256";
constexpr char cadManifest[] = "MANIFEST-cad.sha256";

// Relative path with '/' -> lower-case SHA-256, in path order.
using Manifest = QMap<QString, QString>;

// True for a relative path of ordinary names that stays below its root and is
// not the updater's own .update folder.
bool safePath(const QString &path);
// A stage.ps1 manifest. Empty, with a reason, when a line is not valid.
Manifest readManifest(const QString &file, QString *error);

struct PackedFile {
    QString path, sha256;
    qint64 size = 0, packed = 0;
    bool cad = false;
};
struct Index {
    QString version;              // the release tag's version, e.g. 2.70a-beta.6
    QList<PackedFile> files;
    qint64 offset = 0;            // of the first file's bytes
};

using Progress = std::function<void(double)>;   // 0 to 1

// Packs a stage directory, and the CAD component's when given. Every file must
// match its manifest.
bool pack(const QString &stage, const QString &cadStage, const QString &version, const QString &out, QString *error);
bool readIndex(const QString &package, Index *index, QString *error);
// Unpacks into an empty or missing directory; each file is checked against the
// index and the index against the manifest inside.
bool unpack(const QString &package, const QString &target, const QString &version, QString *error,
            const Progress &progress = {}, const std::atomic<bool> *cancel = nullptr);

} // namespace Update
