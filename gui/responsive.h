// gui/responsive.h
#pragma once
#include <QHash>
#include <QLayout>
#include <QPointer>
#include <QList>
#include <QString>
#include <QVector>
class QScrollArea;
class QWidget;
class QLabel;
class QLineEdit;

// D-211 / VA-02, VA-07, VA-08, VA-10, VA-12: panels fit the dock width.
namespace Responsive {
constexpr int StackWidth = 360;   // below this a form puts each label above its field
constexpr int LabelMax = 150;     // widest form label column beside fields
constexpr int FieldMin = 96;      // narrowest editable field
// Pure: the row index of each item when items of these widths flow
// left to right in `available` pixels with `spacing` between them.
// The first item of a row never wraps, even when it alone is too wide.
QVector<int> flowRows(const QVector<int> &widths, int available, int spacing);
// A dock page scroll area: resizable page, no frame, vertical scrolling.
void makeVerticalScroll(QScrollArea *scroll);
// Scroll position and focused control of a scroll area, taken before its page
// is rebuilt and restored after, so editing a field does not jump to the top.
struct ViewState { int x = 0, y = 0; QString focus; };
ViewState saveView(const QScrollArea *scroll);
void restoreView(QScrollArea *scroll, const ViewState &state);
// A value being typed in a QLineEdit under `root` survives a rebuild of the
// rows: created before the rows are removed, it puts the typed text, caret and
// focus back by objectName when it goes out of scope. Text carries over only
// when `scope` (for example the model generation or the selected element) is
// the one the fields were last built for; untouched fields keep the newly
// published value.
class KeepTypedEdits {
public:
    KeepTypedEdits(QWidget *root, const QString &scope);
    ~KeepTypedEdits();
    KeepTypedEdits(const KeepTypedEdits &) = delete;
    KeepTypedEdits &operator=(const KeepTypedEdits &) = delete;
private:
    struct Entry { QString text; int caret = 0; bool focused = false, modified = false; };
    QPointer<QWidget> root;
    QString scope, before;
    bool sameScope = false;
    QHash<QString, Entry> kept;
};
// Call after a page is populated. Wraps labels (except property keepWhole),
// caps form label columns, lets fields, combos and item views shrink, and
// switches each QFormLayout between WrapLongRows and WrapAllRows at
// StackWidth of `widthSource` (normally the scroll area's viewport).
void tame(QWidget *page, QWidget *widthSource);
// Compact a long exact label; retain full tooltip, selection and Copy value.
// `display` (critique F2) is the shorter reading text, such as the value at the
// display precision; the exact text stays in the tooltip and on Copy.
void exactText(QLabel *label, const QString &text, const QString &display = QString());
// These fields accept either a single number or an expression. Keep literal
// values aligned while leaving expressions aligned like other source text.
void alignNumericInput(QLineEdit *field);
// Pixels by which the page is wider than the visible viewport (0 = fits).
int overflow(const QScrollArea *scroll);
// D-244 / QA-023: chrome goes compact on a window, or a screen, shorter than
// this (1366x768 at 150% is 911x512 logical px). Deciding from the screen too
// means a window that a taller non-compact minimum held above the screen's
// height still gets the compact rows.
constexpr int CompactHeight = 650;
bool shortWindow(const QWidget *window, int height);
}

// Lays out items left to right and wraps them like words (VA-08 button rows).
// With alignEnd(n), items from number n on stand at the right end of their row.
class FlowLayout : public QLayout {
public:
    explicit FlowLayout(QWidget *parent = nullptr, int spacing = 6);
    ~FlowLayout() override;
    void addItem(QLayoutItem *item) override;
    int count() const override;
    QLayoutItem *itemAt(int index) const override;
    QLayoutItem *takeAt(int index) override;
    Qt::Orientations expandingDirections() const override;
    bool hasHeightForWidth() const override;
    int heightForWidth(int width) const override;
    void setGeometry(const QRect &rect) override;
    QSize sizeHint() const override;
    QSize minimumSize() const override;
    void alignEnd(int from) { end = from; }
private:
    int arrange(const QRect &rect, bool apply) const;
    QList<QLayoutItem *> items;
    int gap, end = -1;
};
