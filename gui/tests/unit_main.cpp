#include "unit.h"
#include "assist/fixledger.h"
#include <QApplication>
#include <QThread>

std::vector<std::pair<QString, UnitSuite>> &unitSuites()
{
    static std::vector<std::pair<QString, UnitSuite>> suites;
    return suites;
}

int main(int argc, char **argv)
{
    // D-259 Task 12: a stand-in for evolver-cadimport (exit code, delay and
    // stderr from the environment) for the ImportJob helper tests.
    if (argc > 1 && QByteArray(argv[1]) == "--stub-cadimport") {
        QThread::msleep(qEnvironmentVariableIntValue("EVOLVER_STUB_SLEEP"));
        QTextStream(stderr) << qEnvironmentVariable("EVOLVER_STUB_MESSAGE") << '\n';
        return qEnvironmentVariableIntValue("EVOLVER_STUB_EXIT");
    }
    QApplication app(argc, argv);
    const auto arguments=app.arguments();
    if (arguments.value(1)=="--merge-ledger") {
        if (arguments.size()<4) {
            QTextStream(stderr) << "Usage: evolver-gui-unit --merge-ledger DESTINATION SOURCE [SOURCE...]\n";
            return 2;
        }
        QString error;
        const int merged=FixLedger(arguments[2]).mergeReproduced(arguments.mid(3),&error);
        QTextStream(stdout) << merged << " reproduced entries merged\n";
        if (!error.isEmpty()) QTextStream(stderr) << error << '\n';
        return error.isEmpty() ? 0 : 1;
    }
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
