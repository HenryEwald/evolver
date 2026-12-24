#pragma once
// Editor workspace Task 20 (D-238, plan 5.2): the in-file find bar above the
// editor. Text or regex, case, whole word, selection only, highlight all;
// F3 and Shift+F3 move; Replace changes the current match, Replace all every
// match in one undo step (IDE-7).
#include "ide/fesearch.h"

#include <QMetaObject>
#include <QPointer>
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QTimer;
class QToolButton;

namespace Ide {

class FeEditor;

class FindBar : public QWidget {
public:
    explicit FindBar(QWidget *parent=nullptr);
    void open(FeEditor *,bool replace);
    void dismiss();                            // Esc
    void setEditor(FeEditor *);
    bool next(int direction);                  // F3 = 1, Shift+F3 = -1; false when nothing matches
    bool replaceOne();
    int replaceAll();                          // the number replaced
    QLineEdit *findEdit() const { return findText; }
    QLineEdit *replaceEdit() const { return replaceText; }
    SearchOptions options() const;
    void setOptions(const SearchOptions &,bool inSelection,bool highlightAll);
    const QVector<SearchMatch> &matches() const { return found; }
    int current() const { return currentMatch; }
    void refresh();                            // recount after an edit or an option change; the selected match stays current
    void applyTheme(bool dark);                // popupstyle.h: .field, .inp, .tog
protected:
    bool eventFilter(QObject *,QEvent *) override;
private:
    QPointer<FeEditor> editor;
    QLineEdit *findText=nullptr, *replaceText=nullptr;
    QToolButton *caseButton=nullptr, *wordButton=nullptr, *regexButton=nullptr, *selectionButton=nullptr, *highlightButton=nullptr;
    QWidget *replaceRow=nullptr;
    QLabel *count=nullptr;
    QVector<SearchMatch> found; int currentMatch=-1;
    // FIX-234, FIX-235: the "in selection" range in document bytes. It belongs
    // to one editor and moves with its edits. While the button is on and this
    // editor has no range, nothing matches, so nothing can be replaced.
    QPointer<FeEditor> rangeEditor; long rangeBegin=-1, rangeEnd=-1;
    QMetaObject::Connection textConnection, rangeConnection;
    QTimer *refreshTimer=nullptr;
    bool replacing=false;                      // an edit by this bar: text put at the range's edge is part of it
    bool hasRange() const { return editor && rangeEditor==editor && rangeBegin>=0 && rangeEnd>rangeBegin; }
    void takeRange();                          // the editor's selection becomes the range
    void dropRange();
    bool apply(const QVector<TextEdit> &);
    void paintMatches();
    void select(int index);
};

}
