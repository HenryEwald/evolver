#pragma once
// Editor workspace (D-238): the syntax palette, one per Theme scheme. The dark
// palette copies the approved mockup (planning/ide/mockup-v1.html); every
// colour keeps WCAG contrast 4.5 against the editor background (tested).
#include "ide/felexer.h"
#include "theme.h"

#include <QColor>

namespace Ide {

// Scintilla style numbers: the first block mirrors Tok, then the semantic
// overlay styles that FeIndex fills in (Task 12).
enum class Style : int { Default=0, Comment, Number, String, Identifier, Keyword, SectionWord, Attribute,
    Command, MathFunction, Macro, Operator, Bracket, Continuation, Invalid,
    ElementLabel, Reference, NegativeReference, Parameter, MacroUse, Procedure, Count };

inline Style styleOf(Tok t) { return t==Tok::Space?Style::Default:Style(int(t)); }

struct SyntaxPalette {
    QColor background, text, currentLine, selection, gutter, gutterText, foldMargin, foldMarker, braceMatch, braceBad,
           changeModified, changeAdded, hintText, hintBackground, hintBorder, liveHintText, liveHintBackground,
           liveHintBorder, errorHintText, errorHintBackground, errorHintBorder,
           mathInk, mathFaint;           // D-242: rendered expressions and their quiet parts
    QColor style[int(Style::Count)];
    bool bold[int(Style::Count)]={};
    bool italic[int(Style::Count)]={};
};

const SyntaxPalette &syntaxPalette(Theme::Scheme);
// Task 24: the colour of a problem severity (0 error, 1 warning, 2 info).
QColor severityColour(Theme::Scheme, int severity);

}
