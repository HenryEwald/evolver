#pragma once
#include <QColor>
#include <QIcon>
#include <QList>
#include <QString>
#include <optional>
class QApplication;
class QAction;
class QAbstractButton;
class QDialogButtonBox;
class QToolButton;
class QLabel;
class QComboBox;
class QListWidgetItem;
class QTableWidgetItem;
class QLineEdit;
class QWidget;
namespace Theme {
enum class Scheme { Dark, Light };
struct Tokens {
    QColor window, panel, raised, border, text, mutedText, accent, selection, hover, warning, error,
           viewportTop, viewportBottom, gridMinor, gridMajor, axisX, axisY, axisZ, frontTint, backTint,
           edgeBare, edgeFixed, edgeConstraint, edgeBoundary, edgeSingle, edgeTriple, finish,
           cautionText,   // D-253: destructive text; `error` is only 4.3:1 as text on a Dark panel
           agentAccent,   // D-258: the agent overlay's rings and callouts (violet, apart from the tutorial)
           level1, level2, level3;   // D-297: a lesson's level (green, amber, rose), never good, warning or error
};
const Tokens &tokens(Scheme);
Scheme current();                         // follows QStyleHints::colorScheme() unless overridden
void setOverride(std::optional<Scheme>);
void apply(QApplication &);               // QPalette + small style sheet
double contrast(const QColor &a, const QColor &b);   // WCAG 2.x ratio
QIcon icon(const QString &name);          // ":/icons/lucide/<name>.svg" or ":/icons/evolver/<name>.svg", recoloured to text
QIcon icon(const QString &name, const QColor &color);
// The same file as a picture of any size, in the text colour, with thinner
// lines than an icon needs. Null when there is no such file.
QPixmap drawing(const QString &name, int size, qreal dpr);
// D-211 / VA-06, VA-20: panel and history selection. The yellow `selection`
// token stays the viewport's selected-geometry colour.
QColor selectedFill(Scheme);                  // accent blended over panel, opaque
QColor readableOn(const QColor &background);  // the token text colour with the best contrast
// VA-05: set the icon and register it so apply() re-rasterizes it on a live switch.
void themed(QAction *, const QString &name);
void themed(QAbstractButton *, const QString &name);
// The same for a label's picture and for the rows of item widgets (FIX-479).
// An icon that only Theme::icon() gave keeps the ink of the old theme.
void themed(QLabel *, const QString &name, int size = 16);
void themed(QListWidgetItem *, const QString &name);
void themed(QTableWidgetItem *, const QString &name);
void themed(QComboBox *, int index, const QString &name);
constexpr int IconRole = Qt::UserRole + 900;   // the icon's name in an item's data
// The button of a QToolBar or QMenuBar that opens what does not fit: a themed
// arrow, and `name` as its tooltip and accessible name. Call it once per bar.
void setOverflow(QWidget *bar, const QString &name);

// D-253 button roles. Every button outside the reference surfaces (the Design
// ribbon, the workspace bar, the Evolve rail and drawer, the viewport HUD and
// the Editor's activity bar and ribbon) carries one of:
//   primary  - the one filled action of a panel, dialog or player step
//   command  - an ordinary action, flat until touched (listRow=true: full-width, left-aligned)
//   apply    - a suffix fused to the field before it (see bindApply)
//   segment  - one of a set of checkable choices, accent underline when on
//   caution  - destructive or discarding; outlined, never filled
//   help     - manual, hint and explanation links, quiet
// Styling is the app style sheet only: no class or objectName changes.
// `icon` is a Lucide or Evolver icon name, recoloured for the role and placed
// 6 px from the label.
void setRole(QAbstractButton *, const QString &role, const QString &icon = {});
// A command row in a list of actions: stretches, text left-aligned.
void setListRow(QAbstractButton *, const QString &icon = {});
// The icon after the text (Continue ->), by right-to-left layout direction.
void setTrailingIcon(QAbstractButton *, const QString &icon);
// A toolbar button showing its default action, in a D-253 role. Labelled shows
// the action's text beside the icon; otherwise the button is icon-only and the
// text stays the tooltip and accessible name. The role icon survives changes
// of the action.
void setToolbarRole(QToolButton *, const QString &role, const QString &icon, bool labelled);
// Critique F17: a caution control that is quiet at rest (muted icon, no
// outline) and shows its caution colour on hover, press and focus.
void setQuietCaution(QAbstractButton *);
// D-297 Task 67: an accent frame while a list, scrolled page, text field or
// link line has the focus; Fusion marks none of them. A text field shows it
// always, the others once the window has seen keyboard navigation.
void frameFocus(QWidget *);
// Accept, Yes, Apply -> primary; Reject, No, Cancel -> command; Destructive -> caution.
// The platform's button order is kept.
void styleButtonBox(QDialogButtonBox *);
// An apply suffix fused to `field`. Both carry dirty=true while the field's text
// differs from its "published" property (set it with setPublished). Idle it is a
// check icon only; dirty it reads "Apply".
void bindApply(QLineEdit *field, QAbstractButton *apply);
void setPublished(QLineEdit *field, const QString &value);
// The field and its apply suffix side by side with no gap, bound by bindApply.
QWidget *fusedRow(QLineEdit *field, QAbstractButton *apply);
// A small uppercase caption over a group of buttons, as the ribbon group labels.
void setCaption(QLabel *, const QString &text);
// Every enabled text state the role rules draw (role, state, ink, ground), so
// a check can hold each to 4.5:1 with contrast(). Disabled states are exempt.
struct RolePair { QString role, state; QColor ink, ground; };
QList<RolePair> roleTextPairs(Scheme);
}
