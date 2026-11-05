#pragma once
// Editor workspace Task 20 (D-238, plan 5.2): the in-file find bar above the
// editor. Text or regex, case, whole word, selection only, highlight all;
// F3 and Shift+F3 move; Replace changes the current match, Replace all every
// match in one undo step (IDE-7).
#include "ide/fesearch.h"

#include <QPointer>
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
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
    void refresh();                            // recount after an edit or an option change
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
    qsizetype selectionBegin=-1, selectionEnd=-1;   // "in selection" range, UTF-16
    void paintMatches();
    void select(int index);
};

}
