// 21ae - Session close, exit, help and working directory.
//
// Every control here sends the engine's own command through the registry and
// Shell::dispatch (D-031): Close model is `quit`, Exit is `quit` at the main
// prompt and `quit` again at the file-name prompt, Command help is
// `help <topic>` (or bare `help`, the same as h, H and ?), and Working
// directory changes the directory with `chdir`.  The directory shown is the
// one the engine publishes (`working_directory`, D-103); `whereami` cannot
// show it, because it prints a stack trace at a debugging breakpoint.
#include "learn/recordstage.h"
#include "theme.h"
#include "shell.h"
#include "saveprompt.h"
#include "fluid/datafilepanel.h"
#include "commandhistory.h"
#include "historypolicy.h"
#include <QMessageBox>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QJsonArray>
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "actions.h"
#include "engine.h"
#include "authoring/editordocument.h"
#include <QAction>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDockWidget>
#include <QDateTime>
#include "manualbrowser.h"
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHash>
#include "learn/maker.h"
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace {

QMenu *menuTitled(QMenuBar *bar,const QString &title)
{
    for(auto entry : bar->actions()) {
        if(!entry->menu()) continue;
        auto text=entry->text(); text.remove('&');
        if(text==title) return entry->menu();
    }
    return nullptr;
}

QString localManualUrl(const QString &docRoot,const QString &fileAndAnchor)
{
    const auto file=fileAndAnchor.section('#',0,0);
    const auto path=QDir(docRoot).filePath(file);
    if(file.isEmpty() || !QFileInfo(path).isFile()) return QString();
    QUrl url=QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath());
    url.setFragment(fileAndAnchor.section('#',1));
    return url.toString();
}

QPushButton *manualButton(QWidget *parent,const QString &name)
{
    auto button=new QPushButton("Manual",parent);
    button->setObjectName(name);
    Theme::setRole(button,"help","book-open");
    QObject::connect(button,&QPushButton::clicked,button,[button] {
        const auto url=button->property("manualUrl").toString();
        if(!url.isEmpty()) ManualBrowser::open(QUrl(url));
    });
    return button;
}

} // namespace

// ---- unsaved documents and Exit ----------------------------------------------

namespace {

QMessageBox::StandardButton saveChoice(Shell &shell,const QString &question,bool surface=false)
{
    if(shell.confirmDiscard) return shell.confirmDiscard(question)?QMessageBox::Discard:QMessageBox::Cancel;
    QMessageBox box(QMessageBox::Question,"Unsaved changes",question,
                    QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,&shell);
    if(surface) box.setObjectName("saveSurfaceBeforeClose");
    box.setTextFormat(Qt::PlainText);
    box.setDefaultButton(QMessageBox::Save);
    return QMessageBox::StandardButton(box.exec());
}

// State revisions also advance on reads and on History's private dumps.
// Find the last potentially mutating command in this live model instead.
QString surfaceRevision(const Shell &shell)
{
    using namespace CommandHistory;
    const auto *e=shell.engine;
    if(!e || e->failed || e->finished || !e->stateValues.value("model_present").toBool()) return {};
    static const QRegularExpression dump(R"re(^dump\s+"([^"\r\n]+)"$)re",QRegularExpression::CaseInsensitiveOption);
    for(auto it=shell.historyRecords.crbegin();it!=shell.historyRecords.crend();++it) {
        const auto &r=*it;
        if(r.disposable) continue;
        if(r.session!=e->session || r.generation!=e->stateGeneration) break;
        if(r.hidden || r.kind==Kind::Startup || (shell.exitPending && r.origin=="Exit")) continue;
        const auto match=dump.match(r.command.trimmed());
        if(match.hasMatch()) {
            if(r.origin=="Autosave" || r.origin=="Checkpoint" || r.outcome!="ok" || r.stopRequested) continue;
            const auto path=match.captured(1);
            const QFileInfo file(QDir(e->stateValues.value("working_directory").toString()),path);
            if(file.isFile() && file.size()>0) break;
            continue;
        }
        if(HistoryPolicy::resultsNeutral(r,true)) continue;
        return "surface:"+e->session+"@"+QString::number(r.id);
    }
    return {};
}

bool saveSurface(Shell &shell)
{
    const auto session=shell.engineSession;
    const auto generation=shell.engine->stateGeneration;
    const auto path=QFileDialog::getSaveFileName(&shell,"Save surface snapshot","snapshot.dmp",
        "Evolver datafiles (*.fe *.dmp);;All files (*)");
    if(path.isEmpty() || !shell.currentEngineSession(session) || generation!=shell.engine->stateGeneration) return false;
    const int row=shell.historyRecords.size();
    if(!shell.saveSnapshot(path)) {
        shell.notify("Snapshot not saved. Wait for the engine to be ready and try again.",8000);
        return false;
    }
    // Dispatch only means accepted. Keep the close pending until that exact
    // History row settles. Cancelling the wait always leaves the model open.
    QDialog wait(&shell);
    wait.setWindowTitle("Saving surface");
    auto layout=new QVBoxLayout(&wait);
    layout->addWidget(new QLabel("Waiting for Evolver to write the snapshot...",&wait));
    auto cancel=new QPushButton("Keep model open",&wait);
    layout->addWidget(cancel);
    QObject::connect(cancel,&QPushButton::clicked,&wait,&QDialog::reject);
    QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,&wait,[&] {
        if(!shell.currentEngineSession(session) || shell.engine->failed || shell.engine->finished ||
           generation!=shell.engine->stateGeneration) return wait.reject();
        const auto record=shell.historyRecords.value(row);
        if(record.outcome=="sent") return;
        if(record.outcome=="ok" && record.origin=="Save snapshot" && QFileInfo(path).size()>0 &&
           surfaceRevision(shell).isEmpty()) wait.accept();
        else wait.reject();
    });
    timer.start(30);
    if(wait.exec()==QDialog::Accepted) return true;
    shell.notify("Snapshot not confirmed. The model was kept open.",8000);
    return false;
}

bool confirmExitDocuments(Shell &shell,bool late)
{
    if(shell.exitAsking) return false;
    QScopedValueRollback<bool> asking(shell.exitAsking,true);
    if(shell.datafilePanel) shell.datafilePanel->flushPendingEdit();
    const auto before=shell.unsavedRevisions();
    if(before.isEmpty()) return true;
    if(shell.confirmDiscard) {
        const auto names=shell.unsavedDocuments().join(", ");
        if(!shell.confirmDiscard("Exit closes the window, and "+names+
            (late?" changed after you agreed to discard changes.":" has unsaved changes."))) return false;
    } else {
        if(!shell.designUndo.isClean() && !SavePrompt::design(shell)) return false;
        if(shell.editorWorkspace && !shell.editorWorkspace->confirmCloseAll()) return false;
        if(auto maker=shell.makerDock; maker && maker->unsaved()) {
            const auto choice=saveChoice(shell,"Save changes to the tutorial "+maker->name()+"?");
            if(choice!=QMessageBox::Discard && (choice!=QMessageBox::Save || !maker->save())) return false;
        }
        if(!SavePrompt::surface(shell)) return false;
    }
    for(const auto &key:shell.unsavedRevisions()) if(!before.contains(key)) return false;
    return true;
}

} // namespace

bool SavePrompt::design(Shell &shell)
{
    const auto choice=saveChoice(shell,"Save changes to the Design document "+shell.design.name+"?");
    return choice==QMessageBox::Discard ||
           (choice==QMessageBox::Save && shell.runDesignAction("design.save") && shell.designUndo.isClean());
}

bool SavePrompt::surface(Shell &shell)
{
    const auto key=surfaceRevision(shell);
    if(key.isEmpty()) return true;
    // A modal question processes queued events. Keep private History and
    // autosave dumps from taking the ready prompt while the user decides.
    QScopedValueRollback<bool> asking(shell.exitAsking,true);
    const auto choice=saveChoice(shell,"Save the current Evolve surface as a snapshot before closing the model?",true);
    const bool accepted=key==surfaceRevision(shell) &&
        (choice==QMessageBox::Discard || (choice==QMessageBox::Save && saveSurface(shell)));
    QTimer::singleShot(0,&shell,[&shell] { if(!shell.exitPending) shell.updateWorkflow(); });
    return accepted;
}

QStringList Shell::unsavedDocuments() const
{
    QStringList list;
    if(!surfaceRevision(*this).isEmpty()) list<<"the Evolve surface";
    if(!designUndo.isClean()) list<<"the Design document";
    if(editorWorkspace)
        for(const auto &name:editorWorkspace->unsavedNames()) list<<"the Editor document "+name;
    if(makerDock && makerDock->unsaved()) list<<"the tutorial \""+makerDock->name()+"\"";
    return list;
}

// I5 / FIX-092: what Exit's consent covers. One key per unsaved document and
// its revision, so an edit made after consent (a new document, a clean tab
// made dirty, or a further change to a dirty one) is not covered by it.
QStringList Shell::unsavedRevisions() const
{
    QStringList keys;
    const auto surface=surfaceRevision(*this);
    if(!surface.isEmpty()) keys<<surface;
    if(!designUndo.isClean())
        keys<<"design@"+QString::fromLatin1(QCryptographicHash::hash(
            design.serialize()+'\0'+design.userText,QCryptographicHash::Sha256).toHex());
    if(editorWorkspace)
        for(int i=0;i<editorWorkspace->documentCount();++i) {
            auto *editor=editorWorkspace->editorAt(i);
            if(!editor || !editor->isModified()) continue;
            if(editor->length()==0 && editorWorkspace->pathAt(i).isEmpty()) continue;
            keys<<"editor:"+QString::number(quintptr(editor),16)+"@"+QString::fromLatin1(
                QCryptographicHash::hash(editor->text().toUtf8(),QCryptographicHash::Sha256).toHex());
        }
    if(makerDock && makerDock->unsaved()) keys<<"maker@"+QString::fromLatin1(makerDock->revision());
    return keys;
}

bool Shell::exitConsentHolds()
{
    QStringList fresh;
    for(const auto &key:unsavedRevisions()) if(!exitConsent.contains(key)) fresh<<key;
    if(fresh.isEmpty()) return true;
    if(exitAsking) return false;
    if(confirmExitDocuments(*this,true)) { exitConsent=unsavedRevisions(); return true; }
    cancelExit("the documents changed during Exit were kept");
    return false;
}

void Shell::cancelExit(const QString &why)
{
    const bool ended=!engine || engine->finished || engine->failed;
    exitConfirmed=false; exitPending=false; exitDispatched=false; closingEngine=false;
    exitConsent.clear();
    if(exitRefused) exitRefused();
    if(exitTimer) exitTimer->stop();
    for(const auto &widget:exitSuspended) if(widget) widget->setEnabled(true);
    exitSuspended.clear();
    if(!ended) exitEnginePid=0;
    transcript->appendPlainText("[Exit cancelled: "+why+"."+
        (ended?QString(" The engine had already ended; the Checkpoints panel offers the "
                       "recovery choices and Restart engine starts a new one."):QString())+"]");
    updateWorkflow();
}

void Shell::requestExit()
{
    if(recordStage) recordStage->stop();   // its steps are unsaved work too
    if(!exitConfirmed) {
        // V13: a window close never discards unsaved documents silently.
        if(!confirmExitDocuments(*this,false)) {
            transcript->appendPlainText("[Exit cancelled: the unsaved documents were kept]");
            updateWorkflow();
            if(exitRefused) exitRefused();
            return;
        }
        exitConfirmed=true;
        exitConsent=unsavedRevisions();
    }
    if(!engine || engine->finished || engine->failed) {
        if(!exitConsentHolds()) return;
        exitPending=false; close(); return;
    }
    if(!exitPending) {
        exitPending=true; closingEngine=true; exitDispatched=false;
        exitStartedMs=QDateTime::currentMSecsSinceEpoch();
        exitEnginePid=engine->childProcessId();
        transcript->appendPlainText("[Exit: ending the engine with its own quit]");
        // No new edits while the engine drains: the document areas are
        // suspended, and a change made anyway is caught before the close.
        exitSuspended.clear();
        QList<QWidget *> areas{centralWidget()};
        for(auto *dock:findChildren<QDockWidget *>()) areas<<dock;
        for(auto *area:areas)
            if(area && area->isEnabled()) { area->setEnabled(false); exitSuspended<<area; }
        if(exitTimer) exitTimer->start(100);
    }
    pumpExit();
}

void Shell::pumpExit()
{
    if(!exitPending || !engine) return;
    if(!exitConsentHolds()) return;
    if(engine->finished || engine->failed) { if(isVisible()) close(); return; }
    // An engine that does not end within this time gets the protocol
    // shutdown, which also ends it at its next boundary.
    if(QDateTime::currentMSecsSinceEpoch()-exitStartedMs>15000) { engine->stop(); return; }
    const auto context=engine->inputContext();
    if(engine->busy() || (!engine->ready && context.isEmpty())) {
        // Our own quit is running or in transit.  A command the user started
        // is ended the way closing the window always ended it.
        if(!exitDispatched) engine->stop();
        return;
    }
    exitDispatched=false;
    const auto quit=Actions::find("session.quit");
    if(context.isEmpty() || context=="file_name") {
        // At the main prompt `quit` releases the model; at the file-name
        // prompt src/tmain.c reads the same word and exits with code 0.
        if(quit && (context.isEmpty()?dispatch(quit->commandTemplate,"Exit"):
            dispatchAnswer(quit->commandTemplate,"Exit",currentPrompt()))) exitDispatched=true;
        return;
    }
    // Any other prompt (graphics, continuation, a value) cannot take `quit`
    // as a command, so the protocol shutdown ends the engine there.
    engine->stop();
}

// ---- published state ---------------------------------------------------------

void Shell::renderSession()
{
    if(!engine || !engine->haveState) return;
    const auto values=engine->stateValues;
    const bool present=values.value("model_present").toBool();
    if(present) modelPresentEngine=engine;
    else if(modelPresentEngine==engine) {
        // Close model or a typed q released the model this engine held.
        modelPresentEngine=nullptr;
        noteModelLoaded(QString(),lastAppliedRow);
    }
    if(commandHelpDialog)
        if(auto refresh=commandHelpDialog->property("refresh").value<QObject *>())
            QMetaObject::invokeMethod(refresh,"click");
    if(!workingDirectoryDialog) return;
    auto published=workingDirectoryDialog->findChild<QLabel *>("wdPublished");
    auto status=workingDirectoryDialog->findChild<QLabel *>("wdStatus");
    const auto directory=values.value("working_directory").toString();
    if(published) published->setText(directory.isEmpty()?
        QString("Not published by this engine (it predates card 21ae)"):
        QDir::toNativeSeparators(directory));
    const auto requested=workingDirectoryDialog->property("requested").toString();
    // The snapshot after the chdir is published at its boundary, before
    // the command is reported finished.
    if(status && !requested.isEmpty()) {
        const bool moved=QFileInfo(directory)==QFileInfo(requested);
        status->setText(moved?"The engine now works in "+QDir::toNativeSeparators(directory)+".":
            "The engine did not change directory; its message is in the console.");
        workingDirectoryDialog->setProperty("requested",QString());
    }
    if(auto refresh=workingDirectoryDialog->property("refresh").value<QObject *>())
        QMetaObject::invokeMethod(refresh,"click");
}

// ---- help anchors ------------------------------------------------------------

QString Shell::helpAnchor(const QString &docRoot,const QString &topic)
{
    if(topic.isEmpty()) return QString();
    static QHash<QString,QString> pages;
    QStringList order={"commands.htm","single.htm","toggle.htm","syntax.htm","quants.htm",
                       "datafile.htm","model.htm","general.htm"};
    for(const auto &name : QDir(docRoot).entryList({"*.htm"},QDir::Files,QDir::Name))
        if(!order.contains(name)) order<<name;
    auto page=[&](const QString &name) -> const QString & {
        const auto path=QDir(docRoot).filePath(name);
        if(!pages.contains(path)) {
            QFile file(path);
            pages.insert(path,file.open(QIODevice::ReadOnly)?QString::fromLatin1(file.readAll()):QString());
        }
        return pages[path];
    };
    // The exact spelling first (single.htm has both q and Q), then any case.
    for(const auto sensitivity : {Qt::CaseSensitive,Qt::CaseInsensitive})
        for(const auto &name : order)
            if(page(name).contains("name=\""+topic+"\"",sensitivity)) {
                // Report the anchor as the page spells it.
                const auto &text=page(name);
                const auto at=text.indexOf("name=\""+topic+"\"",0,sensitivity);
                return name+"#"+text.mid(at+6,topic.size());
            }
    return QString();
}

// ---- Command help --------------------------------------------------------------

void Shell::showCommandHelp(const QString &topic)
{
    if(!commandHelpDialog) {
        auto dialog=new QDialog(this);
        dialog->setObjectName("commandHelpDialog");
        dialog->setWindowTitle("Command help");
        dialog->resize(720,520);
        auto layout=new QVBoxLayout(dialog);
        auto form=new QFormLayout;
        auto scope=new QComboBox(dialog);
        scope->setObjectName("helpScope");
        scope->addItem("A topic: help <topic>","topic");
        scope->addItem("The one-letter command overview: help (the same as h, H and ?)","overview");
        auto topicEdit=new QLineEdit(dialog);
        topicEdit->setObjectName("helpTopic");
        topicEdit->setPlaceholderText("a keyword, command or name, for example chdir");
        form->addRow("Help on:",scope);
        form->addRow("&Topic:",topicEdit);
        auto command=new QLabel(dialog);
        command->setObjectName("helpCommand");
        command->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addRow("Command:",command);
        auto anchorRow=new QHBoxLayout;
        auto anchor=new QLabel(dialog);
        anchor->setObjectName("helpAnchor");
        anchor->setWordWrap(true);
        auto manual=manualButton(dialog,"helpManual");
        anchorRow->addWidget(anchor,1);
        anchorRow->addWidget(manual);
        form->addRow("Manual:",anchorRow);
        layout->addLayout(form);
        auto text=new QPlainTextEdit(dialog);
        text->setObjectName("helpText");
        text->setReadOnly(true);
        text->setLineWrapMode(QPlainTextEdit::NoWrap);
        text->setAccessibleName("The engine's help text");
        QFont mono("Consolas"); mono.setStyleHint(QFont::Monospace);
        text->setFont(mono);
        layout->addWidget(text,1);
        auto status=new QLabel(dialog);
        status->setObjectName("helpStatus");
        status->setWordWrap(true);
        layout->addWidget(status);
        auto buttons=new QHBoxLayout;
        auto show=new QPushButton("&Show help",dialog);
        show->setObjectName("helpShow");
        show->setDefault(true);
        auto closeButton=new QPushButton("Close",dialog);
        Theme::setRole(show,"primary","book-open"); Theme::setRole(closeButton,"command");
        buttons->addStretch(1);
        buttons->addWidget(show);
        buttons->addWidget(closeButton);
        layout->addLayout(buttons);
        connect(closeButton,&QPushButton::clicked,dialog,&QDialog::hide);

        // The overview is the registry row with no topic: bare `help`.
        auto values=[scope,topicEdit] {
            const bool overview=scope->currentData().toString()=="overview";
            return QMap<QString,QString>{{"topic",overview?QString():topicEdit->text().trimmed()}};
        };
        auto refresh=[this,scope,topicEdit,command,anchor,manual,show,status,values] {
            const auto spec=Actions::find("session.help");
            if(!spec) return;
            const bool overview=scope->currentData().toString()=="overview";
            topicEdit->setEnabled(!overview);
            QString problem;
            const auto preview=Actions::preview(*spec,values(),&problem);
            command->setText(preview.isEmpty()?problem:preview);
            const auto root=Actions::documentationRoot();
            const auto topic=topicEdit->text().trimmed();
            const auto found=overview?QString("commands.htm#help"):helpAnchor(root,topic);
            const auto target=found.isEmpty()?QString("commands.htm#help"):found;
            manual->setProperty("manualUrl",localManualUrl(root,target));
            manual->setEnabled(!manual->property("manualUrl").toString().isEmpty());
            anchor->setText(found.isEmpty()?
                "No manual anchor is named "+topic+"; the Manual button opens the help "
                "command's entry, doc/"+target+".":"doc/"+found);
            const auto availability=Actions::availability(*spec,publishedValues(),haveEngineState());
            show->setEnabled(!preview.isEmpty() && availability.usable());
            if(!availability.usable()) status->setText("Not available: "+availability.explanation);
            else if(status->text().startsWith("Not available")) status->clear();
        };
        connect(scope,&QComboBox::currentIndexChanged,dialog,refresh);
        connect(topicEdit,&QLineEdit::textChanged,dialog,refresh);
        connect(topicEdit,&QLineEdit::returnPressed,show,&QPushButton::click);
        connect(show,&QPushButton::clicked,dialog,[this,text,status,values,refresh] {
            refresh();
            text->clear();
            if(!runAction("session.help",values(),"Command help")) {
                status->setText("Not sent; the console says why.");
                return;
            }
            status->setText("The engine's own text for "+lastDispatched+
                            ", as it prints it in the console.");
            // Set after dispatch, which clears any earlier tap.
            outputTap=[text](const QString &printed) {
                auto cursor=text->textCursor();
                cursor.movePosition(QTextCursor::End);
                cursor.insertText(printed);
            };
        });
        // renderState refreshes availability through this hidden button.
        auto refreshButton=new QPushButton(dialog);
        refreshButton->hide();
        connect(refreshButton,&QPushButton::clicked,dialog,refresh);
        dialog->setProperty("refresh",QVariant::fromValue<QObject *>(refreshButton));
        commandHelpDialog=dialog;
        refresh();
    }
    if(!topic.isEmpty()) {
        commandHelpDialog->findChild<QComboBox *>("helpScope")->setCurrentIndex(0);
        commandHelpDialog->findChild<QLineEdit *>("helpTopic")->setText(topic);
    }
    if(auto refresh=commandHelpDialog->property("refresh").value<QObject *>())
        QMetaObject::invokeMethod(refresh,"click");
    commandHelpDialog->show();
    commandHelpDialog->raise();
}

// ---- Working directory ---------------------------------------------------------

void Shell::showWorkingDirectory()
{
    if(!workingDirectoryDialog) {
        auto dialog=new QDialog(this);
        dialog->setObjectName("workingDirectoryDialog");
        dialog->setWindowTitle("Working directory");
        dialog->resize(680,300);
        auto layout=new QVBoxLayout(dialog);
        auto form=new QFormLayout;
        auto published=new QLabel(dialog);
        published->setObjectName("wdPublished");
        published->setTextInteractionFlags(Qt::TextSelectableByMouse);
        published->setWordWrap(true);
        form->addRow("Engine directory:",published);
        auto launch=new QLabel(dialog);
        launch->setObjectName("wdLaunch");
        launch->setTextInteractionFlags(Qt::TextSelectableByMouse);
        launch->setWordWrap(true);
        form->addRow("Started in:",launch);
        auto targetRow=new QHBoxLayout;
        auto target=new QLineEdit(dialog);
        target->setObjectName("wdTarget");
        target->setPlaceholderText("an existing directory; a relative one is taken from the engine directory");
        auto browse=new QPushButton("Browse...",dialog);
        browse->setObjectName("wdBrowse");
        Theme::setRole(browse,"command","folder-open");
        targetRow->addWidget(target,1);
        targetRow->addWidget(browse);
        auto targetLabel=new QLabel("&Change to:",dialog);
        targetLabel->setBuddy(target);
        form->addRow(targetLabel,targetRow);
        auto command=new QLabel(dialog);
        command->setObjectName("wdCommand");
        command->setTextInteractionFlags(Qt::TextSelectableByMouse);
        command->setWordWrap(true);
        form->addRow("Command:",command);
        layout->addLayout(form);
        auto note=new QLabel("The engine publishes its own directory on every snapshot. "
            "Relative names in read, load, dump and the other file commands resolve "
            "there before EVOLVERPATH is searched. The whereami command is not a "
            "directory query: it prints a stack trace at a debugging breakpoint.",dialog);
        note->setObjectName("wdNote");
        note->setWordWrap(true);
        layout->addWidget(note);
        auto status=new QLabel(dialog);
        status->setObjectName("wdStatus");
        status->setWordWrap(true);
        layout->addWidget(status);
        auto buttons=new QHBoxLayout;
        auto manual=manualButton(dialog,"wdManual");
        if(auto spec=Actions::find("session.chdir"))
            manual->setProperty("manualUrl",Actions::manualUrl(*spec,Actions::documentationRoot()));
        auto change=new QPushButton("C&hange directory",dialog);
        change->setObjectName("wdChange");
        auto closeButton=new QPushButton("Close",dialog);
        Theme::setRole(change,"primary","folder-open"); Theme::setRole(closeButton,"command");
        buttons->addWidget(manual);
        buttons->addStretch(1);
        buttons->addWidget(change);
        buttons->addWidget(closeButton);
        layout->addLayout(buttons);
        connect(closeButton,&QPushButton::clicked,dialog,&QDialog::hide);

        // A relative name means what the engine would make of it: relative
        // to the engine's directory, not to this window's.
        auto absolute=[this,target] {
            const auto text=target->text().trimmed();
            if(text.isEmpty() || QDir::isAbsolutePath(text)) return text;
            const auto base=publishedValues().value("working_directory").toString();
            return QDir(base.isEmpty()?(engine?engine->workingDirectory():QDir::currentPath()):base)
                   .absoluteFilePath(text);
        };
        auto refresh=[this,launch,command,change,status,absolute] {
            launch->setText(engine?QDir::toNativeSeparators(engine->workingDirectory()):QString("-"));
            const auto spec=Actions::find("session.chdir");
            if(!spec) return;
            QString problem;
            const auto preview=Actions::preview(*spec,{{"path",absolute()}},&problem);
            command->setText(preview.isEmpty()?problem:preview);
            const auto availability=Actions::availability(*spec,publishedValues(),haveEngineState());
            change->setEnabled(!preview.isEmpty() && availability.usable());
            if(!availability.usable()) status->setText("Not available: "+availability.explanation);
            else if(status->text().startsWith("Not available")) status->clear();
        };
        connect(target,&QLineEdit::textChanged,dialog,refresh);
        connect(browse,&QPushButton::clicked,dialog,[this,dialog,target] {
            const auto base=publishedValues().value("working_directory").toString();
            const auto chosen=QFileDialog::getExistingDirectory(dialog,"Engine working directory",base);
            if(!chosen.isEmpty()) target->setText(QDir::toNativeSeparators(chosen));
        });
        connect(change,&QPushButton::clicked,dialog,[this,dialog,status,absolute] {
            const auto path=absolute();
            if(!runAction("session.chdir",{{"path",path}},"Working directory")) {
                status->setText("Not sent; the console says why.");
                return;
            }
            dialog->setProperty("requested",path);
            status->setText("Sent "+lastDispatched+"; waiting for the engine.");
        });
        auto refreshButton=new QPushButton(dialog);
        refreshButton->hide();
        connect(refreshButton,&QPushButton::clicked,dialog,refresh);
        dialog->setProperty("refresh",QVariant::fromValue<QObject *>(refreshButton));
        workingDirectoryDialog=dialog;
    }
    renderSession();
    workingDirectoryDialog->show();
    workingDirectoryDialog->raise();
}

// ---- menus ---------------------------------------------------------------------

void Shell::buildSessionControls()
{
    auto file=menuTitled(menuBar(),"File");
    QAction *exit=nullptr;
    if(file)
        for(auto action : file->actions())
            if(action->text()=="E&xit") exit=action;
    if(exit) {
        exit->setObjectName("exitAction");
        exit->setToolTip("Asks before unsaved documents are lost, then ends the engine "
                         "with its own quit (exit code 0) and closes the window");
    }
    auto before=[&](QAction *action) {
        if(!file) return;
        if(exit) file->insertAction(exit,action); else file->addAction(action);
    };
    // The registry's Close model item, next to Exit rather than at the end.
    if(auto close=registryActions.value("session.quit")) {
        if(file) file->removeAction(close);
        close->setToolTip("Sends quit: the engine releases the model and waits at its "
                          "file-name prompt; Open loads another datafile");
        before(close);
    }
    auto directory=new QAction("&Working directory...",this);
    directory->setObjectName("workingDirectoryAction");
    directory->setToolTip("Shows the engine's own working directory and changes it with chdir");
    connect(directory,&QAction::triggered,this,[this] { showWorkingDirectory(); });
    before(directory);
    if(file && exit) file->insertSeparator(exit);

    if(auto help=menuTitled(menuBar(),"Help")) {
        auto commandHelp=new QAction("&Command help...",this);
        commandHelp->setObjectName("commandHelpAction");
        commandHelp->setToolTip("Shows the engine's own help <topic> text next to its manual anchor");
        connect(commandHelp,&QAction::triggered,this,[this] { showCommandHelp(); });
        help->insertAction(help->actions().value(0),commandHelp);
        // D-221: console aids and the optional AI help key.
        auto tips=new QAction("Console &tips",this);
        tips->setObjectName("consoleTipsAction");
        tips->setToolTip("Prints the console's completion, history, check and help keys in the console");
        connect(tips,&QAction::triggered,this,[this] { showConsoleTips(); });
        help->insertAction(help->actions().value(1),tips);
        auto aiKey=new QAction("&AI help key...",this);
        aiKey->setObjectName("aiKeyAction");
        aiKey->setToolTip("Sets the Gemini API key that help <question> uses; stored in your user settings");
        connect(aiKey,&QAction::triggered,this,[this] { editAiKey(); });
        help->insertAction(help->actions().value(2),aiKey);
        help->insertSeparator(help->actions().value(3));
    }

    exitTimer=new QTimer(this);   // I5: armed only while Exit runs
    exitTimer->setObjectName("exitPump");
    connect(exitTimer,&QTimer::timeout,this,&Shell::pumpExit);

}
