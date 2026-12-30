#pragma once
// D-297 Task 7: Learn search over tutorials, help catalog controls and the
// manual. Pure logic: no widget, no engine.
#include "learn/index.h"

#include <QPair>

#include <functional>

namespace Ide { class ManualIndex; }

namespace Learn {

struct Match {
    enum Kind { Tutorial, Control, Manual } kind = Tutorial;
    QString id, title, summary;   // id: lesson id, help catalog id, or "file.htm#anchor"
    int score = 0;
    QList<QPair<int, int>> titleSpans, summarySpans;   // (start, length) of matched text
};

// Tutorials first, then controls, then manual pages; best first in each kind.
// Plural forms, the index's synonyms and one typing mistake are allowed for.
// Common words ("how do I") are ignored, and a long question may miss some
// words. Without `manual` there are no manual pages. `keep` decides by kind and
// id, before the limit and before a question counts as answered.
QList<Match> search(const QString &text, const Index &index, int limit, const Ide::ManualIndex *manual = nullptr,
                    const std::function<bool(const Match &)> &keep = {});

} // namespace Learn
