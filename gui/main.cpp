#include "shell.h"
#include <QApplication>
#include <QSurfaceFormat>
#include <QTimer>
#include <QScreen>

int main(int argc, char **argv)
{
    // Desktop OpenGL is required for the native feasibility gate.
    QCoreApplication::setAttribute(Qt::AA_UseDesktopOpenGL);
    QSurfaceFormat format;
    format.setVersion(2,1);
    format.setDepthBufferSize(24);
    QSurfaceFormat::setDefaultFormat(format);
    QApplication app(argc,argv);
    Shell shell;
    const auto available = shell.screen()->availableGeometry();
    shell.resize(qMin(1280,available.width()-40),qMin(800,available.height()-60));
    shell.move(available.center() - QPoint(shell.width()/2,shell.height()/2));
    shell.show();
    const auto args = app.arguments();
    if (args.size() == 3 && args[1] == "--verify") {
        QTimer::singleShot(1000,&shell,[&] { app.exit(verifyShell(shell,args[2])); });
    } else if (args.size() != 1) {
        return 2;
    }
    return app.exec();
}
