#include "about.h"
#include "engine.h"
#include "shell.h"
#include "theme.h"
#include "tutorial/cardstyle.h"
#include "viewport.h"

#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QSysInfo>
#include <QTimer>
#include <QVBoxLayout>

void showAbout(Shell &shell)
{
    using namespace Tutorial::CardStyle;
    auto dialog=new QDialog(&shell);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName("aboutSurfaceEvolver");
    dialog->setWindowTitle("About Surface Evolver");
    dialog->setWindowIcon(QApplication::windowIcon());
    dialog->setFixedWidth(420);

    // Header: the icon, the name as a headline and the credit muted under it,
    // in the run pill's headline and secondary styles.
    auto icon=new QLabel;
    icon->setObjectName("aboutEvolverIcon");
    icon->setPixmap(dialog->windowIcon().pixmap(QSize(64,64),dialog->devicePixelRatioF()));
    auto name=new QLabel("Surface Evolver");
    auto font=name->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF()+6);
    name->setFont(font);
    auto credit=new QLabel("Created by Kenneth A. Brakke");
    credit->setStyleSheet(mutedStyle());
    auto heading=new QVBoxLayout;
    heading->setSpacing(2);
    heading->addStretch();
    heading->addWidget(name);
    heading->addWidget(credit);
    heading->addStretch();
    auto header=new QHBoxLayout;
    header->setSpacing(16);
    header->addWidget(icon,0,Qt::AlignVCenter);
    header->addLayout(heading,1);

    const auto desktop=QApplication::applicationVersion();
    const auto engine=shell.engine ? shell.engine->version() : QString();
    const auto engineDisplay=engine.isEmpty() ? QString("Unavailable") : engine;
    const auto qt=QString::fromLatin1(qVersion());

    // Versions: a caption over each value, values in the fixed font.
    auto versions=new QFrame;
    versions->setObjectName("aboutVersions");
    versions->setStyleSheet(frameRule("QFrame#aboutVersions",12)+"QFrame#aboutVersions QLabel { border: none; background: transparent; }");
    auto grid=new QGridLayout(versions);
    grid->setContentsMargins(16,12,16,14);
    grid->setHorizontalSpacing(24);
    grid->setVerticalSpacing(3);
    QFont mono=QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSizeF(QApplication::font().pointSizeF());
    int column=0;
    auto addField=[&](const QString &label,const QString &value,const char *objectName) {
        auto field=new QLabel(value);
        field->setTextFormat(Qt::PlainText);
        field->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        field->setObjectName(objectName);
        field->setFont(mono);
        grid->addWidget(caption(label),0,column);
        grid->addWidget(field,1,column);
        ++column;
    };
    addField("Desktop build",desktop,"aboutDesktopBuild");
    addField("Engine version",engineDisplay,"aboutEngineVersion");
    addField("Qt",qt,"aboutQtVersion");
    grid->setColumnStretch(column,1);

    auto buttons=new QDialogButtonBox(QDialogButtonBox::Close);
    auto copy=buttons->addButton("Copy system info",QDialogButtonBox::ActionRole);
    copy->setObjectName("aboutCopySystemInfo");
    Theme::styleButtonBox(buttons);
    Theme::setRole(copy,"command","copy");
    QObject::connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::reject);
    QPointer<QPushButton> copyButton(copy);
    QObject::connect(copy,&QPushButton::clicked,dialog,[&shell,desktop,engineDisplay,qt,copyButton] {
        const auto renderer=shell.viewport->renderer.simplified();
        const auto windows=QString("%1 (%2)").arg(QSysInfo::prettyProductName(),QSysInfo::kernelVersion());
        QApplication::clipboard()->setText(
            QString("Desktop build: %1\nEngine version: %2\nWindows version: %3\nQt version: %4\nRenderer: %5")
                .arg(desktop,engineDisplay,windows,qt,
                     renderer.isEmpty() ? QString("Unavailable") : renderer));
        // Say it worked on the button itself, then return to the label.
        copyButton->setText("Copied");
        Theme::setRole(copyButton,"command","check");
        QTimer::singleShot(1500,copyButton,[copyButton] {
            if(!copyButton) return;
            copyButton->setText("Copy system info");
            Theme::setRole(copyButton,"command","copy");
        });
    });

    auto layout=new QVBoxLayout(dialog);
    layout->setContentsMargins(24,24,24,20);
    layout->setSpacing(18);
    layout->addLayout(header);
    layout->addWidget(versions);
    layout->addWidget(buttons);
    buttons->button(QDialogButtonBox::Close)->setFocus();
    dialog->open();
}
