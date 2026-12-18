#pragma once
#include "toolregistry.h"
#include "../actions.h"
namespace Mcp {
class SessionManager;
QJsonObject parameterSchema(const ParamSpec &);
QJsonObject actionSchema(const ActionSpec &);
// S2: an action_run parameter as command text. A JSON number is written in
// its shortest round-trip form, so 0.1 reaches the command as "0.1", the
// text the form would send, and parses to the same double.
QString actionArgText(const QJsonValue &);
void registerActionTools(ToolRegistry &,SessionManager &);
}
