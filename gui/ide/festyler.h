#pragma once
// Editor workspace (D-238, IDE-3a): QScintilla container lexer over FeLexer.
// D-261: each line's end LineState is kept in a checkpoint table that is
// correct for a leading run of lines. An edit truncates the run at its first
// changed line (FeEditor reports SCN_MODIFIED), and any state query or
// styling request lexes forward from the end of the run, so no query lexes
// from line 0 twice for the same text. Styling covers the requested lines
// only; Scintilla restyles later lines from its end-styled mark when they are
// needed. Fold levels follow the datafile sections and { } blocks.
#include "ide/felexer.h"
#include "ide/festylerpalette.h"

#include <Qsci/qscilexercustom.h>

#include <QHash>

namespace Ide {

// Task 12: a semantic style for one token, from the FeIndex of the current
// revision (parameters, macro uses, procedure names).
struct SemanticSpan {
    int column=0; int length=0; Style style=Style::Default;
    bool operator==(const SemanticSpan &o) const { return column==o.column && length==o.length && style==o.style; }
    bool operator!=(const SemanticSpan &o) const { return !(*this==o); }
};

class FeStyler : public QsciLexerCustom {
public:
    explicit FeStyler(bool script,QObject *parent=nullptr);
    const char *language() const override { return script?"Evolver script":"Evolver datafile"; }
    QString description(int style) const override;
    void styleText(int start,int end) override;
    void applyPalette(const SyntaxPalette &,const QFont &);
    bool isScript() const { return script; }
    // The lexed form of one line as last styled (for folding summaries,
    // brackets and the editor's indentation rules).
    LexedLine lexedLine(int line) const;
    LineState stateBefore(int line) const;
    // D-261: the text changed from this line on (FeEditor's SCN_MODIFIED).
    void textChangedFrom(int line);
    // IDE-9: lines that start a vertices, edges, faces or bodies section,
    // from the same checkpoint pass that styling uses.
    QVector<int> elementSectionLines() const;
    // Lines whose end state is currently known (a verification count).
    int checkpointLines() const { return valid; }
    // Replaces the semantic overlay; the caller restyles the editor.
    void setSemantic(QHash<int,QVector<SemanticSpan>> spans) { semantic=std::move(spans); }
    // D-261: replaces the overlay and restyles only the already styled lines
    // whose spans changed. Lines past Scintilla's end-styled mark take the
    // new spans when they are first styled. Returns the lines restyled.
    int applySemantic(QHash<int,QVector<SemanticSpan>> spans);
private:
    bool script;
    FeLexer lexer;
    QHash<int,QVector<SemanticSpan>> semantic;    // by line
    // Packed end LineState per line, with sectionBit when the line starts a
    // section; entries [0, valid) match the current text of `document`.
    mutable QVector<int> ends;
    mutable int valid=0;
    mutable long document=0;
    void syncDocument() const;
    void record(int line,const LexedLine &lexed) const;
    void lexThrough(int line) const;
    void styleLine(int line,const QString &text,const LexedLine &lexed,long lineStart);
};

}
