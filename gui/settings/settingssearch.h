#pragma once
// D-275: settings search (plan Task 7). Words match the start of a word in
// a row's title, summary, keywords, category title or choice labels; the
// tokens @modified, @engine and @restart filter.
#include "settings/settingspec.h"
#include <QJsonObject>
#include <QList>
#include <QPair>

class SettingsStore;

namespace Settings {

struct Match {
    const Spec *spec=nullptr;
    int score=0;
    QList<QPair<int,int>> titleSpans,summarySpans;   // (start, length) of matched text
};

// Best first; ties keep registry order. engineState is the engine's
// stateValues object; an Engine row is modified when its value there
// differs from the row's default.
QList<Match> search(const QString &query,const SettingsStore &store,const QJsonObject &engineState);

} // namespace Settings

class QColor;

namespace Settings {

// Rich text for a QLabel: `text` escaped with toHtmlEscaped, each span
// (merged where they overlap) wrapped in a span with the given colours.
QString highlightHtml(const QString &text,QList<QPair<int,int>> spans,const QColor &background,const QColor &foreground);

} // namespace Settings

class QUrl;

namespace Settings {

// Task 30: an `evolver-settings:<key>` or `evolver-settings:@<category>`
// link. Valid only when the key or category is in the registry; the
// scheme is never registered with the operating system.
struct Link {
    QString key,category;       // exactly one is set when valid
    bool valid() const { return !key.isEmpty() || !category.isEmpty(); }
};
Link parseLink(const QUrl &url);
Link parseLink(const QString &text);

} // namespace Settings
