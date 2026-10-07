// gui/fluid/datafiledoc.cpp
#include "datafiledoc.h"
#include <QJsonDocument>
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
    const QByteArray word = withoutComment(content).toLower();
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

QByteArray renameCollisions(const QByteArray &generatedText, const QByteArray &, QStringList *)
{
    return generatedText;
}

QByteArray designBlock(const FluidDesign &)
{
    return {};
}

DesignFile readDesignFile(const QByteArray &fileText)
{
    return {fileText, {}, {}};
}

QByteArray writeDesignFile(const QByteArray &userText, const QByteArray &, const FluidDesign *, QStringList *)
{
    return userText;
}

QVector<LockedRange> generatedRanges(const QByteArray &)
{
    return {};
}
}
