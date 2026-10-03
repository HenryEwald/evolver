// Phase 11 - the shell side of the shared action registry.
//
// The menus are built from the registry, the action search searches it, the
// generated forms are built from it, and the phase-10 toolbar controls run
// through it. Everything ends in `Shell::dispatch`, the single dispatcher of
// D-031, so History still records the exact command that was sent.
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include <QAction>
#include <QJsonObject>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QScreen>
#include <QPlainTextEdit>
#include <QShortcut>
#include <QToolBar>

QJsonObject Shell::publishedValues() const
{
    return engine && engine->haveState ? engine->stateValues : QJsonObject();
}

bool Shell::haveEngineState() const
{
    return engine && engine->haveState;
}

bool Shell::runAction(const ActionSpec &action,const QMap<QString,QString> &values,
                      const QString &origin,bool useLetterDefinition)
{
    const auto status=Actions::availability(action,publishedValues(),haveEngineState());
    if(!status.usable()) {
        transcript->appendPlainText("["+action.title+" not sent: "+
                                    status.explanation+"]");
        return false;
    }
    ActionSpec effective=action;
    if(useLetterDefinition && !action.letterTemplate.isEmpty())
        effective.commandTemplate=action.letterTemplate;
    QString problem;
    const auto command=Actions::preview(effective,values,&problem);
    if(command.isEmpty()) {
        transcript->appendPlainText("["+action.title+" not sent: "+problem+"]");
        return false;
    }
    // `load` is the one action with two engine routes: the startup file-name
    // prompt takes the bare path, READY_MAIN takes this `load` command. The
    // routing lives in openModel, which builds the READY_MAIN command from
    // this same registry entry, so the two stay one description (D-032).
    if(action.id=="startup.load")
        return openModel(values.value("path"));
    if(action.id=="session.system") {
        QMessageBox consent(QMessageBox::Question,"Run external command",
            "Run this command in the engine's working directory?\n\n"+
            values.value("command")+"\n\nEvolver command:\n"+command,
            QMessageBox::Yes|QMessageBox::No,this);
        consent.setObjectName("externalCommandConfirmation");
        consent.setTextFormat(Qt::PlainText);
        consent.setDefaultButton(QMessageBox::No);
        if(screen() && !screen()->availableGeometry().intersects(frameGeometry()))
            consent.move(pos()+QPoint(30,30));
        if(consent.exec()!=QMessageBox::Yes) return false;
    }
    return dispatch(command,origin);
}

bool Shell::runAction(const QString &id,const QMap<QString,QString> &values,
                      const QString &origin)
{
    if(auto action=Actions::find(id)) return runAction(*action,values,origin);
    transcript->appendPlainText("[No registered action "+id+"]");
    return false;
}

ActionForm *Shell::openActionForm(const QString &id)
{
    // 21ae: these two have their own dialogs, which show the engine's help
    // text and its published working directory next to the same command.
    if(id=="session.help") { showCommandHelp(); return nullptr; }
    if(id=="session.chdir") { showWorkingDirectory(); return nullptr; }
    auto action=Actions::find(id);
    if(!action) return nullptr;
    auto form=new ActionForm(*action,this,this);
    form->setAttribute(Qt::WA_DeleteOnClose);
    if(screen() && !screen()->availableGeometry().intersects(frameGeometry()))
        form->move(pos()+QPoint(30,30));
    form->show();
    form->raise();
    return form;
}

void Shell::openActionSearch()
{
    auto search=new ActionSearch(this,this);
    search->setAttribute(Qt::WA_DeleteOnClose);
    search->show();
    search->raise();
}

void Shell::buildActionMenus()
{
    for(const auto &action : Actions::all()) {
        // Open and Save snapshot already have File-menu entries that run these
        // same registry rows, so they are not added twice. They stay in the
        // registry for the action search and for their generated forms.
        // 21ae: Command help and Working directory are dialogs of their own
        // (gui/session.cpp) that run these rows.
        if(action.id=="startup.load"||action.id=="file.dump"||
           action.id=="session.help"||action.id=="session.chdir") {
            registryActions.insert(action.id,nullptr);
            continue;
        }
        QMenu *target=nullptr;
        for(auto entry : menuBar()->actions()) {
            if(!entry->menu()) continue;
            auto title=entry->text(); title.remove('&');
            if(title==action.menu) { target=entry->menu(); break; }
        }
        if(!target) continue;
        // The provisional placeholder is replaced the first time a real action
        // lands in its menu.
        for(auto existing : target->actions())
            if(!existing->isEnabled() &&
               existing->text().startsWith("Provisional shell"))
                target->removeAction(existing);
        auto item=new QAction(action.title,this);
        item->setObjectName("action_"+action.id);
        const QString id=action.id;
        connect(item,&QAction::triggered,this,[this,id] {
            auto spec=Actions::find(id);
            if(!spec) return;
            if(spec->parameters.isEmpty() && spec->letterTemplate.isEmpty())
                runAction(*spec,QMap<QString,QString>(),"Menu: "+spec->title);
            else openActionForm(id);
        });
        target->addAction(item);
        registryActions.insert(action.id,item);
    }

    auto tools=findChild<QToolBar *>("workspace");
    if(tools) {
        auto search=tools->addAction("Search actions");
        search->setObjectName("actionSearchAction");
        search->setShortcut(QKeySequence("Ctrl+Shift+A"));
        search->setToolTip("Find an operation by name, command or keyword "
                           "(Ctrl+Shift+A)");
        connect(search,&QAction::triggered,this,&Shell::openActionSearch);
        addAction(search);
    }
    refreshActionAvailability();
}

void Shell::refreshActionAvailability()
{
    if(registryActions.isEmpty()) return;
    const auto values=publishedValues();
    const bool have=haveEngineState();
    for(auto entry=registryActions.constBegin();entry!=registryActions.constEnd();++entry) {
        auto action=Actions::find(entry.key());
        if(!action || !entry.value()) continue;
        const auto status=Actions::availability(*action,values,have);
        entry.value()->setEnabled(status.usable());
        QString error;
        const auto preview=Actions::preview(*action,Actions::defaults(*action),&error);
        QString tip=status.usable()?
            (action->parameters.isEmpty()?
                 "Sends the engine command \""+preview+"\"":
                 "Opens a form; sends \""+preview+"\" with these values"):
            status.explanation;
        const auto disclosure=Actions::letterDisclosure(*action,values,have);
        if(!disclosure.isEmpty()) tip+="\n"+disclosure;
        entry.value()->setToolTip(tip);
    }
}
