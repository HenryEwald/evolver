#pragma once
#include <QColor>
#include <QIcon>
#include <optional>
class QApplication;
namespace Theme {
enum class Scheme { Dark, Light };
struct Tokens {
    QColor window, panel, raised, border, text, mutedText, accent, selection, hover, warning, error,
           viewportTop, viewportBottom, gridMinor, gridMajor, axisX, axisY, axisZ, frontTint, backTint,
           edgeBare, edgeFixed, edgeConstraint, edgeBoundary, edgeSingle, edgeTriple, finish;
};
const Tokens &tokens(Scheme);
Scheme current();                         // follows QStyleHints::colorScheme() unless overridden
void setOverride(std::optional<Scheme>);
void apply(QApplication &);               // QPalette + small style sheet
double contrast(const QColor &a, const QColor &b);   // WCAG 2.x ratio
QIcon icon(const QString &name);          // ":/icons/lucide/<name>.svg" or ":/icons/evolver/<name>.svg", recoloured to text
QIcon icon(const QString &name, const QColor &color);
}
