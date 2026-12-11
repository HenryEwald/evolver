#pragma once
#include <QString>
#include <QStringList>
namespace Mcp {
QString serverVersion();
QString catalogVersion();
// D-258 Task 23: the initialize instructions and the guides they name.
QString serverInstructions();
QStringList instructionGuides();
constexpr const char *ServerName = "evolver";
}
