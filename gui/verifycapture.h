#pragma once
#include <QDir>
#include <QString>
class QWidget;
namespace Verify {
// RD-20: the whole top-level window, as the user sees it.
bool captureWindow(QWidget *window, const QDir &directory, const QString &stem);
struct Share { double height = 0; double area = 0; };
Share viewportShare(const QWidget *window, const QWidget *viewport);
}
