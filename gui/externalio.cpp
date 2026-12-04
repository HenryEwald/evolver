// 21ag: external process form and visible unavailable Geomview transports.
#include "theme.h"
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include <QDesktopServices>
#include <QDockWidget>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

QWidget *Shell::buildExternalPanel()
{
    auto group=new QGroupBox("External programs and Geomview");
    auto layout=new QVBoxLayout(group);
    const QStringList ids={"session.system","session.shell","export.geomview_8",
        "export.geomview_9","export.geomview_A","export.geomview_B","export.geomview_C",
        "display.gv_binary"};
    for(const auto &id : ids) {
        const auto *spec=Actions::find(id);
        auto row=new QHBoxLayout;
        auto run=new QPushButton(spec->title);
        run->setObjectName("external_"+id);
        connect(run,&QPushButton::clicked,this,[this,id] { openActionForm(id); });
        Theme::setListRow(run,spec->icon.isEmpty()?"terminal":spec->icon);
        row->addWidget(run,1);
        const auto url=Actions::manualUrl(*spec,Actions::documentationRoot());
        auto manual=new QPushButton("Manual");
        manual->setObjectName("externalManual_"+id);
        manual->setProperty("manualUrl",url);
        connect(manual,&QPushButton::clicked,this,[url] { QDesktopServices::openUrl(QUrl(url)); });
        Theme::setRole(manual,"help","book-open");
        row->addWidget(manual); layout->addLayout(row);
        auto note=new QLabel;
        note->setObjectName("externalNote_"+id); note->setWordWrap(true);
        note->setTextFormat(Qt::PlainText); layout->addWidget(note);
    }
    return group;
}

void Shell::renderExternalPanel()
{
    if(!filesDock) return;
    for(const auto &id : QStringList{"session.system","session.shell","export.geomview_8",
            "export.geomview_9","export.geomview_A","export.geomview_B","export.geomview_C",
            "display.gv_binary"}) {
        const auto *spec=Actions::find(id);
        auto run=filesDock->findChild<QPushButton *>("external_"+id);
        auto note=filesDock->findChild<QLabel *>("externalNote_"+id);
        if(!run || !note) continue;
        const auto status=Actions::availability(*spec,publishedValues(),haveEngineState());
        run->setEnabled(status.usable());
        QString text=status.explanation;
        if(id.startsWith("export.geomview_"))
            text+="\nPreview: 'P', then Choice: "+id.right(1);
        else text+="\nPreview: "+spec->commandTemplate;
        if(id=="session.system" && publishedValues().contains("last_system_status"))
            text+="\nLast external process status: "+QString::number(
                publishedValues().value("last_system_status").toInt());
        note->setText(text);
    }
}
