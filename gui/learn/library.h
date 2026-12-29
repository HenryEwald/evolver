#pragma once
// D-297 Task 38: the user's own tutorials on disk, <folder>/<id>/lesson.json with
// the files each uses beside it. No widget, no engine.
#include "learn/draft.h"
#include "learn/index.h"

namespace Learn {

class Library {
public:
    // `folder` is tutorials/library under the app data folder (Player::practiceRoot
    // + "/library"). It is made at the first save. `bundled` must outlive this.
    explicit Library(const QString &folder, const Index &bundled = Learn::bundled());

    QString folder() const { return folder_; }
    // What Learn shows: see libraryEntries. An unfinished tutorial is left out, with its reason in `problems`.
    QList<Entry> list(QStringList *problems = nullptr) const;
    // The tutorials that list() leaves out because they are not finished, by
    // title, with the first reason: id (the folder's name), path and title are set.
    struct Unfinished { Entry entry; QString reason; };
    QList<Unfinished> unfinished() const;
    // An id made from a title, free in the library and among the bundled ones.
    QString uniqueId(const QString &title) const;

    // Writes the lesson and the files it uses under the lesson's id, all or none.
    // It replaces an earlier save of that id: give a new draft an id from
    // uniqueId first. A bundled tutorial's id is refused. An unfinished draft is
    // saved too. A file that an earlier save used stays in the folder.
    bool save(const Draft &draft, QString *why = nullptr) const;
    // Saves a shared or copied tutorial as a new one. It gets another id when its
    // own is taken, and its undo history starts here.
    bool add(Draft *draft, QString *why = nullptr) const;
    // Moves the tutorial's folder to the recycle bin.
    bool remove(const QString &id, QString *why = nullptr) const;

    std::function<bool(const QString &folder)> trash;   // checks replace it

private:
    bool taken(const QString &id) const;
    QString freeId(const QString &base) const;

    QString folder_;
    const Index &bundled_;
};

} // namespace Learn
