#include "shell.h"
#include "engine.h"
#include <QDir>
#include <QFileInfo>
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
    } else {
        QString executable=QDir(QCoreApplication::applicationDirPath()).filePath("evolver-engine.exe");
        QString model,directory=QDir::currentPath(),verification;
        for(int i=1;i<args.size();i++) {
            if(i+1>=args.size()) return 2;
            const auto option=args[i],value=args[++i];
            if(option=="--engine") executable=QFileInfo(value).absoluteFilePath();
            else if(option=="--model") model=QFileInfo(value).absoluteFilePath();
            else if(option=="--directory") directory=QFileInfo(value).absoluteFilePath();
            else if(option=="--verify-bridge") verification=value;
            else return 2;
        }
        auto engine=new Engine(&shell); shell.attachEngine(engine);
        engine->launch(executable,model,directory);
        if(!verification.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verification] {
            app.exit(verifyBridge(shell,*engine,verification));
        });
    }
    return app.exec();
}
