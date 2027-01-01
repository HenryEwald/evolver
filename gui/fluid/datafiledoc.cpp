// gui/fluid/datafiledoc.cpp
#include "datafiledoc.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cctype>
#include <functional>

namespace Fluid {
namespace {
struct Line {
    int begin = 0;
    int end = 0;          // after the line break
    int contentEnd = 0;   // before \r\n or \n
};

QVector<Line> linesOf(const QByteArray &text)
{
    QVector<Line> result;
    int begin = 0;
    while (begin < text.size()) {
        const int newline = text.indexOf('\n', begin);
        Line line;
        line.begin = begin;
        line.end = newline < 0 ? int(text.size()) : newline + 1;
        int content = newline < 0 ? int(text.size()) : newline;
        if (content > begin && text[content - 1] == '\r')
            --content;
        line.contentEnd = content;
        result << line;
        begin = line.end;
    }
    return result;
}

QByteArray contentOf(const QByteArray &text, const Line &line)
{
    return text.mid(line.begin, line.contentEnd - line.begin);
}

QByteArray withoutComment(const QByteArray &line)
{
    const int at = line.indexOf("//");
    return (at < 0 ? line : line.left(at)).trimmed();
}

std::optional<Section> keywordOf(const QByteArray &content)
{
    QByteArray word = content.toLower();
    while (true) {
        const int lineComment = word.indexOf("//");
        const int blockComment = word.indexOf("/*");
        if (lineComment >= 0 && (blockComment < 0 || lineComment < blockComment)) {
            word.truncate(lineComment);
            break;
        }
        if (blockComment < 0)
            break;
        const int end = word.indexOf("*/", blockComment + 2);
        if (end < 0)
            return std::nullopt;
        word.replace(blockComment, end + 2 - blockComment, " ");
    }
    word = word.trimmed();
    if (word == "vertices")
        return Section::Vertices;
    if (word == "edges")
        return Section::Edges;
    if (word == "faces" || word == "facets")
        return Section::Faces;
    if (word == "bodies")
        return Section::Bodies;
    if (word == "read")
        return Section::Read;
    return std::nullopt;
}

struct Token {
    int begin = 0;
    int end = 0;
    QByteArray text;
};

QVector<Token> tokensOf(const QByteArray &line)
{
    QVector<Token> result;
    const int comment = line.indexOf("//");
    const int limit = comment < 0 ? int(line.size()) : comment;
    int i = 0;
    while (i < limit) {
        while (i < limit && std::isspace(uchar(line[i])))
            ++i;
        if (i >= limit)
            break;
        int j = i;
        while (j < limit && !std::isspace(uchar(line[j])))
            ++j;
        result << Token{i, j, line.mid(i, j - i)};
        i = j;
    }
    return result;
}

enum class IdKind { Vertex, Edge, Face, Body, Constraint, Boundary };

// Calls `visit` for every id or reference in one datafile line and returns
// the line with each visited number replaced by visit's result (sign kept).
QByteArray mapIds(const QByteArray &line, Section section, const std::function<qint64(IdKind, qint64)> &visit)
{
    const QVector<Token> list = tokensOf(line);
    if (list.isEmpty())
        return line;
    QVector<QPair<int, qint64>> replace;
    auto take = [&](int index, IdKind kind) {
        if (index >= list.size())
            return false;
        bool ok = false;
        const qint64 v = list[index].text.toLongLong(&ok);
        if (!ok)
            return false;
        const qint64 sign = v < 0 ? -1 : 1;
        replace << qMakePair(index, sign * visit(kind, sign * v));
        return true;
    };
    auto lists = [&](int from) {
        for (int i = from; i < list.size(); ++i) {
            const QByteArray word = list[i].text.toLower();
            if (word == "constraint" || word == "constraints") {
                int j = i + 1;
                while (take(j, IdKind::Constraint))
                    ++j;
                i = j - 1;
            } else if (word == "boundary") {
                if (take(i + 1, IdKind::Boundary))
                    ++i;
            }
        }
    };
    switch (section) {
    case Section::Header: {
        const QByteArray word = list[0].text.toLower();
        if (word == "constraint")
            take(1, IdKind::Constraint);
        else if (word == "boundary")
            take(1, IdKind::Boundary);
        break;
    }
    case Section::Vertices:
        if (take(0, IdKind::Vertex))
            lists(1);
        break;
    case Section::Edges:
        if (take(0, IdKind::Edge)) {
            take(1, IdKind::Vertex);
            take(2, IdKind::Vertex);
            lists(3);
        }
        break;
    case Section::Faces:
        if (take(0, IdKind::Face)) {
            int i = 1;
            while (take(i, IdKind::Edge))
                ++i;
            lists(i);
        }
        break;
    case Section::Bodies:
        if (take(0, IdKind::Body)) {
            int i = 1;
            while (take(i, IdKind::Face))
                ++i;
        }
        break;
    case Section::Read:
        break;
    }
    std::sort(replace.begin(), replace.end(), [](const QPair<int, qint64> &a, const QPair<int, qint64> &b) {
        return a.first > b.first;
    });
    QByteArray out = line;
    for (const auto &r : replace)
        out.replace(list[r.first].begin, list[r.first].end - list[r.first].begin, QByteArray::number(r.second));
    return out;
}

qint64 offsetOf(const IdOffsets &o, IdKind kind)
{
    switch (kind) {
    case IdKind::Vertex:
        return o.vertex;
    case IdKind::Edge:
        return o.edge;
    case IdKind::Face:
        return o.face;
    case IdKind::Body:
        return o.body;
    case IdKind::Constraint:
        return o.constraint;
    case IdKind::Boundary:
        return o.boundary;
    }
    return 0;
}

// Walks every line with its section, as offsetIds and offsetsFor both need.
void forEachLine(const QByteArray &text, const std::function<void(const Line &, Section, bool keyword)> &visit)
{
    Section current = Section::Header;
    for (const Line &line : linesOf(text)) {
        if (current != Section::Read) {
            if (const auto k = keywordOf(contentOf(text, line))) {
                current = *k;
                visit(line, current, true);
                continue;
            }
        }
        visit(line, current, false);
    }
}
}

QVector<SectionSpan> sections(const QByteArray &text)
{
    QVector<SectionSpan> result;
    result << SectionSpan{Section::Header, 0, int(text.size()), -1};
    forEachLine(text, [&](const Line &line, Section section, bool keyword) {
        if (!keyword)
            return;
        result.last().end = line.begin;
        result << SectionSpan{section, line.begin, int(text.size()), line.begin};
    });
    return result;
}

QByteArray sectionName(Section s)
{
    switch (s) {
    case Section::Header:
        return "header";
    case Section::Vertices:
        return "vertices";
    case Section::Edges:
        return "edges";
    case Section::Faces:
        return "faces";
    case Section::Bodies:
        return "bodies";
    case Section::Read:
        return "read";
    }
    return {};
}

IdOffsets offsetsFor(const QByteArray &userText)
{
    QHash<int, qint64> largest;
    forEachLine(userText, [&](const Line &line, Section section, bool keyword) {
        if (keyword)
            return;
        mapIds(contentOf(userText, line), section, [&](IdKind kind, qint64 v) {
            largest[int(kind)] = std::max(largest.value(int(kind)), v);
            return v;
        });
    });
    auto round = [&](IdKind kind) {
        const qint64 m = largest.value(int(kind));
        return m <= 0 ? qint64(0) : (m / 1000 + 1) * 1000;
    };
    IdOffsets o;
    o.vertex = round(IdKind::Vertex);
    o.edge = round(IdKind::Edge);
    o.face = round(IdKind::Face);
    o.body = round(IdKind::Body);
    o.constraint = round(IdKind::Constraint);
    o.boundary = round(IdKind::Boundary);
    return o;
}

QByteArray offsetIds(const QByteArray &text, const IdOffsets &o)
{
    QByteArray out;
    forEachLine(text, [&](const Line &line, Section section, bool keyword) {
        const QByteArray content = contentOf(text, line);
        const QByteArray ending = text.mid(line.contentEnd, line.end - line.contentEnd);
        if (keyword) {
            out += content + ending;
            return;
        }
        out += mapIds(content, section, [&](IdKind kind, qint64 v) {
            return v + offsetOf(o, kind);
        }) + ending;
    });
    return out;
}

namespace {
struct DeclaredName {
    QString name;
    bool local = false;      // only in "local" lists of procedures
    bool assigned = false;   // a line starts with its assignment
};
// By lower-case name: the engine does not distinguish upper and lower case.
QMap<QString, DeclaredName> declaredNames(const QByteArray &text)
{
    static const QRegularExpression declared[] = {
        QRegularExpression(R"((?mi)^\s*parameter\s+([A-Za-z_]\w*))"),
        QRegularExpression(R"((?mi)^\s*quantity\s+([A-Za-z_]\w*))"),
        QRegularExpression(R"((?m)^\s*#define\s+([A-Za-z_]\w*))"),
        QRegularExpression(R"((?mi)^\s*define\s+(?:vertex|edge|facet|body)\s+attribute\s+([A-Za-z_]\w*))"),
        QRegularExpression(R"((?mi)^\s*(?:procedure|function\s+\w+)\s+([A-Za-z_]\w*))"),
    };
    static const QRegularExpression assigned(R"((?m)^\s*([A-Za-z_]\w*)\s*:=)");
    static const QRegularExpression locals(R"((?mi)(?:^|[{;])\s*local\s+([^;]*);)");
    static const QRegularExpression word(R"([A-Za-z_]\w*)");
    QMap<QString, DeclaredName> names;
    const QString s = QString::fromUtf8(text);
    for (const QRegularExpression &pattern : declared)
        for (auto it = pattern.globalMatch(s); it.hasNext();) {
            const QString name = it.next().captured(1);
            names.insert(name.toLower(), {name, false});
        }
    for (auto it = locals.globalMatch(s); it.hasNext();)
        for (auto w = word.globalMatch(it.next().captured(1)); w.hasNext();) {
            const QString name = w.next().captured();
            if (!names.contains(name.toLower()))
                names.insert(name.toLower(), {name, true});
        }
    for (auto it = assigned.globalMatch(s); it.hasNext();) {
        const QString name = it.next().captured(1);
        auto &entry = names[name.toLower()];
        if (entry.name.isEmpty())
            entry.name = name;
        entry.assigned = true;
    }
    return names;
}

bool hasContent(const QByteArray &text)
{
    for (const Line &line : linesOf(text))
        if (!withoutComment(contentOf(text, line)).isEmpty())
            return true;
    return false;
}

std::optional<Section> sectionFromName(const QByteArray &name)
{
    for (Section s : {Section::Header, Section::Vertices, Section::Edges, Section::Faces, Section::Bodies, Section::Read})
        if (sectionName(s) == name)
            return s;
    return std::nullopt;
}

// Inserts `block` at `at`; at the end of a text without a final newline it
// adds one and marks the block's first line " joined".
void insertBlock(QByteArray &out, int at, QByteArray block)
{
    if (at >= out.size() && !out.isEmpty() && !out.endsWith('\n')) {
        const int firstBreak = block.indexOf('\n');
        block.insert(firstBreak, " joined");
        out += '\n';
        out += block;
        return;
    }
    out.insert(at, block);
}
}

QVector<NameCollision> nameCollisions(const QByteArray &generated, const QByteArray &user)
{
    const auto mine = declaredNames(generated), theirs = declaredNames(user);
    QVector<NameCollision> out;
    for (auto i = mine.cbegin(); i != mine.cend(); ++i) {
        const auto other = theirs.constFind(i.key());
        // A name that is only in a "local" list of the user hides the generated one there.
        if (other == theirs.cend() || (other->local && !other->assigned))
            continue;
        QString renamed = i.value().name + "_d";
        while (theirs.contains(renamed.toLower()) || mine.contains(renamed.toLower()))
            renamed += "_d";
        out.append({i.value().name, renamed, i.value().local});
    }
    return out;
}

QStringList renameNotes(const QByteArray &generated, const QByteArray &user)
{
    QStringList notes;
    for (const auto &c : nameCollisions(generated, user))
        if (c.local)
            notes << QString("Your own text also uses the name %1, so the generated procedures use %2.").arg(c.name, c.renamed);
    return notes;
}

QByteArray renameCollisions(const QByteArray &generated, const QByteArray &user, QStringList *problems)
{
    const auto collisions = nameCollisions(generated, user);
    if (collisions.isEmpty())
        return generated;
    QString text = QString::fromUtf8(generated);
    for (const auto &c : collisions) {
        // Comments and strings stay: the program reads the printed reports.
        const QRegularExpression word("//[^\n]*|/\\*.*?\\*/|\"(?:[^\"\\\\]|\\\\.)*\"|\\b(" + QRegularExpression::escape(c.name) + ")\\b",
            QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);
        QString out;
        int from = 0;
        for (auto it = word.globalMatch(text); it.hasNext();) {
            const auto m = it.next();
            if (m.capturedStart(1) < 0)
                continue;
            out += text.mid(from, m.capturedStart() - from) + c.renamed;
            from = m.capturedEnd();
        }
        text = out + text.mid(from);
        if (problems && !c.local)
            *problems << QString("your own text and the generated text both declare %1. Use another name in your own text (the generated one is written as %2)")
                .arg(c.name, c.renamed);
    }
    return text.toUtf8();
}

QByteArray designBlock(const FluidDesign &design)
{
    QByteArray json = QJsonDocument(design.toJson()).toJson(QJsonDocument::Indented);
    json.replace("*/", "*\\/");
    if (!json.endsWith('\n'))
        json += '\n';
    return "/* evolver-design 1\n" + json + "*/\n";
}

QByteArray writeDesignFile(const QByteArray &user, const QByteArray &generated, const FluidDesign *design, QStringList *problems)
{
    QByteArray out = user;
    if (hasContent(generated)) {
        const QByteArray shifted = offsetIds(renameCollisions(generated, user, problems), offsetsFor(user));
        QMap<int, QByteArray> chunks;
        for (const SectionSpan &span : sections(shifted)) {
            QByteArray body = shifted.mid(span.begin, span.end - span.begin);
            if (span.section != Section::Header)
                body = body.mid(body.indexOf('\n') + 1);
            else if (body.startsWith("// evolver-fluid-design "))
                body = body.mid(body.indexOf('\n') + 1);
            if (hasContent(body))
                chunks[int(span.section)] += body;
        }
        const QVector<Section> order = {Section::Header, Section::Vertices, Section::Edges, Section::Faces, Section::Bodies, Section::Read};
        for (Section s : order) {
            if (!chunks.contains(int(s)))
                continue;
            QByteArray body = chunks.value(int(s));
            if (!body.endsWith('\n'))
                body += '\n';
            const QByteArray name = sectionName(s);
            const QVector<SectionSpan> spans = sections(out);
            int limit = int(out.size());
            if (out.startsWith("/* evolver-design 1"))
                limit = 0;
            else if (const int mark = out.indexOf("\n/* evolver-design 1"); mark >= 0)
                limit = mark + 1;
            const SectionSpan *existing = nullptr;
            for (const SectionSpan &span : spans)
                if (span.section == s)
                    existing = &span;
            if (existing) {
                insertBlock(out, std::min(existing->end, limit), "// >>> design " + name + "\n" + body + "// <<< design " + name + "\n");
                continue;
            }
            int at = limit;
            for (const SectionSpan &span : spans)
                if (int(span.section) > int(s) && span.keywordAt >= 0) {
                    at = span.keywordAt;
                    break;
                }
            insertBlock(out, at, "// >>> design " + name + " new\n" + name + "\n" + body + "// <<< design " + name + "\n");
        }
    }
    if (design) {
        const bool holdsDesign = out.startsWith("/* evolver-design 1") || out.contains("\n/* evolver-design 1");
        if (holdsDesign) {
            if (problems)
                *problems << "The datafile already holds a design block that could not be read; no second one was written.";
        } else {
            QByteArray block = designBlock(*design);
            insertBlock(out, int(out.size()), block);
        }
    }
    return out;
}

DesignFile readDesignFile(const QByteArray &file)
{
    DesignFile result;
    QByteArray text = file;
    const int at = text.lastIndexOf("/* evolver-design 1");
    if (at >= 0 && (at == 0 || text[at - 1] == '\n')) {
        const int headerEnd = text.indexOf('\n', at);
        const int close = text.indexOf("*/", headerEnd);
        if (headerEnd > 0 && close > 0) {
            const bool joined = text.mid(at, headerEnd - at).contains(" joined");
            const QByteArray json = text.mid(headerEnd + 1, close - headerEnd - 1);
            QString why;
            const auto parsed = FluidDesign::fromJson(QJsonDocument::fromJson(json).object(), &why);
            if (parsed) {
                result.design = parsed;
                int end = close + 2;
                if (end < text.size() && text[end] == '\r')
                    ++end;
                if (end < text.size() && text[end] == '\n')
                    ++end;
                int begin = at;
                if (joined && begin > 0 && text[begin - 1] == '\n')
                    --begin;
                text.remove(begin, end - begin);
            } else {
                result.problems << "The embedded design could not be read: " + why;
            }
        }
    }
    QByteArray out;
    const QVector<Line> list = linesOf(text);
    for (int i = 0; i < list.size(); ++i) {
        const QByteArray content = contentOf(text, list[i]);
        if (!content.startsWith("// >>> design ")) {
            out += text.mid(list[i].begin, list[i].end - list[i].begin);
            continue;
        }
        const QList<QByteArray> words = content.mid(14).split(' ');
        const QByteArray name = words.value(0);
        const bool created = words.contains("new");
        const bool joined = words.contains("joined");
        int j = i + 1;
        while (j < list.size() && contentOf(text, list[j]) != "// <<< design " + name)
            ++j;
        if (created && i + 1 < list.size()) {
            bool userContent = false;
            for (int k = j + 1; k < list.size(); ++k) {
                const QByteArray c = contentOf(text, list[k]);
                if (keywordOf(c) || c.startsWith("// >>> design ") || c.startsWith("/* evolver-design"))
                    break;
                if (!withoutComment(c).isEmpty()) {
                    userContent = true;
                    break;
                }
            }
            if (userContent)
                out += text.mid(list[i + 1].begin, list[i + 1].end - list[i + 1].begin);
        }
        if (joined && out.endsWith('\n'))
            out.chop(1);
        i = j;
    }
    result.userText = out;
    return result;
}

QVector<LockedRange> generatedRanges(const QByteArray &file)
{
    QVector<LockedRange> result;
    const QVector<Line> list = linesOf(file);
    for (int i = 0; i < list.size(); ++i) {
        const QByteArray content = contentOf(file, list[i]);
        if (content.startsWith("// >>> design ")) {
            const QByteArray name = content.mid(14).split(' ').value(0);
            int j = i;
            while (j < list.size() && contentOf(file, list[j]) != "// <<< design " + name)
                ++j;
            const int last = std::min(j, int(list.size()) - 1);
            result << LockedRange{list[i].begin, list[last].end, sectionFromName(name).value_or(Section::Header)};
            i = j;
        } else if (content.startsWith("/* evolver-design 1")) {
            const int close = file.indexOf("*/", list[i].begin);
            int end = close < 0 ? int(file.size()) : close + 2;
            if (end < file.size() && file[end] == '\r')
                ++end;
            if (end < file.size() && file[end] == '\n')
                ++end;
            result << LockedRange{list[i].begin, end, Section::Read};
            break;
        }
    }
    return result;
}

QByteArray unlinkedText(const QByteArray &file)
{
    QByteArray out;
    const QVector<Line> list = linesOf(file);
    for (int i = 0; i < list.size(); ++i) {
        const QByteArray content = contentOf(file, list[i]);
        if (content.startsWith("// >>> design ") || content.startsWith("// <<< design "))
            continue;
        if (content.startsWith("/* evolver-design")) {
            const int close = file.indexOf("*/", list[i].begin);
            // An unclosed block is not a design block: the rest stays as text.
            if (close < 0) {
                out += file.mid(list[i].begin);
                break;
            }
            while (i + 1 < list.size() && list[i].end <= close)
                ++i;
            continue;
        }
        out += file.mid(list[i].begin, list[i].end - list[i].begin);
    }
    return out;
}

bool sameGeneratedBlocks(const QByteArray &before, const QByteArray &after)
{
    auto blocks = [](const QByteArray &text) {
        QList<QByteArray> result;
        for (const LockedRange &range : generatedRanges(text))
            result << text.mid(range.begin, range.end - range.begin);
        return result;
    };
    return blocks(before) == blocks(after);
}
}
