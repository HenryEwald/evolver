#pragma once
// Editor math view (D-242, Task 7): the field that edits one expression span
// in its typeset form while the math view is in Edit mode. It lives on
// FeEditor::viewport(), over the span FeEditor::paintMath() leaves for it.
// Every committed edit is one FeEditor::applyTextEdits call (IDE-7); a draft
// with an empty slot is shown but never written. Undo is the editor's undo.
// Task 8: a strip of equation tools sits above the field (below it on the
// first visible line); each tool is one mathInsertTemplate edit.
#include "ide/mathedit.h"
#include "ide/mathlayout.h"

#include <QWidget>

class QKeyEvent;

namespace Ide {

class FeEditor;

class MathField : public QWidget {
public:
    explicit MathField(FeEditor *editor);
    // Opens over [begin, end) of `line` (UTF-16 columns) with the caret given.
    void open(int line,int begin,int end,const MathTree &tree,const MathCaret &caret);
    void close();
    bool isOpen() const { return at>=0; }
    int line() const { return at; }
    int spanBegin() const { return begin; }
    int spanEnd() const { return end; }
    const MathCaret &caretPath() const { return caret; }
    QString draftText() const { return tree.print(); }
    qreal fieldWidth() const;
    // From FeEditor::paintMath: the span's baseline origin and line box (viewport coordinates).
    void place(QPointF origin,qreal lineTop,qreal lineBottom);
    bool handleKey(QKeyEvent *);           // FeEditor::keyPressEvent asks first
    void caretMovedTo(int column);         // the editor caret moved inside the span
    // Task 8 tools: a template at the caret, Esc's raw text, and LaTeX of the
    // committed span to the clipboard (no byte changes).
    void insertTemplate(const MathTemplate &);
    void rawText();
    void copyLatex();
    const QWidget *toolStrip() const { return tools; }

protected:
    void paintEvent(QPaintEvent *) override;
    void hideEvent(QHideEvent *) override;
    void mousePressEvent(QMouseEvent *) override;

private:
    static constexpr qreal pad=2;
    FeEditor *editor;
    int at=-1, begin=0, end=0;             // end: the committed span end
    MathTree tree, shown;                  // shown: empty slots widened for layout
    MathLayout layout;
    MathCaret caret;
    QPointF origin;                        // baseline origin in widget coordinates
    QWidget *tools=nullptr;                // the strip: a sibling on the viewport, made once
    int toolsDark=-1;                      // the scheme its style sheet was built for
    void buildTools();
    void styleTools();
    void placeTools(const QRect &field);
    void rebuild();
    void apply(const MathEditResult &);
    void syncEditor();
    void leave(bool right);
    void giveWay();
};

}
