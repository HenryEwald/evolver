#include "theme.h"
#include <QApplication>
#include <QStyleHints>
#include <QPalette>
#include <QHash>
#include <QFile>
#include <QPlainTextEdit>
#include <QFocusEvent>
#include <QPainter>
#include <QMenuBar>
#include <QRegularExpression>
#include <QSvgRenderer>
#include <QStyle>
#include <QAction>
#include <QAbstractButton>
#include <QComboBox>
#include <QDialog>
#include <QListWidget>
#include <QTableWidget>
#include <QLabel>
#include <QDockWidget>
#include <QPointer>
#include <QToolBar>
#include <QTimer>
#include <QToolButton>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QSizePolicy>
#include <QHBoxLayout>
#include <cmath>

namespace {
const Theme::Tokens dark = {
    "#1b1e24", "#22262e", "#2b3039", "#3a404b", "#e6e9ef", "#a3abb8", "#4c9aff", "#ffd21a", "#7fd3ff", "#f5a524", "#f05252",
    "#2a3140", "#11141a", "#2c323d", "#3d4552", "#e5534b", "#57ab5a", "#539bf5", "#5aa7e6", "#e69a5a",
    "#b07fe0", "#e5534b", "#39c5bb", "#539bf5", "#e0c341", "#f08a24", "#3ecf8e",
    "#ff7b72", "#b98cff", "#4fc98a", "#e3b04b", "#f287b0"
};
const Theme::Tokens light = {
    "#f3f4f6", "#ffffff", "#e9ecf0", "#c9ced6", "#1b1f24", "#5b6472", "#0a66d8", "#c98a00", "#0b7bc0", "#b26a00", "#c62828",
    "#e8edf4", "#c3ccd8", "#c9d1dc", "#a9b4c3", "#c62828", "#2e7d32", "#1565c0", "#2f7fc4", "#c4702f",
    "#b07fe0", "#e5534b", "#39c5bb", "#539bf5", "#e0c341", "#f08a24", "#147d4c",
    "#b3261e", "#7c3aed", "#13774a", "#855300", "#ad2563"
};
std::optional<Theme::Scheme> overrideScheme;
}

const Theme::Tokens &Theme::tokens(Scheme scheme) { return scheme == Scheme::Dark ? dark : light; }

Theme::Scheme Theme::current()
{
    if (overrideScheme) return *overrideScheme;
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Light ? Scheme::Light : Scheme::Dark;
}

void Theme::setOverride(std::optional<Scheme> scheme) { overrideScheme = scheme; }

namespace {
// D-244 stage 6: Fusion draws no focus frame on a tool button, and an
// auto-raised one is flat, so keyboard focus on the strip, the HUD, the
// Browser header or the Editor's activity bar was invisible. Once the window
// has seen keyboard navigation (WA_KeyboardFocusChange, as Qt's own focus
// frames), the focused tool button gets a 1.5 px accent ring, painted after
// the button paints itself. Buttons with a :focus rule in the style sheet
// keep theirs. Nothing is added to the widget tree, so sizes, layouts and
// the accessibility tree are unchanged.
class FocusRing : public QObject {
public:
    using QObject::QObject;
    QPointer<QAbstractButton> target;
    bool painting = false;
    // D-253: a role button has no :focus rule of its own (a style sheet border
    // cannot be 1.5 px, nor wait for keyboard navigation), so it takes this ring
    // too; a primary button's ring is the text colour, since accent on accent
    // would not show.
    static bool styledElsewhere(const QAbstractButton *b)
    {
        if (!b->property("role").toString().isEmpty()) return false;
        if (b->property("workspaceButton").toBool()) return true;
        const auto bar = qobject_cast<const QToolBar *>(b->parentWidget());
        return bar && bar->objectName() == QLatin1String("evolveDrawerHeader");
    }
    void focusChanged(QWidget *, QWidget *now)
    {
        if (target) { target->removeEventFilter(this); target->update(); }
        target = nullptr;
        auto b = qobject_cast<QAbstractButton *>(now);
        if (!b || (!qobject_cast<QToolButton *>(b) && b->property("role").toString().isEmpty()) || styledElsewhere(b)) return;
        target = b;
        b->installEventFilter(this);
        b->update();
    }
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() != QEvent::Paint || painting || object != target) return false;
        auto b = target.data();
        if (!b->hasFocus() || !b->window()->testAttribute(Qt::WA_KeyboardFocusChange)) return false;
        painting = true;
        b->removeEventFilter(this);
        QCoreApplication::sendEvent(b, event);   // the button's own paint
        b->installEventFilter(this);
        painting = false;
        QPainter p(b);
        p.setRenderHint(QPainter::Antialiasing, true);
        const auto &t = Theme::tokens(Theme::current());
        const bool filled = b->property("role").toString() == QLatin1String("primary") || b->property("primaryAction").toBool();
        const bool onAccent = b->property("onAccent").toBool();   // on a bar of the accent colour
        p.setPen(QPen(onAccent ? Theme::readableOn(t.accent) : filled ? t.text : t.accent, 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(b->rect()).adjusted(1, 1, -1, -1), 3, 3);
        return true;
    }
};

class FocusFrame : public QWidget {
public:
    explicit FocusFrame(QWidget *of) : QWidget(of), always_(qobject_cast<QPlainTextEdit *>(of))
    {
        setObjectName("focusFrame");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setFocusPolicy(Qt::NoFocus);
        hide();
        of->installEventFilter(this);
    }
    bool eventFilter(QObject *object, QEvent *event) override
    {
        auto of = parentWidget();
        if (object != of) return false;
        if (event->type() == QEvent::FocusIn) {
            const auto reason = static_cast<QFocusEvent *>(event)->reason();
            const bool keys = reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason || reason == Qt::ShortcutFocusReason;
            if (always_ || keys || of->window()->testAttribute(Qt::WA_KeyboardFocusChange)) {
                setGeometry(of->rect());
                raise();
                show();
            }
        } else if (event->type() == QEvent::FocusOut) hide();
        else if (event->type() == QEvent::Resize) setGeometry(of->rect());
        return false;
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(Theme::tokens(Theme::current()).accent, 1.5));
        p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 3, 3);
    }

private:
    const bool always_;
};
}

void Theme::frameFocus(QWidget *w) { new FocusFrame(w); }

namespace {
QColor blend(const QColor &under, const QColor &over, double a)
{
    return QColor::fromRgbF(under.redF() * (1 - a) + over.redF() * a, under.greenF() * (1 - a) + over.greenF() * a,
                            under.blueF() * (1 - a) + over.blueF() * a);
}
// D-253: the accent a hover moves to, toward the text colour (lighter in Dark,
// darker in Light) so the readable ink keeps its contrast.
// Light's warning token is 3.9:1 on the window; as text it is pulled toward the ink.
QColor warningInk(Theme::Scheme s, const Theme::Tokens &t) { return s == Theme::Scheme::Light ? blend(t.warning, t.text, 0.25) : t.warning; }
QColor accentHover(const Theme::Tokens &t) { return blend(t.accent, t.text, 0.17); }
QColor raisedHover(Theme::Scheme s, const Theme::Tokens &t) { return s == Theme::Scheme::Dark ? t.raised.lighter(120) : t.raised.darker(106); }
QColor borderHover(Theme::Scheme s, const Theme::Tokens &t) { return s == Theme::Scheme::Dark ? t.border.lighter(128) : t.border.darker(118); }

// D-253 button roles. Every colour is a token or a blend of tokens, so Light
// follows Dark. Sizes: 28 px tall (26 px contents plus a 1 px border), radius 4,
// 12 px padding on the text side and 10 px on the icon side.
QString roleStyleSheet(Theme::Scheme scheme)
{
    const auto &t = Theme::tokens(scheme);
    const QColor sel = Theme::selectedFill(scheme), ink = Theme::readableOn(t.accent),
                 hover = accentHover(t), hoverInk = Theme::readableOn(hover),
                 cautionEdge = blend(t.panel, t.cautionText, 0.30), cautionHover = blend(t.panel, t.cautionText, 0.12);
    auto both = [](const QString &sel) {
        QStringList out;
        for (const auto &part : sel.split(',')) {
            const QString p = part.trimmed();
            out << "QPushButton" + p << "QToolButton" + p;
        }
        return out.join(", ");
    };
    QString css;
    auto rule = [&](const QString &selector, const QString &body) { css += both(selector) + " { " + body + " }"; };
    const QString base = "border-radius: 4px; min-height: 26px; padding: 0px 12px; outline: none;";
    // Shared box and spacing; the icon side has 10 px.
    rule("[role]", base);
    // Shown: 10 px on the icon side, 12 px on the label side. Qt reserves 4 px
    // after the icon but draws the label 2 px after it (flush when the icon
    // trails), and a QToolButton adds 2 px before the icon and 9 after the
    // label; the values below are those measured offsets taken out. Right-to-left
    // buttons (trailing icon) mirror QSS padding, so padding-left is their icon side.
    css += "QPushButton[role][iconSide=\"leading\"] { padding-left: 10px; padding-right: 9px; }"
           "QPushButton[role][iconSide=\"trailing\"] { padding-left: 10px; padding-right: 8px; }";
    // The pinned Windows kit places the tool-button content 3 px farther left.
#ifdef Q_OS_WIN
    const auto toolPadding = "padding-left: 11px; padding-right: 0px;";
#else
    const auto toolPadding = "padding-left: 8px; padding-right: 3px;";
#endif
    css += QString("QToolButton[role][iconSide=\"leading\"], QToolButton[role][iconSide=\"trailing\"] { %1 }")
               .arg(QLatin1String(toolPadding));
#ifdef Q_OS_WIN
    // A QToolBar's own tool buttons (D-254 setToolbarRole) are not shifted on
    // that kit: the compensation put their icon and label 3 px right of
    // centre (visual-styles check d). They move back 2 px, not 3, so the
    // icon stays on whole device pixels at 150% (3 px would be 4.5).
    css += "QToolButton[toolbarRole=\"true\"][role][iconSide=\"leading\"] { padding-left: 11px; padding-right: 0px; }";
#endif
    // A QToolButton's size hint adds 3 px of height over the style sheet box;
    // role tool buttons keep the 28 px row of push buttons.
    css += "QToolButton[role] { max-height: 26px; }";
    rule("[role][iconOnly=\"true\"]", "padding: 0px; min-width: 26px; max-width: 26px; min-height: 26px; max-height: 26px;");
    // primary (and the D-244 strip's primaryAction alias)
    css += QString("QPushButton[role=\"primary\"], QToolButton[role=\"primary\"], QToolButton[primaryAction=\"true\"]"
                   " { color: %1; background: %2; border: 1px solid %2; font-weight: 600; %3 }")
               .arg(ink.name(), t.accent.name(), base);
    css += QString("QPushButton[role=\"primary\"]:hover, QToolButton[role=\"primary\"]:hover, QToolButton[primaryAction=\"true\"]:hover"
                   " { color: %1; background: %2; border-color: %3; }")
               .arg(hoverInk.name(), hover.name(), t.text.name());
    css += QString("QPushButton[role=\"primary\"]:pressed, QToolButton[role=\"primary\"]:pressed, QToolButton[primaryAction=\"true\"]:pressed"
                   " { background: %1; }").arg(t.accent.name());
    css += QString("QPushButton[role=\"primary\"]:disabled, QToolButton[role=\"primary\"]:disabled, QToolButton[primaryAction=\"true\"]:disabled"
                   " { color: %1; background: transparent; border-color: %2; }")
               .arg(t.mutedText.name(), t.border.name());
    // The alias keeps the D-244 strip button's size (it sits in the Design
    // ribbon, a reference surface); only its ink changes, for 4.5:1 on the accent.
    css += "QToolButton[primaryAction=\"true\"] { min-height: 0px; padding: 3px 10px; }";
    // command
    rule("[role=\"command\"]", QString("color: %1; background: %2; border: 1px solid transparent;").arg(t.text.name(), t.raised.name()));
    rule("[role=\"command\"]:hover", QString("background: %1; border-color: %2;").arg(raisedHover(scheme, t).name(), borderHover(scheme, t).name()));
    rule("[role=\"command\"]:pressed, [role=\"command\"]:checked", QString("background: %1;").arg(sel.name()));
    rule("[role=\"command\"]:disabled", QString("color: %1; background: %2;").arg(t.mutedText.name(), t.panel.name()));
    rule("[role=\"command\"][listRow=\"true\"]", "text-align: left;");
    // apply: a suffix fused to its field
    rule("[role=\"apply\"]", QString("color: %1; background: %2; border: 1px solid %3; border-top-left-radius: 0px; border-bottom-left-radius: 0px;"
                                     " min-height: 0px; padding: 0px 8px;")
                                 .arg(t.mutedText.name(), t.raised.name(), t.border.name()));
    rule("[role=\"apply\"][dirty=\"true\"]", QString("color: %1; background: %2; border-color: %3; font-weight: 600; padding-left: 8px; padding-right: 10px;")
                                               .arg(t.text.name(), sel.name(), t.accent.name()));
    rule("[role=\"apply\"]:hover", QString("color: %1; border-color: %2;").arg(t.text.name(), borderHover(scheme, t).name()));
    rule("[role=\"apply\"][dirty=\"true\"]:hover", QString("border-color: %1;").arg(t.accent.name()));
    rule("[role=\"apply\"]:disabled", QString("color: %1; background: %2; border-color: %3;").arg(t.mutedText.name(), t.panel.name(), t.border.name()));
    css += QString("QLineEdit[applyField=\"true\"] { background: %1; color: %2; border: 1px solid %3; border-right: none;"
                   " border-top-left-radius: 4px; border-bottom-left-radius: 4px; border-top-right-radius: 0px; border-bottom-right-radius: 0px;"
                   " padding: 2px 6px; selection-background-color: %4; }"
                   "QLineEdit[applyField=\"true\"]:focus { border-color: %4; }"
                   "QLineEdit[applyField=\"true\"][dirty=\"true\"] { border-color: %4; }"
                   "QLineEdit[applyField=\"true\"]:disabled { color: %5; }")
               .arg(t.panel.name(), t.text.name(), t.border.name(), t.accent.name(), t.mutedText.name());
    // segment: as the designRibbonTabs task tabs
    rule("[role=\"segment\"]", QString("color: %1; background: transparent; border: none; border-bottom: 2px solid transparent;"
                                       " border-radius: 0px; min-height: 24px;").arg(t.mutedText.name()));
    // Tool-button segments (filters, find toggles) sit in dense rows; QToolButton
    // adds its own 3 px a side, so 6 px shows about the tab padding.
    css += "QToolButton[role=\"segment\"] { padding: 0px 6px; }";
    rule("[role=\"segment\"]:hover", QString("color: %1; background: %2;").arg(t.text.name(), t.raised.name()));
    rule("[role=\"segment\"]:checked", QString("color: %1; font-weight: 600; border-bottom-color: %2;").arg(t.text.name(), t.accent.name()));
    rule("[role=\"segment\"]:disabled", QString("color: %1;").arg(t.mutedText.name()));
    // Critique F14: filter toggles (pill segments) are outlined, and filled with
    // Selected Fill while on, so their state reads without the tab underline.
    css += QString("QToolButton[role=\"segment\"][pill=\"true\"] { color: %1; background: transparent; border: 1px solid %2;"
                   " border-radius: 4px; min-height: 20px; padding: 0px 8px; }").arg(t.mutedText.name(), t.border.name());
    css += QString("QToolButton[role=\"segment\"][pill=\"true\"]:hover { color: %1; border-color: %2; }").arg(t.text.name(), borderHover(scheme, t).name());
    css += QString("QToolButton[role=\"segment\"][pill=\"true\"]:checked { color: %1; background: %2; border-color: %3; font-weight: 600; }")
               .arg(t.text.name(), sel.name(), blend(t.panel, t.accent, 0.55).name());
    css += QString("QLabel[mutedNote=\"true\"] { color: %1; }").arg(t.mutedText.name());
    // caution: outlined, never filled
    rule("[role=\"caution\"]", QString("color: %1; background: transparent; border: 1px solid %2;").arg(t.cautionText.name(), cautionEdge.name()));
    // Critique F17: quiet at rest; the hover rule below brings the caution back.
    rule("[role=\"caution\"][quiet=\"true\"]", QString("color: %1; border-color: transparent;").arg(t.mutedText.name()));
    rule("[role=\"caution\"]:hover", QString("background: %1; border-color: %2;").arg(cautionHover.name(), t.cautionText.name()));
    rule("[role=\"caution\"]:pressed", QString("background: %1;").arg(blend(t.panel, t.cautionText, 0.16).name()));
    rule("[role=\"caution\"]:disabled", QString("color: %1; border-color: %2;").arg(t.mutedText.name(), t.border.name()));
    // help: quiet
    rule("[role=\"help\"]", QString("color: %1; background: transparent; border: 1px solid transparent;").arg(t.mutedText.name()));
    rule("[role=\"help\"]:hover", QString("color: %1; background: %2;").arg(t.text.name(), t.raised.name()));
    rule("[role=\"help\"]:checked", QString("color: %1; background: %2;").arg(t.text.name(), sel.name()));
    // Joined boxes (Load + | Load -): square inner corners and one seam.
    rule("[role][joined=\"left\"]", QString("border-top-right-radius: 0px; border-bottom-right-radius: 0px; border-right: 1px solid %1;").arg(t.border.name()));
    rule("[role][joined=\"right\"]", "border-top-left-radius: 0px; border-bottom-left-radius: 0px;");
    // Compact quiet buttons (Editor breadcrumbs) keep their old size and no menu arrow.
    rule("[role][compact=\"true\"]", "min-height: 0px; padding: 1px 3px; border: none;");
    css += "QToolButton[role][compact=\"true\"]::menu-indicator { image: none; width: 0px; }";
    // Status-bar buttons (camera Commit, Design checks) sit in the bar's chip row.
    // QStatusBar sizes itself from hidden permanent widgets too, so a full-height
    // button there would grow the bar in every workspace.
    css += "QStatusBar QPushButton[role] { min-height: 0px; padding-top: 0px; padding-bottom: 0px; }";
    // Menu buttons keep a small indicator, not Fusion's bevelled arrow box.
    css += "QPushButton[role]::menu-indicator { subcontrol-position: right center; subcontrol-origin: padding; left: -2px; }";
    // Group captions, as the ribbon group labels.
    css += QString("QLabel[groupCaption=\"true\"] { color: %1; font-size: 10.5px; font-weight: 600; }").arg(t.mutedText.name());
    // Tones for small status chips (Design checks).
    rule("[role][tone=\"error\"]", QString("color: %1;").arg(t.cautionText.name()));
    rule("[role][tone=\"warning\"]", QString("color: %1;").arg(warningInk(scheme, t).name()));
    css += QString("QLabel[tone=\"error\"] { color: %1; }"
                   "QLabel[tone=\"warning\"] { color: %2; }"
                   "QLabel[tone=\"muted\"] { color: %3; }")
               .arg(t.cautionText.name(), warningInk(scheme, t).name(), t.mutedText.name());
    // Evolve's session toolbars: groups split by the ribbon's 1 px group rule,
    // and Search actions drawn as a field with its shortcut chip.
    css += QString("QToolBar#workflow::separator, QToolBar#workspace::separator { background: %1; width: 1px; margin: 6px 6px; }"
                   "QToolBar#workflow QLabel#runCountLabel { color: %2; padding: 0px 6px 0px 2px; }"
                   "QPushButton[role][searchField=\"true\"] { color: %2; background: %3; border: 1px solid %1; text-align: left; min-width: 190px; padding-right: 96px; }"
                   "QPushButton[role][searchField=\"true\"]:hover { color: %4; background: %3; border-color: %5; }"
                   "QLabel[shortcutChip=\"true\"] { color: %2; background: %6; border: 1px solid %1; border-radius: 3px; padding: 0px 4px; font-size: 11px; }")
               .arg(t.border.name(), t.mutedText.name(), t.panel.name(), t.text.name(), borderHover(scheme, t).name(), t.raised.name());
    // Stability tabs, as designRibbonTabs.
    css += QString("QTabBar[accentTabs=\"true\"]::tab { color: %1; background: transparent; border: none; border-bottom: 2px solid transparent; padding: 4px 10px; }"
                   "QTabBar[accentTabs=\"true\"]::tab:hover { color: %2; background: %3; }"
                   "QTabBar[accentTabs=\"true\"]::tab:selected { color: %2; font-weight: 600; border-bottom-color: %4; }")
               .arg(t.mutedText.name(), t.text.name(), t.raised.name(), t.accent.name());
    return css;
}
}

QList<Theme::RolePair> Theme::roleTextPairs(Scheme scheme)
{
    const auto &t = tokens(scheme);
    const QColor sel = selectedFill(scheme), hover = accentHover(t);
    QList<RolePair> out{
        {"primary", "idle", readableOn(t.accent), t.accent},
        {"primary", "hover", readableOn(hover), hover},
        {"command", "idle", t.text, t.raised},
        {"command", "hover", t.text, raisedHover(scheme, t)},
        {"command", "checked", t.text, sel},
        {"apply", "idle", t.mutedText, t.raised},
        {"apply", "hover", t.text, t.raised},
        {"apply", "dirty", t.text, sel},
        {"segment", "checked", t.text, t.panel},
        {"segment", "hover", t.text, t.raised},
        {"caution", "hover", t.cautionText, blend(t.panel, t.cautionText, 0.12)},
        {"caution", "pressed", t.cautionText, blend(t.panel, t.cautionText, 0.16)},
        {"help", "hover", t.text, t.raised},
        {"help", "checked", t.text, sel},
    };
    // Transparent states take the ground they sit on: a dock panel or the window.
    const QList<std::pair<QColor, QString>> grounds{{t.panel, "panel"}, {t.window, "window"}};
    for (const auto &[ground, where] : grounds) {
        out << RolePair{"segment", "idle on " + where, t.mutedText, ground}
            << RolePair{"caution", "idle on " + where, t.cautionText, ground}
            << RolePair{"help", "idle on " + where, t.mutedText, ground}
            << RolePair{"tone=warning", "on " + where, warningInk(scheme, t), ground}
            << RolePair{"groupCaption", "on " + where, t.mutedText, ground};
    }
    return out;
}

void Theme::apply(QApplication &app)
{
    if (!app.property("focusRingInstalled").toBool()) {
        app.setProperty("focusRingInstalled", true);
        auto ring = new FocusRing(&app);
        QObject::connect(&app, &QApplication::focusChanged, ring, [ring](QWidget *old, QWidget *now) { ring->focusChanged(old, now); });
    }
    if(!app.property("motionStyle").toBool() && (!app.style() || app.style()->objectName().compare("fusion",Qt::CaseInsensitive)!=0))app.setStyle("Fusion");
    const auto &t = tokens(current());
    QPalette palette;
    palette.setColor(QPalette::Window, t.window);
    palette.setColor(QPalette::WindowText, t.text);
    palette.setColor(QPalette::Base, t.panel);
    palette.setColor(QPalette::AlternateBase, t.raised);
    palette.setColor(QPalette::Text, t.text);
    palette.setColor(QPalette::Button, t.raised);
    palette.setColor(QPalette::ButtonText, t.text);
    // Bevel roles follow the theme border; the default Shadow is black, which Fusion
    // draws as a heavy edge on unselected tabs in Light (QA-029).
    palette.setColor(QPalette::Light, t.panel);
    palette.setColor(QPalette::Midlight, t.raised);
    palette.setColor(QPalette::Mid, t.border);
    palette.setColor(QPalette::Dark, t.border.darker(110));
    palette.setColor(QPalette::Shadow, t.border.darker(120));
    palette.setColor(QPalette::ToolTipBase, t.raised);
    palette.setColor(QPalette::ToolTipText, t.text);
    palette.setColor(QPalette::Highlight, t.accent);
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::Link, t.accent);
    palette.setColor(QPalette::PlaceholderText, t.mutedText);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        palette.setColor(QPalette::Disabled, role, t.mutedText);
    app.setPalette(palette);
    app.setStyleSheet(QString(
        "QToolTip { color: %1; background: %2; border: 1px solid %3; }"
        "QWidget#dockTitle { background: %2; }"
        "QToolButton[inspectorSection=\"true\"] { text-align: left; font-weight: 600; background: %2; padding: 3px; }"
        "QWidget#inspectorEnergyTrace { background: %2; border-radius: 4px; }"
        "QTreeWidget#modelTree::item { padding: 2px 3px; }"
        "QWidget#shellHeader { background: %2; }"
        "QToolButton#ribbonSearch { background: %2; border: 1px solid %3; border-radius: 4px; }"
        "QToolButton { border-radius: 4px; padding: 4px; }"
        "QToolButton:hover { background: %3; }"
        "QToolButton:checked { background: %3; }"
        "QTabBar::tab { padding: 4px 6px; }"
        "QTabBar::tab:selected { background: %2; }"
        "QStatusBar QLabel[statusChip=\"true\"] { background: %2; border-radius: 4px; padding: 3px; }")
        .arg(t.text.name(), t.raised.name(), t.border.name())+
        QString("QWidget[ribbonGroup=\"true\"] { border-right: 1px solid %3; }"
        "QTabBar#designRibbonTabs::tab { color: %4; background: transparent; border-bottom: 2px solid transparent; }"
        "QTabBar#designRibbonTabs::tab:hover { color: %1; background: %2; }"
        "QTabBar#designRibbonTabs::tab:selected { color: %1; background: transparent; border-bottom-color: %5; }"
        "QTabBar#designRibbonTabs::tab:disabled { color: rgba(%8,%9,%10,128); }"
        "QTabBar#designRibbonTabs[hasSketchTab=\"true\"]::tab:last { color: %6; }"
        "QTabBar#designRibbonTabs[hasSketchTab=\"true\"]::tab:last:selected { border-bottom-color: %6; }"
        "QTabBar#designRibbonTabs[hasSketchTab=\"true\"]::tab:last:hover { color: %1; background: %2; }"
        "QMainWindow > QTabBar::tab { color: %4; border-top: 2px solid transparent; }"
        "QMainWindow > QTabBar::tab:hover { background: %2; }"
        "QMainWindow > QTabBar::tab:selected { color: %1; background: %7; border-top-color: %5; }"
        "QWidget#viewportHud QToolButton { icon-size: 20px; }"
        "QWidget#viewportHud QToolButton:hover { background: %2; }"
        "QWidget#viewportHud QToolButton:checked { background: %11; }"
        // D-244: the fixed workspace bar; the current workspace is text plus a fill.
        "QWidget#workspaceBar { background: %7; border-bottom: 1px solid %3; }"
        "QWidget#workspaceBar QToolButton[workspaceButton=\"true\"] { padding: 3px 10px; font-weight: 600; color: %4; border: 1px solid transparent; }"
        // D-252: MotionStyle paints these hover fills, fading them; the sheet keeps the text colour.
        "QWidget#workspaceBar QToolButton[workspaceButton=\"true\"]:hover { color: %1; background: transparent; }"
        "QWidget#workspaceBar QToolButton[workspaceButton=\"true\"]:checked { color: %1; background: %11; }"
        "QWidget#workspaceBar QToolButton[workspaceButton=\"true\"]:focus { border: 1px solid %5; }"
        "QWidget#workspaceLiveModelRow QLabel[mutedText=\"true\"] { color: %4; }"
        "QLabel#workspaceLiveModel { border: 1px solid transparent; border-radius: 3px; padding: 0px 2px; }"
        "QLabel#workspaceLiveModel:focus { border-color: %5; }"
        "QLabel#commandLabel { color: %5; }"
        // D-244: Evolve's panel rail and its Console/History strip. Selected
        // is a fill with an accent edge; keyboard focus is an accent border.
        "QFrame#evolvePanelRail { background: %7; border-left: 1px solid %3; }"
        "QFrame#evolvePanelRail QScrollArea, QWidget#evolveRailSecondaryList { background: transparent; }"
        "QFrame#evolveRailDivider { color: %3; }"
        // D-310: the slim tabs that stand for closed panels until a model loads.
        "QFrame[edgeStrip=\"left\"] { background: %7; border-right: 1px solid %3; }"
        "QFrame[edgeStrip=\"right\"] { background: %7; border-left: 1px solid %3; }"
        "QPushButton[railRow=\"true\"] { text-align: left; padding: 5px 8px 5px 6px; color: %1; background: transparent;"
        " border: 1px solid transparent; border-left: 3px solid transparent; border-radius: 3px; }"
        "QFrame#evolvePanelRail[compact=\"true\"] QPushButton[railRow=\"true\"] { padding-top: 3px; padding-bottom: 3px; }"
        "QPushButton[railRow=\"true\"]:checked { background: %11; border-left-color: %5; }"
        "QPushButton[railRow=\"true\"]:focus { border-color: %5; }"
        "QPushButton[railRow=\"true\"]:disabled { color: %4; }"
        "QToolBar#evolveDrawerHeader { background: %7; border-top: 1px solid %3; spacing: 4px; padding: 1px 4px; }"
        "QToolBar#evolveDrawerHeader QToolButton { padding: 3px 8px; color: %1; border: 1px solid transparent; border-top: 2px solid transparent; }"
        "QToolBar#evolveDrawerHeader QToolButton:hover { background: transparent; }"
        "QToolBar#evolveDrawerHeader QToolButton:checked { background: %11; border-top-color: %5; }"
        "QToolBar#evolveDrawerHeader QToolButton:focus { border-color: %5; }")
        .arg(t.text.name()).arg(t.raised.name()).arg(t.border.name()).arg(t.mutedText.name())
        .arg(t.accent.name()).arg(t.finish.name()).arg(t.panel.name())
        .arg(t.mutedText.red()).arg(t.mutedText.green()).arg(t.mutedText.blue()).arg(selectedFill(current()).name())+
        // D-244: Design's document strip. The name is prominent; its state is
        // text in a chip, and a warning state keeps the text colour and marks
        // the chip's edge, so the state reads without colour.
        QString("QLabel[documentName=\"true\"] { color: %1; font-weight: 600; padding: 0px 2px; border: 1px solid transparent; border-radius: 3px; }"
        "QLabel[documentName=\"true\"]:focus { border-color: %4; }"
        "QLabel[documentState=\"true\"] { color: %2; border: 1px solid %3; border-radius: 3px; padding: 1px 6px; }"
        "QLabel[documentState=\"true\"][tone=\"warning\"] { color: %1; border-color: %5; }"
        "QLabel[documentState=\"true\"][tone=\"good\"] { color: %1; border-color: %4; }"
        "QWidget#designDocumentStrip { border-bottom: 1px solid %3; }"
        "QToolButton[finishSketch=\"true\"] { color: %6; font-weight: 600; }")
        .arg(t.text.name(),t.mutedText.name(),t.border.name(),t.accent.name(),t.warning.name(),t.finish.name())+
        roleStyleSheet(current())+
        // D-252: while a SelectionIndicator travels to a control, that
        // control's resting mark is hidden; at rest these rules never match.
        QString("QWidget#workspaceBar QToolButton[workspaceButton=\"true\"][motionTransit=\"true\"]:checked { background: transparent; }"
        "QPushButton[railRow=\"true\"][motionTransit=\"true\"]:checked { border-left-color: transparent; }"
        "QToolBar#evolveDrawerHeader QToolButton[motionTransit=\"true\"]:checked { border-top-color: transparent; }"
        "QTabBar#designRibbonTabs[motionTransit=\"true\"]::tab:selected { border-bottom-color: transparent; }"
        "QTabBar#designRibbonTabs[motionTransit=\"true\"][hasSketchTab=\"true\"]::tab:last:selected { border-bottom-color: transparent; }"));
    // Icons are rasterized with the current text colour; replace them on a live switch.
    for(auto widget:app.allWidgets()) {
        for(auto action:widget->findChildren<QAction *>()) {
            const auto name=action->property("themeIcon").toString();
            if(!name.isEmpty())action->setIcon(icon(name));
        }
        const auto name=widget->property("themeIcon").toString();
        if(!name.isEmpty()) {
            if(auto button=qobject_cast<QAbstractButton *>(widget))themed(button,name);
            if(auto label=qobject_cast<QLabel *>(widget))themed(label,name,label->property("themeIconSize").isValid()?label->property("themeIconSize").toInt():16);
            if(qobject_cast<QDockWidget *>(widget) || qobject_cast<QDialog *>(widget))widget->setWindowIcon(icon(name));
        }
        const auto refresh=[](auto *item) {
            const QString rowIcon=item?item->data(IconRole).toString():QString();
            if(!rowIcon.isEmpty())item->setIcon(icon(rowIcon));
        };
        if(auto list=qobject_cast<QListWidget *>(widget))
            for(int i=0;i<list->count();++i)refresh(list->item(i));
        if(auto table=qobject_cast<QTableWidget *>(widget))
            for(int r=0;r<table->rowCount();++r)for(int c=0;c<table->columnCount();++c)refresh(table->item(r,c));
        if(auto combo=qobject_cast<QComboBox *>(widget))
            for(int i=0;i<combo->count();++i) {
                const QString rowIcon=combo->itemData(i,IconRole).toString();
                if(!rowIcon.isEmpty())combo->setItemIcon(i,icon(rowIcon));
            }
        widget->update();
    }
}

static double channel(double c) { c /= 255.0; return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
static double luminance(const QColor &c) { return 0.2126 * channel(c.red()) + 0.7152 * channel(c.green()) + 0.0722 * channel(c.blue()); }
double Theme::contrast(const QColor &a, const QColor &b)
{
    const double la = luminance(a), lb = luminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}

// FIX-437: the feature icons have fixed colours, chosen for a dark panel. An
// icon drawn in a dark ink stands on a light ground, where each fixed colour
// keeps its hue and darkens until it reads as clearly. 6:1 on the panel is
// enough: it leaves 3:1 on the Browser, which the viewport shows through.
static QByteArray inkedFor(QByteArray svg, const QColor &ink)
{
    if (Theme::contrast(ink, light.panel) < Theme::contrast(ink, dark.panel)) return svg;
    static const QRegularExpression fixed("(?<=\")#[0-9a-fA-F]{6}(?=\")");
    const QString text = QString::fromUtf8(svg);
    QString out;
    qsizetype from = 0;
    for (auto it = fixed.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        QColor c(match.captured());
        const double wanted = qMin(6.0, Theme::contrast(c, dark.panel));
        // The ground colour itself fills the hollow handles of the sketch icons.
        if (wanted < 1.5) c = light.panel;
        else
            for (float h, s, l; Theme::contrast(c, light.panel) < wanted;) {
                c.getHslF(&h, &s, &l);
                c = QColor::fromHslF(qMax(0.f, h), s, qMax(0.f, l - 0.01f)).toRgb();
            }
        out += text.mid(from, match.capturedStart() - from) + c.name();
        from = match.capturedEnd();
    }
    return (out + text.mid(from)).toUtf8();
}

// The icon's file with its colours set for `color`; empty when there is none.
static QByteArray inkedSvg(const QString &name, const QColor &color)
{
    QString path = ":/icons/lucide/" + name + ".svg";
    if (!QFile::exists(path)) path = ":/icons/evolver/" + name + ".svg";
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QByteArray svg = inkedFor(file.readAll(), color);
    return svg.replace("currentColor", color.name().toLatin1());
}

QPixmap Theme::drawing(const QString &name, int size, qreal dpr)
{
    QSvgRenderer renderer(inkedSvg(name, tokens(current()).text).replace("stroke-width=\"1.6\"", "stroke-width=\"1.1\""));
    if (!renderer.isValid()) return {};
    QPixmap pixmap(QSize(size, size) * dpr);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    renderer.render(&painter);
    painter.end();
    pixmap.setDevicePixelRatio(dpr);
    return pixmap;
}

QIcon Theme::icon(const QString &name, const QColor &color)
{
    static QHash<QString, QIcon> cache;
    const QString key = name + color.name();
    if (auto it = cache.find(key); it != cache.end()) return *it;
    const QByteArray svg = inkedSvg(name, color);
    if (svg.isEmpty()) return {};
    QSvgRenderer renderer(svg);
    if (!renderer.isValid()) return {};

    QIcon result;
    for (int size : {16, 20, 24, 32})
        for (qreal dpr : {1.0, 1.5, 2.0, 3.0}) {
            QPixmap pixmap(QSize(size, size) * dpr);
            pixmap.fill(Qt::transparent);
            QPainter painter(&pixmap);
            renderer.render(&painter);
            painter.end();
            pixmap.setDevicePixelRatio(dpr);
            result.addPixmap(pixmap);
        }
    cache.insert(key, result);
    return result;
}
QIcon Theme::icon(const QString &name) { return icon(name, tokens(current()).text); }

QColor Theme::selectedFill(Scheme scheme)
{
    const auto &t = tokens(scheme);
    const float a = scheme == Scheme::Dark ? 0.32f : 0.18f;
    return QColor::fromRgbF(t.panel.redF() * (1 - a) + t.accent.redF() * a,
                            t.panel.greenF() * (1 - a) + t.accent.greenF() * a,
                            t.panel.blueF() * (1 - a) + t.accent.blueF() * a);
}

QColor Theme::readableOn(const QColor &background)
{
    const QColor candidates[] = {tokens(Scheme::Dark).text, tokens(Scheme::Light).text, QColor(Qt::white), QColor(Qt::black)};
    QColor best = candidates[0];
    double score = 0;
    for (const QColor &c : candidates) {
        const double s = contrast(c, background);
        if (s > score) {
            score = s;
            best = c;
        }
    }
    return best;
}

namespace {
// FIX-440: Fusion's own arrow is near black in both themes, and an icon set on
// this 12 px wide button is shrunk to 6 px. The arrow is painted over the
// button instead, at the size and in the ink of the other icons.
class OverflowArrow : public QObject {
public:
    explicit OverflowArrow(QToolButton *button) : QObject(button), button(button)
    {
        button->setIcon({});
        button->installEventFilter(this);
    }
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() != QEvent::Paint || painting) return false;
        painting = true;
        QCoreApplication::sendEvent(button, event);   // the button's own paint: its hover and pressed fill
        painting = false;
        QRect at(0, 0, 16, 16);
        at.moveCenter(button->rect().center());
        const auto bar = qobject_cast<QToolBar *>(button->parentWidget());
        QPainter p(button);
        Theme::icon(bar && bar->orientation() == Qt::Vertical ? "chevrons-down" : "chevrons-right").paint(&p, at);
        return true;
    }
private:
    QToolButton *button;
    bool painting = false;
};
}

void Theme::setOverflow(QWidget *bar, const QString &name)
{
    auto tools = qobject_cast<QToolBar *>(bar);
    auto more = bar->findChild<QToolButton *>(tools ? "qt_toolbar_ext_button" : "qt_menubar_ext_button", Qt::FindDirectChildrenOnly);
    if (!more) return;
    more->setAccessibleName(name);
    more->setToolTip(name);
    new OverflowArrow(more);
    // Qt sets its own arrow again when the bar turns.
    if (tools) QObject::connect(tools, &QToolBar::orientationChanged, more, [more] { more->setIcon({}); });
}

void Theme::themed(QAction *action, const QString &name)
{
    action->setProperty("themeIcon", name);
    action->setIcon(icon(name));
}

void Theme::themed(QLabel *label, const QString &name, int size)
{
    label->setProperty("themeIcon", name);
    label->setProperty("themeIconSize", size);
    label->setPixmap(icon(name).pixmap(size, size));
}

void Theme::themed(QListWidgetItem *item, const QString &name)
{
    item->setData(IconRole, name);
    item->setIcon(icon(name));
}

void Theme::themed(QTableWidgetItem *item, const QString &name)
{
    item->setData(IconRole, name);
    item->setIcon(icon(name));
}

void Theme::themed(QComboBox *combo, int index, const QString &name)
{
    combo->setItemData(index, name, IconRole);
    combo->setItemIcon(index, icon(name));
}

namespace {
// The icon of a role button: coloured for the role, with checked (On) pixmaps
// in the text colour for checkable roles, and 2 px of transparent margin on the
// label side so the fixed 4 px Qt leaves between icon and text becomes the
// 6 px D-253 asks for.
// Pads an icon with transparent columns on the label side. Qt's style-sheet
// buttons draw the label about 2 px after the icon (0 px with the icon
// trailing) whatever the style says, so the 6 px gap is carried by the pixmap.
QIcon padIcon(const QIcon &icon, int pad, bool trailing)
{
    QIcon result;
    for (int size : {16, 20, 24})
        for (qreal dpr : {1.0, 1.5, 2.0, 3.0})
            for (auto state : {QIcon::Off, QIcon::On}) {
                const QPixmap glyph = icon.pixmap(QSize(size, size), dpr, QIcon::Normal, state);
                QPixmap padded(QSize(size + pad, size) * dpr);
                padded.fill(Qt::transparent);
                padded.setDevicePixelRatio(dpr);
                QPainter p(&padded);
                p.drawPixmap(QPointF(trailing ? pad : 0, 0), glyph);
                p.end();
                result.addPixmap(padded, QIcon::Normal, state);
            }
    return result;
}

// The label-side pad for a role button with an icon and a label, measured on
// Qt 6 Fusion with the role style sheet: leading icons get 4 (2 drawn + 4 =
// 6 px), trailing push buttons 5 (Qt draws the label flush), list rows 2
// (text-align: left keeps Qt's 4 px).
int labelPad(const QAbstractButton *button)
{
    if (button->property("listRow").toBool()) return 2;
    if (button->property("iconSide").toString() == QLatin1String("trailing")) return qobject_cast<const QPushButton *>(button) ? 5 : 4;
    // A QToolBar's tool button adds Qt's own spacing after the icon: with 4
    // the Run and Refine labels sat 8.7 px from the icon (limit 3-8).
    if (button->property("toolbarRole").toBool()) return 3;
    return 4;
}

QIcon roleIcon(const QString &name, const QString &role, bool idleApply, int pad, bool trailing)
{
    const auto scheme = Theme::current();
    const auto &t = Theme::tokens(scheme);
    QColor normal = t.text, on = t.text;
    if (role == QLatin1String("primary")) normal = on = Theme::readableOn(t.accent);
    else if (role == QLatin1String("caution")) normal = on = t.cautionText;
    else if (role == QLatin1String("segment") || role == QLatin1String("help")) normal = t.mutedText;
    else if (role == QLatin1String("apply") && idleApply) normal = t.mutedText;
    const QIcon a = Theme::icon(name, normal), b = Theme::icon(name, on);
    if (pad <= 0) {
        if (normal == on) return a;
        QIcon both;
        for (int size : {16, 20, 24})
            for (qreal dpr : {1.0, 1.5, 2.0, 3.0}) {
                both.addPixmap(a.pixmap(QSize(size, size), dpr), QIcon::Normal, QIcon::Off);
                both.addPixmap(b.pixmap(QSize(size, size), dpr), QIcon::Normal, QIcon::On);
            }
        return both;
    }
    QIcon both;
    for (int size : {16, 20, 24})
        for (qreal dpr : {1.0, 1.5, 2.0, 3.0}) {
            both.addPixmap(a.pixmap(QSize(size, size), dpr), QIcon::Normal, QIcon::Off);
            both.addPixmap(b.pixmap(QSize(size, size), dpr), QIcon::Normal, QIcon::On);
        }
    return padIcon(both, pad, trailing);
}

void repolish(QWidget *w)
{
    w->style()->unpolish(w);
    w->style()->polish(w);
    w->update();
}

void refreshRoleIcon(QAbstractButton *button)
{
    const QString name = button->property("themeIcon").toString();
    if (name.isEmpty()) return;
    QString role = button->property("role").toString();
    // Critique F17: a quiet caution control draws a muted icon until it is hot.
    if (button->property("quiet").toBool() && !button->property("quietHot").toBool()) role = QStringLiteral("help");
    if (role.isEmpty()) {
        // The primaryAction alias: the primary ink, Qt's own spacing (reference geometry).
        button->setIcon(button->property("primaryAction").toBool() ? roleIcon(name, QStringLiteral("primary"), false, 0, false)
                                                                   : Theme::icon(name));
        return;
    }
    // A toolbar tool button keeps its action's text for menus and accessibility
    // without painting it; only a painted label takes the label-side padding.
    const auto tool = qobject_cast<const QToolButton *>(button);
    const bool hasText = !button->text().isEmpty() && !(tool && tool->toolButtonStyle() == Qt::ToolButtonIconOnly);
    const bool trailing = button->property("iconSide").toString() == QLatin1String("trailing");
    const int edge = qMax(16, button->iconSize().height()), pad = hasText ? labelPad(button) : 0;
    button->setIcon(roleIcon(name, role, !button->property("dirty").toBool(), pad, trailing));
    button->setIconSize(QSize(edge + pad, edge));
}
}

namespace {
// A tool button showing its default action takes the action's icon on every
// change of the action; the padded copy is put back after Qt has done so.
void padActionIcon(QToolButton *tool)
{
    auto *action = tool->defaultAction();
    if (!action || action->icon().isNull() || tool->text().isEmpty() || tool->property("role").toString().isEmpty()) return;
    if (tool->property("iconSide").toString().isEmpty()) {
        tool->setProperty("iconSide", QStringLiteral("leading"));
        tool->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        repolish(tool);
    }
    const int pad = labelPad(tool);
    tool->setIcon(padIcon(action->icon(), pad, tool->property("iconSide").toString() == QLatin1String("trailing")));
    tool->setIconSize(QSize(16 + pad, 16));
}
}

void Theme::themed(QAbstractButton *button, const QString &name)
{
    button->setProperty("themeIcon", name);
    refreshRoleIcon(button);
}

void Theme::setRole(QAbstractButton *button, const QString &role, const QString &iconName)
{
    if (!button) return;
    button->setProperty("role", role);
    auto tool = qobject_cast<QToolButton *>(button);
    if (!iconName.isEmpty()) {
        if (button->property("iconSide").toString() != QLatin1String("trailing"))
            button->setProperty("iconSide", button->text().isEmpty() ? QString() : QStringLiteral("leading"));
        if (tool && !button->text().isEmpty()) tool->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        if (button->iconSize().height() > 16 || button->iconSize().height() < 16) button->setIconSize(QSize(16, 16));
    }
    if (tool && iconName.isEmpty() && tool->toolButtonStyle() == Qt::ToolButtonIconOnly && !tool->text().isEmpty()
        && tool->icon().isNull())
        tool->setToolButtonStyle(Qt::ToolButtonTextOnly);
    const bool iconOnly = !iconName.isEmpty() && button->text().isEmpty();
    button->setProperty("iconOnly", iconOnly);
    if (tool) tool->setAutoRaise(false);
    if (auto push = qobject_cast<QPushButton *>(button)) push->setFlat(false);
    // Natural width in rows; only list rows stretch.
    auto policy = button->sizePolicy();
    if (button->property("listRow").toBool()) policy.setHorizontalPolicy(QSizePolicy::Expanding);
    else if (role != QLatin1String("apply")) policy.setHorizontalPolicy(QSizePolicy::Maximum);
    button->setSizePolicy(policy);
    if (iconOnly && role == QLatin1String("help")) button->setFixedSize(28, 28);
    if (tool && iconName.isEmpty() && tool->defaultAction()) {
        // The action's icon may be themed later (Shell sets the chrome icons after the panels).
        padActionIcon(tool);
        if (!tool->property("roleActionIcon").toBool()) {
            tool->setProperty("roleActionIcon", true);
            QObject::connect(tool->defaultAction(), &QAction::changed, tool,
                             [tool] { padActionIcon(tool); });
        }
    }
    if (!iconName.isEmpty()) themed(button, iconName);
    else if (!button->property("themeIcon").toString().isEmpty()) refreshRoleIcon(button);
    repolish(button);
}

void Theme::setListRow(QAbstractButton *button, const QString &iconName)
{
    button->setProperty("listRow", true);
    setRole(button, QStringLiteral("command"), iconName);
}

void Theme::setTrailingIcon(QAbstractButton *button, const QString &iconName)
{
    button->setProperty("iconSide", QStringLiteral("trailing"));
    button->setLayoutDirection(Qt::RightToLeft);
    if (auto tool = qobject_cast<QToolButton *>(button)) tool->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    if (button->property("role").toString().isEmpty()) button->setProperty("role", QStringLiteral("command"));
    setRole(button, button->property("role").toString(), iconName);
}

namespace {
class QuietCautionHover : public QObject {
public:
    explicit QuietCautionHover(QAbstractButton *b) : QObject(b), button(b) { b->installEventFilter(this); }
    bool eventFilter(QObject *, QEvent *e) override
    {
        bool hot = button->property("quietHot").toBool();
        switch (e->type()) {
        case QEvent::Enter: case QEvent::FocusIn: hot = true; break;
        case QEvent::Leave: case QEvent::FocusOut: hot = button->underMouse() || button->hasFocus(); break;
        default: return false;
        }
        if (hot != button->property("quietHot").toBool()) {
            button->setProperty("quietHot", hot);
            refreshRoleIcon(button);
        }
        return false;
    }
private:
    QAbstractButton *button;
};
}

void Theme::setQuietCaution(QAbstractButton *button)
{
    if (!button || button->property("quiet").toBool()) return;
    button->setProperty("quiet", true);
    new QuietCautionHover(button);
    refreshRoleIcon(button);
    repolish(button);
}

void Theme::setToolbarRole(QToolButton *tool, const QString &role, const QString &iconName, bool labelled)
{
    if (!tool) return;
    tool->setProperty("role", role);
    tool->setProperty("toolbarRole", true);
    tool->setProperty("iconOnly", !labelled);
    tool->setProperty("iconSide", labelled ? QStringLiteral("leading") : QString());
    tool->setToolButtonStyle(labelled ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
    tool->setAutoRaise(false);
    tool->setIconSize(QSize(16, 16));
    tool->setProperty("themeIcon", iconName);
    refreshRoleIcon(tool);
    // Qt draws a tool bar's own buttons at the bar's icon size and ignores the
    // button's, so without this the 16 px role icons were drawn at 24 px and
    // sat off centre (FIX-097). The width holds the label-side pad.
    if (auto bar = qobject_cast<QToolBar *>(tool->parentWidget()))
        bar->setIconSize(QSize(16 + labelPad(tool), 16));
    // QToolButton copies its default action's icon back on every change of the
    // action (enabled while the engine is busy, a theme switch); the role icon
    // is put back after Qt has done so. Qt updates its buttons before it emits
    // changed(), so no frame shows the action's own icon.
    if (tool->defaultAction() && !tool->property("toolbarRoleHooked").toBool()) {
        tool->setProperty("toolbarRoleHooked", true);
        QObject::connect(tool->defaultAction(), &QAction::changed, tool,
                         [tool] { refreshRoleIcon(tool); });
    }
    repolish(tool);
}

void Theme::styleButtonBox(QDialogButtonBox *box)
{
    if (!box) return;
    for (auto button : box->buttons()) {
        // The platform's stock icons (Linux styles add them, Windows does not)
        // are not Lucide and are not spaced; a role icon is set by name instead.
        if (button->property("themeIcon").toString().isEmpty()) button->setIcon(QIcon());
        switch (box->buttonRole(button)) {
        case QDialogButtonBox::AcceptRole:
        case QDialogButtonBox::YesRole:
        case QDialogButtonBox::ApplyRole:
            setRole(button, QStringLiteral("primary"));
            break;
        case QDialogButtonBox::DestructiveRole:
            setRole(button, QStringLiteral("caution"));
            break;
        case QDialogButtonBox::HelpRole:
            setRole(button, QStringLiteral("help"));
            break;
        default:
            setRole(button, QStringLiteral("command"));
        }
    }
    // A box with several accept-like buttons keeps one filled: the first in
    // the platform order (D-253, one primary per dialog).
    bool seen = false;
    for (auto button : box->buttons()) {
        if (button->property("role").toString() != QLatin1String("primary")) continue;
        if (seen) setRole(button, QStringLiteral("command"));
        seen = true;
    }
}

namespace {
void markDirty(QLineEdit *field, QAbstractButton *apply)
{
    const QVariant published = field->property("published");
    // With nothing published yet, any typed value is a pending edit.
    const bool dirty = published.isValid() ? field->text() != published.toString() : !field->text().isEmpty();
    if (field->property("dirty").toBool() == dirty && apply->property("dirty").isValid()) return;
    field->setProperty("dirty", dirty);
    apply->setProperty("dirty", dirty);
    apply->setText(dirty ? QStringLiteral("Apply") : QString());
    if (auto tool = qobject_cast<QToolButton *>(apply))
        tool->setToolButtonStyle(dirty ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
    apply->setProperty("iconSide", dirty ? QStringLiteral("leading") : QString());
    refreshRoleIcon(apply);
    repolish(field);
    repolish(apply);
}
}

void Theme::bindApply(QLineEdit *field, QAbstractButton *apply)
{
    if (!field || !apply) return;
    const QString name = apply->accessibleName().isEmpty()
        ? (field->accessibleName().isEmpty() ? QStringLiteral("Apply") : "Apply " + field->accessibleName())
        : apply->accessibleName();
    apply->setAccessibleName(name);
    if (apply->toolTip().isEmpty()) apply->setToolTip(name);
    field->setProperty("applyField", true);
    apply->setProperty("applyFor", QVariant::fromValue<QObject *>(field));
    apply->setText(QString());
    apply->setProperty("role", QStringLiteral("apply"));
    apply->setProperty("themeIcon", QStringLiteral("check"));
    auto policy = apply->sizePolicy();
    policy.setHorizontalPolicy(QSizePolicy::Fixed);
    policy.setVerticalPolicy(QSizePolicy::Expanding);   // the field's height
    apply->setSizePolicy(policy);
    if (auto push = qobject_cast<QPushButton *>(apply)) push->setAutoDefault(false);
    apply->setIconSize(QSize(16, 16));
    QObject::connect(field, &QLineEdit::textChanged, apply, [field, apply] { markDirty(field, apply); });
    apply->setProperty("dirty", QVariant());
    markDirty(field, apply);
    repolish(field);
}

QWidget *Theme::fusedRow(QLineEdit *field, QAbstractButton *apply)
{
    auto row = new QWidget;
    auto layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(field, 1);
    layout->addWidget(apply);
    bindApply(field, apply);
    return row;
}

void Theme::setPublished(QLineEdit *field, const QString &value)
{
    field->setProperty("published", value);
    // textChanged may not fire (the text already equals the value): re-evaluate.
    for (auto apply : field->parentWidget() ? field->parentWidget()->findChildren<QAbstractButton *>() : QList<QAbstractButton *>())
        if (apply->property("role").toString() == QLatin1String("apply") && apply->property("applyFor").value<QObject *>() == field)
            markDirty(field, apply);
}

void Theme::setCaption(QLabel *label, const QString &text)
{
    label->setText(text.toUpper());
    label->setProperty("groupCaption", true);
    repolish(label);
}
