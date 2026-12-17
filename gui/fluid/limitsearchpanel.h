#pragma once
#include <QJsonObject>
class Shell;
class QWidget;
struct LimitSearchJob { QJsonObject arguments; };
QWidget *limitSearchPanel(Shell &);
QWidget *limitSearchResults(Shell &);
QJsonObject limitSearchEvidence(Shell &);
class Viewport;
class QPainter;
void paintLimitPreview(const Viewport &, QPainter &);
