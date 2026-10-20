#include "mcp/version.h"
#include <QCoreApplication>
#include <QTextStream>
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().contains("--version")) {
        QTextStream(stdout) << "evolver-mcp " << Mcp::serverVersion()
            << " catalog " << Mcp::catalogVersion() << '\n';
        return 0;
    }
    QTextStream(stderr) << "not implemented yet\n";
    return 2;
}
