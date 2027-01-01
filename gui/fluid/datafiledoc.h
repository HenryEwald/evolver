// gui/fluid/datafiledoc.h
#pragma once
#include "fluiddesign.h"
#include <optional>
namespace Fluid {
enum class Section { Header, Vertices, Edges, Faces, Bodies, Read };
struct SectionSpan {
    Section section = Section::Header;
    int begin = 0;            // byte offset of the keyword line (0 for Header)
    int end = 0;              // byte offset where the next section starts
    int keywordAt = -1;       // byte offset of the keyword line; -1 for Header
};
QVector<SectionSpan> sections(const QByteArray &text);
QByteArray sectionName(Section);
struct IdOffsets {
    qint64 vertex = 0;
    qint64 edge = 0;
    qint64 face = 0;
    qint64 body = 0;
    qint64 constraint = 0;
    qint64 boundary = 0;
};
IdOffsets offsetsFor(const QByteArray &userText);
QByteArray offsetIds(const QByteArray &generatedText, const IdOffsets &);
// Task 25:
// The names that both texts declare, and the names that the generated text gets instead. A name that is local
// to the generated procedures is not used outside them, so the renamed text works. Any other one is a problem:
// the program reads the model by that name, and the user's own text may mean the generated object.
struct NameCollision {
    QString name, renamed;
    bool local = false;
};
QVector<NameCollision> nameCollisions(const QByteArray &generatedText, const QByteArray &userText);
QStringList renameNotes(const QByteArray &generatedText, const QByteArray &userText);
QByteArray renameCollisions(const QByteArray &generatedText, const QByteArray &userText, QStringList *problems);
QByteArray designBlock(const FluidDesign &);
struct DesignFile {
    QByteArray userText;
    std::optional<FluidDesign> design;
    QStringList problems;
};
DesignFile readDesignFile(const QByteArray &fileText);
QByteArray writeDesignFile(const QByteArray &userText, const QByteArray &generatedText, const FluidDesign *, QStringList *problems);
struct LockedRange {
    int begin = 0;
    int end = 0;
    Section section = Section::Header;
};
QVector<LockedRange> generatedRanges(const QByteArray &fileText);
// Task 27: the file text with the block marker lines and the design block
// removed; the generated block contents stay as ordinary text.
QByteArray unlinkedText(const QByteArray &fileText);
// True when `after` holds the same generated and design blocks, byte for byte
// and in the same order, as `before`: the edit between them left them alone.
bool sameGeneratedBlocks(const QByteArray &before, const QByteArray &after);
}
