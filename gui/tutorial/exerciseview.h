#pragma once
// Guided tutorials, milestone 3: an exercise attached to one Editor document
// (tutorial-system-plan.md, "Editor exercise design", items 1-2).
//
// The view owns the blank ranges of one practice copy and keeps them in step
// with every change Scintilla reports, typing, paste and Editor Undo alike. It
// draws a filled blank with indicator 26, clear of the snippet stops (20), the
// problem squiggles (21-23) and the math view, and an empty blank as a dashed
// slot on a transparent layer over the editor viewport. Clicking an empty
// text slot puts the caret at its insertion point. F8 and Shift+F8 move
// between blanks. It edits no text: the learner types
// in the real Editor and the document keeps its own Undo.
#include "tutorial/exercise.h"

#include <QObject>
#include <QPointer>
#include <QRect>
#include <functional>

class QComboBox;
class QShortcut;
class QWidget;
namespace Ide { class FeEditor; }

namespace Tutorial {

class ExerciseView : public QObject
{
public:
    static constexpr int Indicator = 26;

    ExerciseView(Ide::FeEditor *editor, const Exercise &exercise, QList<BlankRange> ranges, QObject *parent = nullptr);
    ~ExerciseView() override;

    Ide::FeEditor *editor() const { return editor_; }
    bool alive() const { return !editor_.isNull(); }
    const Exercise &exercise() const { return exercise_; }
    const QList<BlankRange> &ranges() const { return ranges_; }
    QString answer(int index) const;
    QStringList answers() const;
    bool anyLost() const;
    QByteArray text() const;          // the document's UTF-8 bytes now
    quint64 revision() const { return revision_; }   // bumps on every change

    void select(int index);           // selects the blank and gives the editor focus
    int move(int direction);          // the next (1) or previous (-1) blank from the caret
    // The blank's rectangle in editor viewport coordinates; null when it is
    // lost or scrolled out of view.
    QRect rect(int index) const;
    QWidget *viewport() const;
    void repaint();

    std::function<void()> changed;    // after an edit that the ranges followed

    // Format version 2 (D-251): a blank with choices has a drop-down in its
    // slot. Choosing writes the text into the document through the editor,
    // as one Undo step; the blank's own check judges it.
    QComboBox *choiceBox(int index) const;
    bool choose(int index, const QString &text);

private:
    void modified(int position, int type, int length);
    QPointer<Ide::FeEditor> editor_;
    Exercise exercise_;
    QList<BlankRange> ranges_;
    quint64 revision_ = 0;
    QPointer<QWidget> layer_;
    QPointer<QShortcut> next_, previous_;
    QList<QPointer<QComboBox>> choices_;
    void placeChoices();
};

} // namespace Tutorial
