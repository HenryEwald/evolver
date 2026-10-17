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
#include <QLabel>
#include <QDockWidget>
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

void Theme::apply(QApplication &app)
{
    if(!app.style() || app.style()->objectName().compare("fusion",Qt::CaseInsensitive)!=0)app.setStyle("Fusion");
    const auto &t = tokens(current());
    QPalette palette;
    palette.setColor(QPalette::Window, t.window);
    palette.setColor(QPalette::WindowText, t.text);
    palette.setColor(QPalette::Base, t.panel);
    palette.setColor(QPalette::AlternateBase, t.raised);
    palette.setColor(QPalette::Text, t.text);
    palette.setColor(QPalette::Button, t.raised);
    palette.setColor(QPalette::ButtonText, t.text);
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
        .arg(t.text.name(), t.raised.name(), t.border.name()));
    // Icons are rasterized with the current text colour; replace them on a live switch.
    for(auto widget:app.allWidgets()) {
        for(auto action:widget->findChildren<QAction *>()) {
            const auto name=action->property("themeIcon").toString();
            if(!name.isEmpty())action->setIcon(icon(name));
        }
        const auto name=widget->property("themeIcon").toString();
        if(!name.isEmpty()) {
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
        for (qreal dpr : {1.0, 1.5, 2.0}) {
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
