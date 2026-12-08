// D-259 (plan 4.4): evolver-cadimport, the optional STEP and IGES helper.
//   evolver-cadimport --in FILE --out FILE.evref [--accuracy MM] [--heal]
//   evolver-cadimport --make-fixtures DIR
// Exit 0 success, 1 usage, 2 unreadable, 3 no solids or shells, 4 internal
// error; the message goes to stderr. OCCT runs only in this process, so a
// crash in it never reaches the GUI (as D-003 keeps the engine apart).
#include "fixtures.h"
#include "occtread.h"
#include <QCoreApplication>
#include <QStringList>
#include <QTextStream>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments().mid(1);
    QTextStream err(stderr);
    const auto value = [&](const QString &name) {
        const int i = args.indexOf(name);
        return i >= 0 && i + 1 < args.size() ? args[i + 1] : QString();
    };
    if (args.contains("--make-fixtures")) {
        QString why;
        if (Cad::makeFixtures(value("--make-fixtures"), &why))
            return Cad::ExitOk;
        err << "evolver-cadimport: " << why << '\n';
        return Cad::ExitInternal;
    }
    if (args.contains("--make-cup")) {
        // --make-cup FILE px py pz ax ay az inner outer height floor (mm)
        const int i = args.indexOf("--make-cup");
        double n[10];
        bool good = args.size() >= i + 12;
        for (int k = 0; good && k < 10; ++k)
            n[k] = args[i + 2 + k].toDouble(&good);
        if (!good) {
            err << "usage: evolver-cadimport --make-cup FILE px py pz ax ay az inner outer height floor\n";
            return Cad::ExitUsage;
        }
        return Cad::makeCup(args[i + 1], n, n + 3, n[6], n[7], n[8], n[9]) ? Cad::ExitOk : Cad::ExitInternal;
    }
    const QString in = value("--in"), out = value("--out");
    bool ok = true;
    const double accuracy = args.contains("--accuracy") ? value("--accuracy").toDouble(&ok) : 0.05;
    if (in.isEmpty() || out.isEmpty() || !ok || !(accuracy > 0)) {
        err << "usage: evolver-cadimport --in FILE --out FILE.evref [--accuracy MM] [--heal]\n"
               "       evolver-cadimport --make-fixtures DIR\n";
        return Cad::ExitUsage;
    }
    QString message;
    const int code = Cad::importCadFile(in, out, accuracy, args.contains("--heal"), &message);
    if (code != Cad::ExitOk)
        err << "evolver-cadimport: " << message << '\n';
    return code;
}
