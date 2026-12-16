#pragma once
// Editor workspace Task 20 (D-238, mockup card G): project find and replace
// in the Search tab of the bottom panel. Scopes are declarations, elements,
// read/.cmd and comments; the results show the replacement beside the old
// text; Replace all goes through the workspace, which confirms the counts
// and writes closed files byte-exact (IDE-8). Layout and colours follow the
// card's .field, .inp, .tog and .res classes (popupstyle.h).
#include "ide/fesearch.h"

#include <QWidget>
#include <functional>

class QLabel;
class QLineEdit;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace Ide {

class SearchPanel : public QWidget {
public:
    explicit SearchPanel(QWidget *parent=nullptr);
    void focusQuery(bool replace);
    void runSearch();
    void applyTheme(bool dark);
    QLineEdit *queryEdit() const { return query; }
    QLineEdit *replaceEdit() const { return replacement; }
    QLineEdit *filesEdit() const { return filter; }
    QTreeWidget *results() const { return tree; }
    SearchOptions options() const;
    void setOptions(const SearchOptions &);
    const QVector<FileMatches> &matches() const { return found; }
    // The files to search for a name filter such as "fe/*.fe" (open documents
    // with their current text); the workspace supplies them.
    // FIX-095: the workspace also fills in which files the search covered.
    std::function<QVector<SearchFile>(const QString &filter,SearchManifest *)> files;
    const SearchManifest &manifest() const { return covered; }
    std::function<void(const QString &path,int line,int column)> activatedAt;
    // F2: Replace all commits the preview shown, never a search the user has not seen.
    std::function<void(const QVector<FileMatches> &,const SearchManifest &)> replaceAll;
private:
    QLineEdit *query=nullptr, *replacement=nullptr, *filter=nullptr;
    QToolButton *caseButton=nullptr, *wordButton=nullptr, *regexButton=nullptr;
    QToolButton *declarations=nullptr, *elements=nullptr, *readScope=nullptr, *comments=nullptr;
    QLabel *summary=nullptr;
    QTreeWidget *tree=nullptr;
    QVector<FileMatches> found;
    SearchManifest covered;
    QString foundKey;                          // the inputs `found` was searched with (F2)
    QString inputsKey() const;
    bool dark=true;
    void fill();
    void setFileRow(QTreeWidgetItem *,bool expanded);
};

}
