#include "theme.h"
#include <QApplication>
#include <QStyleHints>
#include <QPalette>
#include <QHash>
#include <QFile>
#include <QPainter>
#include <QSvgRenderer>
#include <QStyle>
#include <QAction>
#include <QAbstractButton>
#include <QLabel>
#include <QDockWidget>
#include <QPointer>
#include <QToolBar>
#include <QToolButton>
#include <cmath>

namespace {
const Theme::Tokens dark = {
    "#1b1e24", "#22262e", "#2b3039", "#3a404b", "#e6e9ef", "#a3abb8", "#4c9aff", "#ffd21a", "#7fd3ff", "#f5a524", "#f05252",
    "#2a3140", "#11141a", "#2c323d", "#3d4552", "#e5534b", "#57ab5a", "#539bf5", "#5aa7e6", "#e69a5a",
    "#b07fe0", "#e5534b", "#39c5bb", "#539bf5", "#e0c341", "#f08a24", "#3ecf8e"
};
const Theme::Tokens light = {
    "#f3f4f6", "#ffffff", "#e9ecf0", "#c9ced6", "#1b1f24", "#5b6472", "#0a66d8", "#c98a00", "#0b7bc0", "#b26a00", "#c62828",
    "#e8edf4", "#c3ccd8", "#c9d1dc", "#a9b4c3", "#c62828", "#2e7d32", "#1565c0", "#2f7fc4", "#c4702f",
    "#b07fe0", "#e5534b", "#39c5bb", "#539bf5", "#e0c341", "#f08a24", "#147d4c"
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
    QPointer<QToolButton> target;
    bool painting = false;
    static bool styledElsewhere(const QToolButton *b)
    {
        if (b->property("workspaceButton").toBool() || b->property("primaryAction").toBool()) return true;
        const auto bar = qobject_cast<const QToolBar *>(b->parentWidget());
        return bar && bar->objectName() == QLatin1String("evolveDrawer");
    }
    void focusChanged(QWidget *, QWidget *now)
    {
        if (target) { target->removeEventFilter(this); target->update(); }
        target = nullptr;
        auto b = qobject_cast<QToolButton *>(now);
        if (!b || styledElsewhere(b)) return;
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
        p.setPen(QPen(Theme::tokens(Theme::current()).accent, 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(b->rect()).adjusted(1, 1, -1, -1), 3, 3);
        return true;
    }
};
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
        "QToolButton { border-radius: 4px; padding: 4px; }"
        "QToolButton:hover { background: %3; }"
        "QToolButton:checked { background: %3; }"
        "QTabBar::tab { padding: 4px 6px; }"
        "QTabBar::tab:selected { background: %2; }"
        "QStatusBar QLabel[statusChip=\"true\"], QWidget#cameraCommitChip { background: %2; border-radius: 4px; padding: 3px; }")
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
        "QWidget#workspaceBar QLabel[mutedText=\"true\"] { color: %4; }"
        "QWidget#workspaceBar QLabel#workspaceLiveModel { border: 1px solid transparent; border-radius: 3px; padding: 0px 2px; }"
        "QWidget#workspaceBar QLabel#workspaceLiveModel:focus { border-color: %5; }"
        // D-244: Evolve's panel rail and its Console/History strip. Selected
        // is a fill with an accent edge; keyboard focus is an accent border.
        "QFrame#evolvePanelRail { background: %7; border-left: 1px solid %3; }"
        "QFrame#evolvePanelRail QScrollArea, QWidget#evolveRailSecondaryList { background: transparent; }"
        "QFrame#evolveRailDivider { color: %3; }"
        "QPushButton[railRow=\"true\"] { text-align: left; padding: 5px 8px 5px 6px; color: %1; background: transparent;"
        " border: 1px solid transparent; border-left: 3px solid transparent; border-radius: 3px; }"
        "QFrame#evolvePanelRail[compact=\"true\"] QPushButton[railRow=\"true\"] { padding-top: 3px; padding-bottom: 3px; }"
        "QPushButton[railRow=\"true\"]:checked { background: %11; border-left-color: %5; }"
        "QPushButton[railRow=\"true\"]:focus { border-color: %5; }"
        "QPushButton[railRow=\"true\"]:disabled { color: %4; }"
        "QToolBar#evolveDrawer { background: %7; border-top: 1px solid %3; spacing: 4px; padding: 1px 4px; }"
        "QToolBar#evolveDrawer QToolButton { padding: 3px 8px; color: %1; border: 1px solid transparent; border-top: 2px solid transparent; }"
        "QToolBar#evolveDrawer QToolButton:hover { background: transparent; }"
        "QToolBar#evolveDrawer QToolButton:checked { background: %11; border-top-color: %5; }"
        "QToolBar#evolveDrawer QToolButton:focus { border-color: %5; }")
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
        "QToolButton[finishSketch=\"true\"] { color: %6; font-weight: 600; }"
        // D-244 stage 5: Apply and open Evolve is the strip's one filled action.
        "QToolButton[primaryAction=\"true\"] { color: white; background: %4; border: 1px solid %4; border-radius: 4px; padding: 3px 10px; font-weight: 600; }"
        "QToolButton[primaryAction=\"true\"]:hover { background: %4; border-color: %1; }"
        "QToolButton[primaryAction=\"true\"]:focus { border: 2px solid %1; }"
        "QToolButton[primaryAction=\"true\"]:disabled { color: %2; background: transparent; border-color: %3; }")
        .arg(t.text.name(),t.mutedText.name(),t.border.name(),t.accent.name(),t.warning.name(),t.finish.name())+
        // D-252: while a SelectionIndicator travels to a control, that
        // control's resting mark is hidden; at rest these rules never match.
        QString("QWidget#workspaceBar QToolButton[workspaceButton=\"true\"][motionTransit=\"true\"]:checked { background: transparent; }"
        "QPushButton[railRow=\"true\"][motionTransit=\"true\"]:checked { border-left-color: transparent; }"
        "QToolBar#evolveDrawer QToolButton[motionTransit=\"true\"]:checked { border-top-color: transparent; }"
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
            if(auto button=qobject_cast<QAbstractButton *>(widget))button->setIcon(icon(name));
            if(auto label=qobject_cast<QLabel *>(widget))label->setPixmap(icon(name).pixmap(16,16));
            if(auto dock=qobject_cast<QDockWidget *>(widget))dock->setWindowIcon(icon(name));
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

QIcon Theme::icon(const QString &name, const QColor &color)
{
    static QHash<QString, QIcon> cache;
    const QString key = name + color.name();
    if (auto it = cache.find(key); it != cache.end()) return *it;
    QString path = ":/icons/lucide/" + name + ".svg";
    if (!QFile::exists(path)) path = ":/icons/evolver/" + name + ".svg";
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QIcon();
    QByteArray svg = file.readAll();
    svg.replace("currentColor", color.name().toLatin1());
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

void Theme::themed(QAction *action, const QString &name)
{
    action->setProperty("themeIcon", name);
    action->setIcon(icon(name));
}

void Theme::themed(QAbstractButton *button, const QString &name)
{
    button->setProperty("themeIcon", name);
    button->setIcon(icon(name));
}
