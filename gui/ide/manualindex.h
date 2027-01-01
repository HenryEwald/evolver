#pragma once
// Editor workspace (D-238, plan 5.5): topics of the local HTML manual, the
// same doc/*.htm files the engine's help command and install.cpp use. A topic
// is an anchor (<a name> or an id attribute) and the text after it up to the
// next anchor or heading, tags removed, capped at 600 characters.
#include <QHash>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QVector>

namespace Ide {

struct Topic { QString file, anchor, title, text; };

class ManualIndex {
public:
    static ManualIndex load(const QString &docDir);
    // FIX-151: the same index built one file per call, so the GUI can spread
    // the work over event-loop turns. begin() lists the files; loadNext()
    // indexes the next one and returns true once every file is done.
    static ManualIndex begin(const QString &docDir);
    // FIX-496: also the desktop user guide, after the manual, so a word that
    // both know still finds the manual. Its topics have the file name that the
    // control help uses (GuideFile), wherever the guide is installed.
    static constexpr const char *GuideFile="../gui/user-guide.html";
    static ManualIndex loadWithGuide(const QString &docDir);
    // What manual_lookup finds: page#anchor, a page, a keyword, then any
    // anchor or title that contains the text.
    const Topic *lookup(const QString &query) const;
    bool loadNext();
    bool complete() const { return next>=pending.size(); }
    // contexts.csv manual_anchor first, then an anchor of the same name.
    const Topic *find(const QString &keyword) const;
    const Topic *topic(const QString &file,const QString &anchor) const;
    QVector<const Topic *> search(QStringView) const;   // anchor or title contains the text
    int size() const { return int(topics.size()); }
    const QVector<Topic> &all() const { return topics; }   // Task 19: "?" in Go to anything
    QString directory() const { return dir; }
    // D-258 Task 12 (manual_lookup): the topic's whole section as plain text,
    // from its anchor to the next heading after some text, at most `limit`
    // characters. `truncated` says whether the section was longer.
    QString section(const Topic &,int limit,bool *truncated=nullptr) const;
private:
    QString dir, guide;                  // guide: its path from dir, or empty
    QString pathOf(const QString &file) const;
    QVector<Topic> topics;
    QHash<QString,int> byFileAnchor;     // "file#anchor" (lower case) -> topic
    QHash<QString,int> byAnchor;         // first topic of each anchor name
    QStringList pending;                 // files begin() listed, in name order
    int next=0;                          // first file of `pending` not indexed yet
};

}
