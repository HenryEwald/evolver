#include "unit.h"
#include <QCoreApplication>

std::vector<std::pair<QString, UnitSuite>> &unitSuites()
{
    static std::vector<std::pair<QString, UnitSuite>> suites;
    return suites;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QString only = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
    int failures = 0, passes = 0, ran = 0;
    for (auto &[name, suite] : unitSuites()) {
        if (!only.isEmpty() && name != only) continue;
        Unit unit{name};
        suite(unit);
        failures += unit.failures; passes += unit.passes; ++ran;
    }
    QTextStream(stdout) << ran << " suites, " << passes << " passed, " << failures << " failed\n";
    return (failures || !ran) ? 1 : 0;
}
