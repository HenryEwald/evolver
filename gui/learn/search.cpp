// D-297 Task 7: Learn search (see search.h).
#include "learn/search.h"

#include "help/controlhelp.h"
#include "ide/manualindex.h"

#include <QMap>
#include <algorithm>

namespace Learn {

namespace {

struct Word { QString stem; int start = 0, length = 0; };
using Words = QList<Word>;
using Vocabulary = QMap<QString, int>;   // stem to how often it occurs

// Joins singular and plural. Both sides pass through it, so a stem need not be a word.
QString stemOf(QString w)
{
    if (w == u"vertices") return "vertex";
    if (w == u"axes") return "axis";
    if (w.size() < 4 || !w.endsWith('s')) return w;
    if (w.endsWith(u"ies") && w.size() > 4) return w.chopped(3) + 'y';
    for (const auto *end : {"sses", "shes", "ches", "xes"})
        if (w.endsWith(QLatin1String(end))) return w.chopped(2);
    if (w.endsWith(u"ss") || w.endsWith(u"us") || w.endsWith(u"is")) return w;
    return w.chopped(1);
}

// Runs of letters and digits. An apostrophe inside a word is dropped ("doesn't").
Words wordsOf(const QString &text)
{
    Words out;
    for (int i = 0, n = int(text.size()); i < n;) {
        if (!text[i].isLetterOrNumber()) { ++i; continue; }
        const int start = i;
        QString w;
        for (; i < n; ++i) {
            if (text[i].isLetterOrNumber()) w += text[i].toLower();
            else if (!((text[i] == u'\'' || text[i] == u'\u2019') && i + 1 < n && text[i + 1].isLetter())) break;
        }
        out << Word{stemOf(w), start, i - start};
    }
    return out;
}

// Fields in rank order: `middle` is tools, skills and group; `low` the summary.
struct Item {
    Match::Kind kind;
    QString id, title, summary;
    Words titleWords, middle, low;
};

constexpr int TitleScore = 100, FirstWordBonus = 10, MiddleScore = 40, LowScore = 20, TitleShareBonus = 10;

struct Term {
    QStringList phrase;              // what was asked, as stems
    QList<QStringList> synonyms;     // each a phrase
};

const QSet<QString> &commonWords()
{
    static const QSet<QString> set = [] {
        QSet<QString> s;
        for (const auto &w : QString("a an the my me i it its this that these is are was be am do does did doing how what "
                                     "when where which why who can could should would will to of in on at by for from with "
                                     "and or if not no doesnt dont wont cant isnt im get gets got keep keeps there so any "
                                     "some about into than then have has use using want need make makes").split(' '))
            s.insert(stemOf(w));
        return s;
    }();
    return set;
}

bool prefixMatches(const QString &stem, const QString &asked) { return asked.size() >= 3 && stem.startsWith(asked); }

// Every word of the phrase in the field, in any order. `spans` gets the matched text.
bool holds(const Words &field, const QStringList &phrase, bool prefix, QList<QPair<int, int>> *spans, bool *first)
{
    QList<QPair<int, int>> found;
    bool atStart = false;
    for (const auto &asked : phrase) {
        bool any = false;
        for (int i = 0; i < field.size(); ++i) {
            const auto &w = field[i];
            const bool exact = w.stem == asked;
            if (!exact && !(prefix && prefixMatches(w.stem, asked))) continue;
            any = true;
            if (!spans) break;
            atStart |= i == 0;
            found << qMakePair(w.start, exact ? w.length : qMin(w.length, int(asked.size())));
        }
        if (!any) return false;
    }
    if (spans) *spans += found;
    if (first) *first = atStart;
    return true;
}

// The words of a synonym next to each other. Apart they seldom mean the same.
bool holdsInOrder(const Words &field, const QStringList &phrase, QList<QPair<int, int>> *spans, bool *first)
{
    const auto at = std::search(field.begin(), field.end(), phrase.begin(), phrase.end(),
                                [](const Word &w, const QString &stem) { return w.stem == stem; });
    if (phrase.isEmpty() || at == field.end()) return false;
    if (spans)
        for (auto w = at; w != at + phrase.size(); ++w) *spans << qMakePair(w->start, w->length);
    if (first) *first = at == field.begin();
    return true;
}

// The share of the field's score the term earns in this field, in percent; 0 for no match.
int quality(const Words &field, const Term &term, QList<QPair<int, int>> *spans = nullptr, bool *first = nullptr)
{
    if (field.isEmpty()) return 0;
    if (holds(field, term.phrase, false, spans, first)) return 100;
    if (holds(field, term.phrase, true, spans, first)) return 90;
    for (const auto &s : term.synonyms)
        if (holdsInOrder(field, s, spans, first)) return 80;
    return 0;
}

// The number of terms found; `match` gets the score and the title spans.
int scoreItem(const Item &item, const QList<Term> &terms, Match *match)
{
    int found = 0;
    for (const auto &term : terms) {
        bool first = false;
        int score = 0;
        if (const int q = quality(item.titleWords, term, &match->titleSpans, &first))
            score = TitleScore * q / 100 + (first ? FirstWordBonus : 0);
        else if (const int m = quality(item.middle, term)) score = MiddleScore * m / 100;
        else if (const int l = quality(item.low, term)) score = LowScore * l / 100;
        found += score > 0;
        match->score += score;
    }
    auto &spans = match->titleSpans;
    std::sort(spans.begin(), spans.end());
    spans.erase(std::unique(spans.begin(), spans.end()), spans.end());
    if (!spans.isEmpty())   // the closer the title is to the question, the better
        match->score += TitleShareBonus * qMin(spans.size(), item.titleWords.size()) / item.titleWords.size();
    return found;
}

void count(Vocabulary &v, const Words &words) { for (const auto &w : words) ++v[w.stem]; }
void count(Vocabulary &v, const QList<Item> &items)
{
    for (const auto &i : items) {
        count(v, i.titleWords);
        count(v, i.middle);
        count(v, i.low);
    }
}

struct Controls { QList<Item> items; Vocabulary words; };

const Controls &controls()
{
    static const Controls all = [] {
        Controls c;
        QSet<QPair<QString, QString>> seen;   // a panel and the ribbon may hold the same control
        for (const auto &e : Help::catalog()) {
            // The Tutorials menu's own entries: the tutorial itself is listed.
            if (e.id.startsWith("global.tutorialOpen.")) continue;
            const auto key = qMakePair(e.title, e.what);
            if (seen.contains(key)) continue;
            seen.insert(key);
            c.items << Item{Match::Control, e.id, e.title, e.shortText, wordsOf(e.title), {}, wordsOf(e.what)};
        }
        count(c.words, c.items);
        return c;
    }();
    return all;
}

QList<Item> tutorials(const Index &index)
{
    QList<Item> items;
    for (const auto &e : index.entries()) {
        QStringList middle{e.group};
        for (const auto &s : e.skills) middle << index.skillText(s);
        for (const auto &t : e.tools)
            if (const auto *control = Help::find(t)) middle << control->title;
        items << Item{Match::Tutorial, e.id, e.title, e.summary, wordsOf(e.title), wordsOf(middle.join(' ')), wordsOf(e.summary)};
    }
    return items;
}

QList<Item> manualPages(const Ide::ManualIndex *manual)
{
    QList<Item> items;
    if (!manual) return items;
    for (const auto &t : manual->all())
        items << Item{Match::Manual, t.file + '#' + t.anchor, t.title, {}, wordsOf(t.title), wordsOf(t.anchor), {}};
    return items;
}

bool known(const Vocabulary &v, const QString &stem)
{
    const auto it = v.lowerBound(stem);
    return it != v.end() && (it.key() == stem || prefixMatches(it.key(), stem));
}

// One letter added, left out or changed, or two neighbours swapped.
bool oneMistake(const QString &a, const QString &b)
{
    const int n = int(qMin(a.size(), b.size()));
    if (qAbs(a.size() - b.size()) > 1) return false;
    int i = 0, j = 0;
    while (i < n && a[i] == b[i]) ++i;
    while (j < n - i && a[a.size() - 1 - j] == b[b.size() - 1 - j]) ++j;
    const auto restA = a.size() - i - j, restB = b.size() - i - j;
    if (restA <= 1 && restB <= 1) return true;
    return restA == 2 && restB == 2 && a[i] == b[i + 1] && a[i + 1] == b[i];
}

// The commonest known word one mistake away; the word itself when there is none.
QString corrected(const QString &stem, const QList<const Vocabulary *> &vocabularies)
{
    if (stem.size() < 5) return stem;
    for (const auto *v : vocabularies)
        if (known(*v, stem)) return stem;
    QString best = stem;
    int often = 0;
    for (const auto *v : vocabularies)
        for (auto it = v->lowerBound(stem.left(1)); it != v->end() && it.key()[0] == stem[0]; ++it)
            if (it.value() > often && oneMistake(stem, it.key())) {
                best = it.key();
                often = it.value();
            }
    return best;
}

QStringList stemsOf(const QString &text)
{
    QStringList list;
    for (const auto &w : wordsOf(text)) list << w.stem;
    return list;
}

// The question as terms: a synonym phrase is one term (when `phrases`), any
// other word but a common one is a term of its own.
QList<Term> termsOf(const QStringList &words, const QList<QList<QStringList>> &synonyms, bool phrases)
{
    QList<Term> terms;
    QStringList skipped;
    for (int i = 0; i < words.size();) {
        Term term;
        for (const auto &group : synonyms)
            for (const auto &phrase : group) {
                if (phrase.size() <= term.phrase.size() || (phrase.size() > 1 && !phrases)
                    || words.mid(i, phrase.size()) != phrase) continue;
                term.phrase = phrase;
                term.synonyms = group;
                term.synonyms.removeAll(phrase);
            }
        if (term.phrase.isEmpty()) {
            if (commonWords().contains(words[i])) {
                skipped << words[i++];
                continue;
            }
            term.phrase = {words[i]};
        }
        i += int(term.phrase.size());
        if (std::none_of(terms.begin(), terms.end(), [&](const Term &t) { return t.phrase == term.phrase; })) terms << term;
    }
    if (terms.isEmpty())   // only common words: use them
        for (const auto &w : std::as_const(skipped)) terms << Term{{w}, {}};
    return terms;
}

} // namespace

QList<Match> search(const QString &text, const Index &index, int limit, const Ide::ManualIndex *manual,
                    const std::function<bool(const Match &)> &keep)
{
    auto words = stemsOf(text.left(500));   // a pasted page is not a question
    if (words.isEmpty() || limit <= 0) return {};

    const auto lessons = tutorials(index);
    const auto pages = manualPages(manual);
    QList<QList<QStringList>> synonyms;
    Vocabulary other;
    count(other, lessons);
    count(other, pages);
    for (const auto &w : commonWords()) ++other[w];
    for (const auto &group : index.synonyms()) {
        QList<QStringList> phrases;
        for (const auto &phrase : group) {
            phrases << stemsOf(phrase);
            for (const auto &w : std::as_const(phrases.last())) ++other[w];
        }
        synonyms << phrases;
    }
    for (auto &w : words) w = corrected(w, {&controls().words, &other});

    // Two thirds of the terms, else half of them, else half of the single words.
    struct Pass { bool phrases; int numerator, denominator; };
    for (const Pass pass : {Pass{true, 2, 3}, Pass{true, 1, 2}, Pass{false, 1, 2}}) {
        const auto terms = termsOf(words, synonyms, pass.phrases);
        const int needed = int(terms.size() * pass.numerator + pass.denominator - 1) / pass.denominator;
        QList<Match> out;
        for (const auto *items : {&lessons, &controls().items, &pages})
            for (const auto &item : *items) {
                Match m{item.kind, item.id, item.title, item.summary, 0, {}, {}};
                if (scoreItem(item, terms, &m) >= needed && (!keep || keep(m))) out << m;
            }
        if (out.isEmpty()) continue;
        std::stable_sort(out.begin(), out.end(), [](const Match &a, const Match &b) {
            return a.kind != b.kind ? a.kind < b.kind : a.score > b.score;
        });
        if (out.size() > limit) out.resize(limit);
        for (auto &m : out) {
            if (m.kind == Match::Manual) {
                const auto *topic = manual->topic(m.id.section('#', 0, 0), m.id.section('#', 1));
                if (topic) m.summary = topic->text.size() > 160 ? topic->text.left(159).trimmed() + u'\u2026' : topic->text;
            }
            const auto shown = wordsOf(m.summary);
            for (const auto &term : terms) quality(shown, term, &m.summarySpans);
            std::sort(m.summarySpans.begin(), m.summarySpans.end());
        }
        return out;
    }
    return {};
}

} // namespace Learn
