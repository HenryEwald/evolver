// 21af: interpreter file scopes and engine-owned logging state.
#include "theme.h"
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include "refreshprobe.h"
#include <QComboBox>
#include <QDesktopServices>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

bool Shell::runFileScope(const QString &scope,const QString &path)
{
    if(scope=="load") return runAction("startup.load",{{"path",path}},"Files: Load");
    if(scope=="read") return runAction("session.read",{{"path",path}},"Files: Read");
    if(scope!="permload" && scope!="addload") return false;
    const auto action=Actions::fileReadAction(scope);
    if(!runAction(action,{{"path",path}},"Files: "+scope)) return false;
    if(scope=="permload") noteModelLoaded(path,int(historyRecords.size())-1);
    else {
        // A combined surface has no single saved generator (D-076).
        modelOrigin=ModelOrigin::Program; modelLoadDescription=lastDispatched;
        loadedModelPath.clear(); modelLoadBytes.clear();
        noteLiveDesign();
        modelLoadRecord=int(historyRecords.size())-1;
    }
    return true;
}

QWidget *Shell::buildSessionFilesPanel()
{
    auto page=new QWidget;
    auto layout=new QVBoxLayout(page);
    layout->setContentsMargins(0,0,0,0);
    auto files=new QGroupBox("Read a file");
    auto form=new QVBoxLayout(files);
    auto scope=new QComboBox;
    scope->setObjectName("filesReadScope");
    scope->addItem("Read commands (read)","read");
    scope->addItem("Replace model (load)","load");
    scope->addItem("Replace model and continue (permload)","permload");
    scope->addItem("Add surface (addload)","addload");
    form->addWidget(scope);
    auto path=new QLineEdit;
    path->setObjectName("filesReadPath");
    path->setAccessibleName("File to read or load");
    auto row=new QHBoxLayout;
    row->addWidget(path);
    auto browse=new QPushButton("Browse..."); row->addWidget(browse);
    Theme::setRole(browse,"command","folder-open");
    connect(browse,&QPushButton::clicked,this,[this,path] {
        const auto name=QFileDialog::getOpenFileName(this,"Read commands or load a datafile");
        if(!name.isEmpty()) path->setText(name);
    });
    form->addLayout(row);
    auto note=new QLabel; note->setObjectName("filesReadNote");
    note->setWordWrap(true); form->addWidget(note);
    auto preview=new QLabel; preview->setWordWrap(true);
    preview->setObjectName("filesReadPreview"); form->addWidget(preview);
    auto send=new QPushButton("Read / Load"); send->setObjectName("filesReadRun");
    auto manual=new QPushButton("Manual"); manual->setObjectName("filesReadManual");
    Theme::setRole(send,"command","play"); Theme::setRole(manual,"help","book-open");
    // No stretch: Responsive::tame turns a row of controls into a wrapping flow row (D-253 widths).
    row=new QHBoxLayout; row->addWidget(send); row->addWidget(manual); form->addLayout(row);
    auto describe=[this,scope,path,note,preview,manual] {
        const auto spec=Actions::fileReadAction(scope->currentData().toString());
        const auto *action=&spec;
        note->setText(action->summary+(scope->currentData().toString()=="load"?
            " The old surface and non-permanent definitions are discarded; the current command ends.":QString()));
        const auto available=Actions::availability(*action,publishedValues(),haveEngineState());
        if(!available.usable()) note->setText(note->text()+" "+available.explanation);
        QString error;
        const auto command=Actions::preview(*action,{{"path",path->text()}},&error);
        preview->setText(command.isEmpty()?error:command);
        manual->setProperty("manualUrl",Actions::manualUrl(*action,Actions::documentationRoot()));
        renderSessionFiles();
    };
    connect(scope,&QComboBox::currentIndexChanged,this,describe);
    connect(path,&QLineEdit::textChanged,this,describe);
    connect(send,&QPushButton::clicked,this,[this,scope,path] {
        runFileScope(scope->currentData().toString(),path->text());
    });
    connect(manual,&QPushButton::clicked,this,[manual] {
        QDesktopServices::openUrl(QUrl(manual->property("manualUrl").toString()));
    });
    describe(); layout->addWidget(files);

    auto logs=new QGroupBox("Engine session logs");
    auto logLayout=new QVBoxLayout(logs);
    auto explanation=new QLabel("Both logs append to the chosen file. The transcript records input and output; "
        "the keystroke log records input for replay with read or the CLI's -f option. "
        "These files are written by the engine.");
    explanation->setWordWrap(true); logLayout->addWidget(explanation);
    for(const auto &kind : {QString("transcript"),QString("keystrokes")}) {
        const QString id=kind=="transcript"?"session.logfile":"session.keylogfile";
        auto group=new QGroupBox(kind=="transcript"?"Transcript":"Keystrokes");
        auto controls=new QVBoxLayout(group);
        auto state=new QLabel; state->setObjectName("filesLogState_"+kind);
        state->setWordWrap(true); controls->addWidget(state);
        auto name=new QLineEdit; name->setObjectName("filesLogPath_"+kind);
        name->setAccessibleName(group->title()+" log file");
        auto buttons=new QHBoxLayout; buttons->addWidget(name);
        auto browseLog=new QPushButton("Browse..."); buttons->addWidget(browseLog);
        Theme::setRole(browseLog,"command","folder-open");
        connect(browseLog,&QPushButton::clicked,this,[this,name,group] {
            const auto file=QFileDialog::getSaveFileName(this,group->title()+" log (append)");
            if(!file.isEmpty()) name->setText(file);
        });
        controls->addLayout(buttons);
        auto previewLog=new QLabel; previewLog->setObjectName("filesLogPreview_"+kind);
        previewLog->setWordWrap(true); controls->addWidget(previewLog);
        auto start=new QPushButton("Start"); start->setObjectName("filesLogStart_"+kind);
        auto stop=new QPushButton("Stop"); stop->setObjectName("filesLogStop_"+kind);
        auto help=new QPushButton("Manual"); help->setObjectName("filesLogManual_"+kind);
        help->setProperty("manualUrl",Actions::manualUrl(*Actions::find(id),Actions::documentationRoot()));
        Theme::setRole(start,"command","play"); Theme::setRole(stop,"command","square"); Theme::setRole(help,"help","book-open");
        buttons=new QHBoxLayout; buttons->addWidget(start); buttons->addWidget(stop); buttons->addWidget(help);
        controls->addLayout(buttons);
        connect(name,&QLineEdit::textChanged,this,[this,id,name,previewLog] {
            QString error;
            const auto command=Actions::preview(*Actions::find(id),{{"path",name->text()}},&error);
            previewLog->setText(command.isEmpty()?error:command+"; Stop: "+Actions::find(id+"_off")->commandTemplate);
            renderSessionFiles();
        });
        connect(start,&QPushButton::clicked,this,[this,id,name] {
            runAction(id,{{"path",name->text()}},"Files: Start log");
        });
        connect(stop,&QPushButton::clicked,this,[this,id] { runAction(id+"_off",{},"Files: Stop log"); });
        connect(help,&QPushButton::clicked,this,[help] {
            QDesktopServices::openUrl(QUrl(help->property("manualUrl").toString()));
        });
        logLayout->addWidget(group);
    }
    layout->addWidget(logs);
    auto legacy=new QGroupBox("Legacy command log (F)");
    auto legacyLayout=new QVBoxLayout(legacy);
    auto legacyNote=new QLabel("F records correctly parsed commands without output. Starting it asks "
        "the engine for a filename and replaces that file's contents. Use the keystroke log above "
        "to append all input. This control refuses an existing filename.");
    legacyNote->setWordWrap(true); legacyLayout->addWidget(legacyNote);
    auto legacyState=new QLabel; legacyState->setObjectName("filesLegacyLogState");
    legacyLayout->addWidget(legacyState);
    auto legacyPath=new QLineEdit; legacyPath->setObjectName("filesLegacyLogPath");
    legacyPath->setAccessibleName("Legacy command log filename (replaced)");
    legacyLayout->addWidget(legacyPath);
    auto legacyToggle=new QPushButton("Start / Stop F log");
    legacyToggle->setObjectName("filesLegacyLogToggle"); legacyLayout->addWidget(legacyToggle,0,Qt::AlignLeft);
    Theme::setRole(legacyToggle,"command","terminal");
    auto legacyPreview=new QLabel("Command: 'F'; when starting, answer Name of log file with the filename above.");
    legacyPreview->setWordWrap(true); legacyLayout->addWidget(legacyPreview);
    auto legacyManual=new QPushButton("Manual"); legacyManual->setObjectName("filesLegacyLogManual");
    ActionSpec legacySpec=*Actions::find("session.logfile");
    legacySpec.manualFile="single.htm"; legacySpec.manualAnchor="F";
    legacyManual->setProperty("manualUrl",Actions::manualUrl(legacySpec,Actions::documentationRoot()));
    connect(legacyManual,&QPushButton::clicked,this,[legacyManual] {
        QDesktopServices::openUrl(QUrl(legacyManual->property("manualUrl").toString()));
    });
    Theme::setRole(legacyManual,"help","book-open");
    legacyLayout->addWidget(legacyManual,0,Qt::AlignLeft);
    connect(legacyPath,&QLineEdit::textChanged,this,[this] { renderSessionFiles(); });
    connect(legacyToggle,&QPushButton::clicked,this,[this,legacyPath] {
        const bool active=publishedValues().value("session_logs").toObject().value("legacy_commands_active").toBool();
        if(!active) {
            const auto name=QFileInfo(legacyPath->text()).absoluteFilePath();
            if(name.contains('\n') || name.contains('\r')) {
                transcript->appendPlainText("[F log not sent: the filename must fit on one prompt line]"); return;
            }
            if(QFileInfo::exists(name)) {
                transcript->appendPlainText("[F log not sent: choose a new filename; the engine would replace an existing file]"); return;
            }
            // old_menu uses response[140], whose final byte terminates the line.
            if(name.toUtf8().size()>138) {
                transcript->appendPlainText("[F log not sent: filename exceeds the engine's 138-byte prompt limit]"); return;
            }
            promptPlan={{"Name of log file:",name,false}};
            promptPlanName="Legacy command log";
        }
        if(!dispatch("'F'","Files: Legacy command log")) {
            promptPlan.clear(); promptPlanName.clear();
        }
    });
    layout->addWidget(legacy);
    return page;
}

void Shell::renderSessionFiles()
{
    if(!filesDock) return;
    REFRESH_PROBE("Shell::renderSessionFiles");
    const bool ready=engine && !engine->failed && !engine->finished && engine->ready &&
        !engine->busy() && engine->inputContext().isEmpty();
    auto scope=filesDock->findChild<QComboBox *>("filesReadScope");
    auto path=filesDock->findChild<QLineEdit *>("filesReadPath");
    auto send=filesDock->findChild<QPushButton *>("filesReadRun");
    if(scope && path && send) {
        const auto spec=Actions::fileReadAction(scope->currentData().toString());
        const auto *action=&spec;
        const auto available=Actions::availability(*action,publishedValues(),haveEngineState());
        auto note=filesDock->findChild<QLabel *>("filesReadNote");
        if(note) note->setText(action->summary+(scope->currentData().toString()=="load"?
            " The old surface and non-permanent definitions are discarded; the current command ends.":QString())+
            (available.usable()?QString():" "+available.explanation));
        QString error;
        const auto text=Actions::preview(*action,{{"path",path->text()}},&error);
        send->setEnabled(ready && !text.isEmpty() && available.usable());
    }
    const auto logs=publishedValues().value("session_logs").toObject();
    auto legacyState=filesDock->findChild<QLabel *>("filesLegacyLogState");
    auto legacyPath=filesDock->findChild<QLineEdit *>("filesLegacyLogPath");
    auto legacyToggle=filesDock->findChild<QPushButton *>("filesLegacyLogToggle");
    if(legacyState && legacyPath && legacyToggle) {
        const bool known=engine && !engine->failed && !engine->finished && logs.contains("legacy_commands_active");
        const bool active=known && logs.value("legacy_commands_active").toBool();
        legacyState->setText(!known?"State unavailable":active?"Active (F command log)":"Stopped");
        legacyToggle->setText(active?"Stop F log":"Start F log (new file)");
        legacyToggle->setEnabled(ready && known && publishedValues().value("model_present").toBool() &&
            (active || !legacyPath->text().trimmed().isEmpty()));
    }
    for(const auto &kind : {QString("transcript"),QString("keystrokes")}) {
        auto state=filesDock->findChild<QLabel *>("filesLogState_"+kind);
        auto name=filesDock->findChild<QLineEdit *>("filesLogPath_"+kind);
        auto start=filesDock->findChild<QPushButton *>("filesLogStart_"+kind);
        auto stop=filesDock->findChild<QPushButton *>("filesLogStop_"+kind);
        if(!state || !name || !start || !stop) continue;
        const auto record=logs.value(kind).toObject();
        const bool known=engine && !engine->failed && !engine->finished && record.contains("active");
        const bool active=known && record.value("active").toBool();
        state->setText(!known?"State unavailable":(active?"Active: "+record.value("path").toString():
                                                       QString("Stopped")));
        const auto *action=Actions::find(kind=="transcript"?"session.logfile":"session.keylogfile");
        QString error;
        const auto command=Actions::preview(*action,{{"path",name->text()}},&error);
        start->setEnabled(ready && !command.isEmpty() &&
            Actions::availability(*action,publishedValues(),haveEngineState()).usable());
        stop->setEnabled(ready && active &&
            Actions::availability(*action,publishedValues(),haveEngineState()).usable());
    }
}
