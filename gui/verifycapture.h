#pragma once
#include <QDir>
#include <QString>
class QWidget;
namespace Verify {
// RD-20: the whole top-level window, as the user sees it.
bool captureWindow(QWidget *window, const QDir &directory, const QString &stem);
struct Share { double height = 0; double area = 0; };
Share viewportShare(const QWidget *window, const QWidget *viewport);
// The operating system's display scale for the window, read from the platform
// (GetDpiForWindow / 96 on Windows) independently of Qt; 1 elsewhere or when
// unavailable. Qt's device pixel ratio is this times QT_SCALE_FACTOR.
double systemScale(QWidget *window);
}
