#pragma once
// Editor workspace (D-238): the QScintilla editor for one .fe or .cmd view.
// Margins, keys and painting follow planning/ide/2026-11-04-fe-ide-plan.md
// sections 5.2 and 5.3. Behaviour that needs the index (completion, hover,
// definitions) is reported through callbacks; the editor only edits text.
#include "ide/feindex.h"
#include "ide/festyler.h"
#include "ide/mathlayout.h"
#include "ide/mathspans.h"
#include "ide/snippets.h"
#include "ide/textedit.h"
#include "theme.h"

#include <Qsci/qsciscintilla.h>

#include <QHash>
#include <QTimer>
#include <functional>

namespace Ide {

class MathField;

// Task 24: one problem squiggle (severity 0 error, 1 warning, 2 info).
struct DiagnosticMark { int severity=0; Range range; bool squiggle=true; };   // false: the gutter mark only

struct InlayHint {
    enum class Kind { Plain, Live, Error, Fold };
    int line=0; QString text; Kind kind=Kind::Plain;
    bool operator==(const InlayHint &o) const { return line==o.line && kind==o.kind && text==o.text; }
};

class FeEditor : public QsciScintilla {
public:
    // Marker numbers. 0-1 are the change bar (margin 0); the rest share the
    // symbol margin (margin 1).
    enum Marker { ChangeModified=0, ChangeAdded=1, ErrorMark=2, WarningMark=3, InfoMark=4, BookmarkMark=5,
                  RunMark=6, BreakpointMark=7, BreakpointInactiveMark=8 };
    enum Margin { MarginChange=0, MarginSymbol=1, MarginNumber=2, MarginFold=3 };
    // Indicators 21-23: error, warning and info squiggles (20 is the snippet stops).
    enum { DiagnosticIndicator=21 };

    explicit FeEditor(bool script,QWidget *parent=nullptr);
    FeStyler *styler() const { return lexerObject; }
    void applyTheme(Theme::Scheme);

    // Change bar baseline (the saved text, LF newlines).
    void setSavedText(const QString &text);
    // Task 32: a split view shares the document, its markers included, so
    // only the main view keeps the change bar.
    void setSecondaryView(bool on) { secondary=on; }
    // Inlay hints drawn after the line end (overlay; Scintilla 3.x has no
    // end-of-line annotations, Task 3).
    void setHints(const QVector<InlayHint> &);
    const QVector<InlayHint> &hints() const { return inlay; }
    // D-242 math view: Preview paints each expression span in place on every
    // line but the caret line; Off removes every overlay and annotation. The
    // view only paints and reserves annotation lines; it changes no byte (IDE-8).
    enum class MathMode { Off, Preview, Edit };
    // Edit (Task 7) also opens a MathField over a span when the caret enters it.
    void setMathMode(MathMode);
    MathMode mathMode() const { return math; }
    // Rebuilds the math cache for the document now shown (after setDocument,
    // as a split view attaching another tab does). Annotation lines on the
    // shared document change only where their count differs.
    void refreshMathDocument();
    const MathField *mathField() const { return field; }

    QString lineText(int line) const;                 // without its newline
    void replaceLine(int line,const QString &text);   // one line's text, newline kept
    int caretLine() const;
    int selectionCount() const;
    // Task 18: bookmarks are markers, so they follow edits inside the editor.
    bool hasBookmark(int line) const;
    void setBookmark(int line,bool on);
    QVector<int> bookmarkLines() const;
    // Task 27: ▶ on runnable procedure lines (card J).
    void setRunLines(const QVector<int> &lines);
    bool hasRunMark(int line) const;
    // Task 28: (line, active) pairs; inactive ones are hollow.
    void setBreakpoints(const QVector<QPair<int,bool>> &marks);
    bool hasBreakpoint(int line) const;
    // Task 24 (plan 5.7): squiggles and the worst mark of each line.
    void setDiagnostics(const QVector<DiagnosticMark> &);
    // IDE-7: edits in UTF-16 offsets of text(), applied as one undo step.
    bool applyTextEdits(QVector<TextEdit> edits);

    // Editing commands also bound to keys (plan 5.2).
    void toggleLineComment();
    void toggleBlockComment();
    void addNextOccurrence();
    void selectAllOccurrences();
    void addCaretVertical(int direction);
    void foldAtCaret(bool fold);
    void foldAllSections(bool fold);

    // Task 14: replace the word around every caret ([caret-before, caret+after)
    // in UTF-16 characters of the main caret) with `text`, as one undo step.
    void replaceAtCarets(int before,int after,const QString &text);
    // Snippets (plan 5.6): replace [beginColumn, endColumn) of `line` with the
    // expansion and start the tab walk; Tab and Shift+Tab move, Esc ends.
    void insertSnippet(const Expansion &,int line,int beginColumn,int endColumn);
    bool snippetActive() const { return !live.isEmpty(); }
    void endSnippet();
    void nextStop(int direction);
    QString currentStopText() const;

    std::function<void(int line,int column)> definitionRequested;    // Ctrl+click, F12
    std::function<void(int line,Qt::KeyboardModifiers)> symbolMarginClicked;
    std::function<bool(QKeyEvent *)> keyFilter;                       // workspace shortcuts first
    std::function<void(bool selection)> formatRequested;              // Ctrl+K Ctrl+F (Task 25)
    // D-258 Task 19: items appended to every editor's context menu (Explain
    // selection, Find where used); `at` is the click in viewport coordinates.
    static std::function<void(FeEditor *,QMenu *,const QPoint &at)> contextMenuHook;

protected:
    // Plan 5.2 keys belong to the editor while it has focus, before any
    // window shortcut with the same keys (Task 22: Ctrl+Shift+O is also Startup options).
    bool event(QEvent *) override;
    bool viewportEvent(QEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void paintEvent(QPaintEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;   // D-242 Task 8: Copy as LaTeX

private:
    FeStyler *lexerObject=nullptr;
    Theme::Scheme scheme=Theme::Scheme::Dark;
    QStringList savedLines;
    bool secondary=false;
    QTimer changeTimer;
    QVector<InlayHint> inlay;
    // Math view cache by line: valid while the line's text and start state match.
    struct LineMath {
        QString text; LineState begin;
        QVector<MathSpan> spans; QVector<MathTree> trees; QVector<MathLayout> layouts;
        qreal ascent=0, descent=0; int reserve=0;     // reserve: blank annotation lines
    };
    // One painted piece of a rendered line, for clicks (viewport coordinates).
    struct MathHit { int line=0, span=-1, column=0; QRectF rect; QPointF origin; QString text; QFont font; };
    MathMode math=MathMode::Off;
    QHash<int,LineMath> mathLines;
    QVector<MathHit> mathHits;
    QTimer mathTimer;
    int mathLineCount=0;
    // Task 7: the Edit-mode field and its caret bookkeeping.
    friend class MathField;
    MathField *field=nullptr;
    bool fieldBusy=false;                            // the field edits: its own changes keep it open
    int fieldSuppressLine=-1;                        // after Esc, until the caret leaves the line
    int fieldSkipLine=-1, fieldSkipColumn=-1;        // the field was left here
    void syncMathField();
    void queueMathSync();                            // syncMathField after the current event, never inside a paint
    bool mathSyncQueued=false;
    bool mathSpanAt(int line,int column,MathSpan *,MathTree *);
    int caretColumn() const;                         // UTF-16 column of the main caret
    void setCaretColumn(int line,int column);
    qsizetype lineOffset(int line) const;            // UTF-16 offset of a line in text()
    void refreshMath();
    QHash<int,qreal> paintMath(QPainter &);   // line -> x of the painted tail's end
    QHash<int,QString> markerTips;      // Task 28: marker-column tooltips by line
    struct LiveStop { long begin=0, end=0; int number=0, repetition=0; bool mirror=false; };
    QVector<LiveStop> live;              // byte positions, kept in step with edits
    QVector<int> walk; int walkAt=-1; bool mirroring=false; int mirrorTarget=-1;
    void trackModification(int position,int type,int length);
    void syncMirrors();
    void paintStops();
    bool chordK=false;
    // Alt+click adds a caret; Alt+drag stays Scintilla's rectangular selection.
    QPoint altPress; QVector<QPair<long,long>> altSnapshot; bool altClick=false;

    bool autoPair(QKeyEvent *);
    bool newlineIndent();
    void updateChangeBar();
    long bytePos(int line,int column) const;
    QVector<QPair<long,long>> selections() const;
};

}
