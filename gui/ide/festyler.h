#pragma once
// Editor workspace (D-238, IDE-3a): QScintilla container lexer over FeLexer.
// Each line's end LineState is stored in SCI_SETLINESTATE, so a change
// restyles forward only until a line's end state is unchanged. Fold levels
// follow the datafile sections and { } blocks.
#include "ide/felexer.h"
#include "ide/festylerpalette.h"

#include <Qsci/qscilexercustom.h>

namespace Ide {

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
private:
    bool script;
    FeLexer lexer;
    void styleLine(int line,const QString &text,const LexedLine &lexed,long lineStart);
};

}
