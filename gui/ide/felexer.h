#pragma once
// Editor workspace (D-238, IDE-3a): the per-line tokenizer that drives
// highlighting, folding and bracket matching. It follows the datafile lexer
// rules measured in 21c (src/datafile.lex, src/lexinit.c); it never decides
// what a file means, which stays with FeIndex and the engine.
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QVector>

namespace Ide {

enum class Tok : quint8 { Space, Comment, Number, String, Identifier, Keyword, SectionWord,
    Attribute, Command, MathFunction, Macro, Operator, Bracket, Continuation, Invalid };
enum class Region : quint8 { Header, Vertices, Edges, Faces, Bodies, Read, Script };

struct Token { int begin=0; int length=0; Tok kind=Tok::Space; };

// Carried from the end of one line to the start of the next.
struct LineState {
    Region region=Region::Header;
    bool inBlockComment=false;
    bool spliced=false;          // the previous line ended with a code backslash
    quint16 braceDepth=0;        // { } depth in Read/Script
    quint16 parenDepth=0;        // ( ) and [ ] depth, for continuation across lines
    bool operator==(const LineState &o) const {
        return region==o.region && inBlockComment==o.inBlockComment && spliced==o.spliced &&
               braceDepth==o.braceDepth && parenDepth==o.parenDepth;
    }
    bool operator!=(const LineState &o) const { return !(*this==o); }
    // 32 bits for SCI_SETLINESTATE: region 3, comment 1, splice 1, braces 12, parens 12.
    int pack() const;
    static LineState unpack(int packed);
};

struct LexedLine {
    QVector<Token> tokens;
    LineState end;
    bool rowStart=false;         // an element row starts here (leading integer label)
    int label=-1;
    bool sectionLine=false;      // the line starts a section (its first token is a SectionWord)
};

class FeLexer {
public:
    explicit FeLexer(bool script=false) : script(script) {}
    LineState initialState() const;
    LexedLine lexLine(QStringView text, const LineState &begin) const;
    static bool isSectionWord(QStringView word, Region *region);
    static bool isElementRegion(Region r) {
        return r==Region::Vertices || r==Region::Edges || r==Region::Faces || r==Region::Bodies;
    }
private:
    bool script=false;
};

// Keyword tables generated from src/datafile.lex (gui/authoring/*.inc).
enum class KeywordTable : quint8 { None, Datafile, Command, Toggle, Color, Internal, MathFunction,
    MathFunction2, Constant };
bool inTable(KeywordTable, QStringView lowerWord);
// Every word of one table, sorted (completion lists, Task 13).
QStringList tableWords(KeywordTable);

}
