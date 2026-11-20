#pragma once
#include "toolregistry.h"
#include "../actions.h"
namespace Mcp {
class SessionManager;
QJsonObject parameterSchema(const ParamSpec &);
QJsonObject actionSchema(const ActionSpec &);
void registerActionTools(ToolRegistry &,SessionManager &);
}
