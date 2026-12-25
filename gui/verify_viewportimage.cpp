#include "engine.h"
#include "commandhistory.h"
#include "feedback.h"
#include "shell.h"
#include "verifyclipboard.h"
#include "verifycapture.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QImageReader>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QPushButton>
#include <QScrollArea>
#include <QStatusBar>
#include <QTextStream>
#include <QTimer>
#include <QWindow>
#include <QtTest/QTest>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <future>
#include <thread>
#include <chrono>
#include <functional>

namespace {
// A clipboard listener, such as the Windows clipboard history, opens the
// clipboard just after it changed and asks this program for the image. It lets
// go once the event loop has delivered it, so `wait` must let events run (FIX-442).
bool openWindowsClipboard(const std::function<void()> &wait)
{
    for(int i=0;i<300;++i) {
        if(OpenClipboard(nullptr)) return true;
        wait();
    }
    return false;
}

QSize windowsClipboardImageSize()
{
    if(!openWindowsClipboard([] { QTest::qWait(10); })) return {};
    auto bitmap=GetClipboardData(CF_DIBV5);
    if(!bitmap) bitmap=GetClipboardData(CF_DIB);
    QSize size;
    if(bitmap && GlobalSize(bitmap)>=sizeof(BITMAPINFOHEADER)) {
        if(auto info=static_cast<const BITMAPINFOHEADER *>(GlobalLock(bitmap))) {
            size=QSize(info->biWidth,qAbs(info->biHeight));
            GlobalUnlock(bitmap);
        }
    }
    CloseClipboard();
    return size;
}
}
#endif

int verifyViewportImage(Shell &shell,Engine &engine,const QString &directory)
{
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QDir().mkpath(out.absolutePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log<<(ok?"PASS ":"FAIL ")<<name<<Qt::endl;
        passed&=ok;
    };

    Feedback::setOverlaysEnabled(true);
    shell.selectWorkspace(Shell::Workspace::Evolve);
    auto viewport=shell.viewport;
    viewport->setPresentation(ViewPresentation::legacy());
    const bool loaded=QTest::qWaitFor([&] {
        return engine.ready && !engine.busy() && engine.haveGeometry &&
            engine.stateValues.value("model_present").toBool() && !viewport->snapshot().facets.isEmpty();
    },10000);
    const auto renderer=viewport->renderer.toLower();
    check(loaded && QGuiApplication::platformName()=="windows" && shell.windowHandle()->isExposed() &&
          shell.frameGeometry().right()<0 && viewport->isValid() && !renderer.isEmpty() &&
          !renderer.contains("software") && !renderer.contains("gdi generic") &&
          !renderer.contains("llvmpipe") && !renderer.contains("swiftshader"),
          "real engine model in an exposed off-desktop window with hardware OpenGL: "+viewport->renderer);
    auto copy=viewport->findChild<QAction *>("viewport.copy_image");
    auto save=viewport->findChild<QAction *>("viewport.screenshot");
    auto filesSave=shell.findChild<QPushButton *>("filesScreenshot");
    bool viewActions=false;
    for(auto entry:shell.menuBar()->actions()) {
        if(entry->menu() && QString(entry->text()).remove('&')=="View") {
            const auto actions=entry->menu()->actions();
            viewActions=copy && save && copy->isEnabled() && save->isEnabled() &&
                copy->text()=="Copy viewport image" && actions.contains(copy) &&
                actions.value(actions.indexOf(copy)+1)==save;
        }
    }
    check(viewActions && filesSave && shell.notices,"View lists Copy beside Save and Files has its screenshot button");
    if(!passed) return 1;

    const auto revision=engine.stateRevision;
    const auto historySize=shell.historyRecords.size();
    QStringList engineFrames;
    auto previousObserver=engine.controlSent;
    engine.controlSent=[&](const QJsonObject &frame) {
        engineFrames<<frame.value("type").toString();
        if(previousObserver) previousObserver(frame);
    };
    auto feedback=[&](Feedback::Kind kind,const QString &message) {
        // The status bar shows the notice headline; detail lines stay in the card.
        if(shell.statusBar()->currentMessage()!=message.section('\n',0,0)) return false;
        for(auto card:shell.notices->cards())
            if(card->isVisible() && card->notice().kind==kind && card->notice().text==message)
                return true;
        return false;
    };
    auto frame=[&] { return viewport->grabFramebuffer().convertToFormat(QImage::Format_RGB32); };
    auto clipboard=QApplication::clipboard();
    auto previous=new QMimeData;
    if(const auto current=clipboard->mimeData()) {
        for(const auto &format:current->formats()) previous->setData(format,current->data(format));
        if(current->hasImage()) previous->setImageData(current->imageData());
    }
    auto verifyClipboard=[&](const QImage &expected,const QString &control,const std::function<void()> &press) {
        bool nativeDib=false;
        const auto image=Verify::copied(press,[&] {
#ifdef Q_OS_WIN
            nativeDib=windowsClipboardImageSize()==expected.size();
#endif
            return clipboard->image();
        });
        check(!expected.isNull() && nativeDib && image.convertToFormat(QImage::Format_RGB32)==expected,
              control+" writes the rendered viewport to the Windows clipboard");
        check(feedback(Feedback::Kind::Good,"Viewport image copied to the clipboard"),
              control+" shows copy success");
        if(!image.isNull()) image.save(out.filePath(control=="View menu"?"clipboard-view.png":"clipboard-context.png"));
    };

    const auto expected=frame();
    verifyClipboard(expected,"View menu",[&] { copy->trigger(); });
    clipboard->clear();
    const auto contextExpected=frame();
    bool selectedCopy=false;
    verifyClipboard(contextExpected,"Viewport context menu",[&] {
        QTimer::singleShot(0,&shell,[&] {
            if(auto menu=shell.contextMenu.data()) {
                if(menu->isVisible() && menu->actions().contains(copy)) {
                    menu->setActiveAction(copy);
                    selectedCopy=true;
                    QTest::keyClick(menu,Qt::Key_Return);
                }
                menu->close();
            }
        });
        QTest::mouseClick(viewport,Qt::RightButton,Qt::NoModifier,QPoint(8,8));
    });
    check(selectedCopy,"right-click on empty viewport space offers the same Copy action");

#ifdef Q_OS_WIN
    clipboard->clear();
    std::promise<bool> locked;
    std::promise<void> release;
    auto lockResult=locked.get_future();
    auto releaseRequest=release.get_future();
    // A different thread holds the actual Windows clipboard while Copy runs.
    std::thread holder([&] {
        const bool open=openWindowsClipboard([] { Sleep(10); });
        locked.set_value(open);
        if(open) {
            releaseRequest.wait();
            CloseClipboard();
        }
    });
    while(lockResult.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready) QTest::qWait(10);
    const bool clipboardLocked=lockResult.get();
    if(clipboardLocked) copy->trigger();
    release.set_value();
    holder.join();
    check(clipboardLocked && feedback(Feedback::Kind::Error,
          "Could not copy viewport image. The clipboard is unavailable. Try again."),
          "a locked Windows clipboard shows an actionable copy failure");
#endif
    clipboard->setMimeData(previous);

    auto usePicker=[&](const std::function<void()> &activate,const QString &path,
                       const std::function<void()> &accepted=nullptr) {
        bool shown=false;
        QTimer picker;
        QObject::connect(&picker,&QTimer::timeout,&shell,[&] {
            auto dialog=qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            if(!dialog) return;
            picker.stop();
            dialog->move(shell.frameGeometry().topLeft()+QPoint(100,100));
            shown=dialog->isVisible() && dialog->windowTitle()=="Save viewport image" &&
                dialog->acceptMode()==QFileDialog::AcceptSave && dialog->nameFilters().contains("PNG image (*.png)");
            if(path.isEmpty()) {
                QTest::keyClick(dialog,Qt::Key_Escape);
                return;
            }
            auto name=dialog->findChild<QLineEdit *>("fileNameEdit");
            if(!name) {
                dialog->reject();
                return;
            }
            name->setText(QDir::toNativeSeparators(path));
            if(accepted) QObject::connect(dialog,&QDialog::accepted,dialog,accepted);
            auto buttons=dialog->findChild<QDialogButtonBox *>();
            auto confirm=buttons ? buttons->button(QDialogButtonBox::Save) : nullptr;
            if(confirm && confirm->isEnabled()) QTest::mouseClick(confirm,Qt::LeftButton);
            if(dialog->isVisible()) dialog->reject();
        });
        picker.start(50);
        activate();
        return shown;
    };
    auto verifySave=[&](const std::function<void()> &activate,const QString &control,const QString &name) {
        const auto path=out.filePath(name);
        const auto before=frame();
        check(usePicker(activate,path),control+" opens the PNG save picker");
        QImageReader png(path);
        const bool isPng=png.format()=="png";
        check(isPng && !before.isNull() && png.read().convertToFormat(QImage::Format_RGB32)==before,
              control+" saves a PNG matching the viewport at "+QString::number(before.width())+
              " x "+QString::number(before.height()));
        check(shell.lastImagePath==path &&
              feedback(Feedback::Kind::Good,"Saved "+QFileInfo(path).fileName()+"\n"+
                       QDir::toNativeSeparators(QFileInfo(path).absolutePath())) &&
              [&] {
                  for(auto card:shell.notices->cards())
                      if(card->isVisible() && card->notice().kind==Feedback::Kind::Good &&
                         card->notice().action=="Show in folder" && card->notice().run) return true;
                  return false;
              }(),
              control+" reports the saved path and updates Files");
    };
    verifySave([&] { save->trigger(); },"View menu","view.png");
    check(Verify::captureWindow(&shell,out,"save-feedback"),"captured the visible save feedback");

    shell.filesDock->show();
    shell.filesDock->raise();
    if(auto scroll=qobject_cast<QScrollArea *>(shell.filesDock->widget()))
        scroll->ensureWidgetVisible(filesSave);
    QTest::qWait(100);
    check(filesSave->isVisible() && filesSave->isEnabled(),"Files screenshot button is visible and enabled");
    verifySave([&] { QTest::mouseClick(filesSave,Qt::LeftButton); },"Files button","files.png");

    const auto lastImage=shell.lastImagePath;
    const auto missingParent=out.filePath("disappearing-folder");
    const auto unwritable=QDir(missingParent).filePath("failed.png");
    bool removed=false;
    QDir().mkpath(missingParent);
    check(usePicker([&] { save->trigger(); },unwritable,[&] { removed=QDir().rmdir(missingParent); }),
          "View Save picker accepts a path before its destination disappears");
    const auto prefix=QString("Could not save failed.png. ");
    const auto failure=shell.statusBar()->currentMessage();
    check(removed && failure.startsWith(prefix) && failure.size()>prefix.size() &&
          feedback(Feedback::Kind::Error,failure+"\n"+QDir::toNativeSeparators(unwritable)) &&
          !QFile::exists(unwritable) && shell.lastImagePath==lastImage,
          "failed write reports the path and file error without recording a saved image");
    log<<"Save error: "<<failure<<Qt::endl;

    const auto noticeCount=shell.notices->history().size();
    const auto filesBefore=out.entryList(QDir::Files);
    check(usePicker([&] { save->trigger(); },{}) &&
          usePicker([&] { QTest::mouseClick(filesSave,Qt::LeftButton); },{}),
          "Escape cancels the picker from both save controls");
    check(shell.notices->history().size()==noticeCount && shell.statusBar()->currentMessage()==failure &&
          out.entryList(QDir::Files)==filesBefore && shell.lastImagePath==lastImage,
          "cancellation posts no feedback and writes no file");

    QTest::qWait(100);
    engine.controlSent=previousObserver;
    check(engineFrames.isEmpty() && engine.stateRevision==revision && shell.historyRecords.size()==historySize,
          "image actions send no engine frames and add no History entries");
    if(!engineFrames.isEmpty()) log<<"Engine frames: "<<engineFrames.join(", ")<<Qt::endl;
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<Qt::endl;
    return passed?0:1;
}
