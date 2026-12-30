#pragma once
// D-297 Task 39: the maker's unsaved work, kept for a crash. Each window writes
// one file of its own under <root>/maker and holds a lock on it; a file whose
// lock is free was left by a window that did not close. No widget, no engine.
#include "learn/draft.h"

#include <QDateTime>
#include <QLockFile>
#include <memory>

namespace Learn {

class Autosave {
public:
    explicit Autosave(const QString &root) : folder_(root + "/maker") {}

    // `savedId` is the library tutorial being edited, empty for a new one.
    bool write(const Draft &draft, const QString &savedId, QString *why = nullptr);
    void remove();             // nothing unsaved is left
    QString file() const { return file_; }

    struct Left {
        QString file, title;
        QDateTime savedAt;     // UTC
    };
    // What windows that did not close left behind, newest first.
    QList<Left> left() const;
    // Loads one of these into a draft, as a change that is not saved.
    static bool read(const QString &file, Draft *draft, QString *savedId, QString *why = nullptr);
    static bool discard(const QString &file);

private:
    QString folder_, file_;
    std::unique_ptr<QLockFile> lock_;
};

} // namespace Learn
