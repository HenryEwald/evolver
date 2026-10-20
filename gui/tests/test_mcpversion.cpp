#include "unit.h"
#include "mcp/version.h"
#include <QRegularExpression>
UNIT_SUITE(mcpVersion)
{
    const QRegularExpression semver("^[0-9]+\\.[0-9]+\\.[0-9]+$");
    u.check(semver.match(Mcp::serverVersion()).hasMatch(), "server semantic version");
    u.check(semver.match(Mcp::catalogVersion()).hasMatch(), "catalog semantic version");
}
