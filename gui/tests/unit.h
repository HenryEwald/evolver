#pragma once
#include <QString>
#include <QTextStream>
#include <cmath>
#include <functional>
#include <utility>
#include <vector>

// Pure-logic tests: no moc, no window, no engine. Output matches a route's
// checks.txt, one PASS/FAIL line per check.
struct Unit {
    QString suite;
    int failures = 0, passes = 0;
    void check(bool ok, const QString &name) {
        QTextStream out(stdout);
        out << (ok ? "PASS " : "FAIL ") << suite << ": " << name << '\n';
        ok ? ++passes : ++failures;
    }
    void near(double actual, double expected, double tolerance, const QString &name) {
        const bool ok = std::isfinite(actual) && std::fabs(actual - expected) <= tolerance;
        check(ok, QString("%1 (%2 vs %3)").arg(name).arg(actual, 0, 'g', 17).arg(expected, 0, 'g', 17));
    }
};
using UnitSuite = std::function<void(Unit &)>;
std::vector<std::pair<QString, UnitSuite>> &unitSuites();
struct UnitRegistration {
    UnitRegistration(const QString &name, UnitSuite suite) { unitSuites().emplace_back(name, std::move(suite)); }
};
#define UNIT_SUITE(name) \
    static void name(Unit &); \
    static UnitRegistration name##Registration(#name, name); \
    static void name(Unit &u)
