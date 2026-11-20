#pragma once
#include <QJsonObject>
class QWidget;
class Shell;
QWidget *criticalFillPanel(Shell &);
QWidget *criticalFillResults(Shell &);
QJsonObject criticalFillResult(Shell &);
