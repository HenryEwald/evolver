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
#include <QRegularExpression>
#include <QPlainTextEdit>
#include <QShortcut>
#include <QToolBar>
#include <QUuid>

QJsonObject Shell::publishedValues() const
{
    return engine && engine->haveState ? engine->stateValues : QJsonObject();
}

bool Shell::haveEngineState() const
{
    return engine && engine->haveState;
}

QString Shell::captureMeshOperand(const ParamSpec &parameter,QString *value)
{
    if(!engine || !engine->ready || engine->busy() || selectionStale ||
       !selection.isSet() || selection.fingerprint.isEmpty() ||
       selection.generation!=engine->stateGeneration || selection.revision!=engine->stateRevision ||
       !parameter.choices.contains(selection.typeWord()) || selection.ordinal>INT_MAX)
        return QString();
    // Bound retained captures. An evicted form refuses; it cannot retarget.
    if(meshOperands.size()>=64) meshOperands.clear();
    const auto token=QUuid::createUuid().toString();
    meshOperands.insert(token,{selection,engine->session});
    *value=parameter.choices.size()>1?selection.reference():
        (selection.inverted && selection.type!=ElementKey::Vertex?"-":"")+QString::number(selection.ordinal);
    return token;
}

QString Shell::meshOperandProblem(const ActionSpec &action,const QMap<QString,QString> &values) const
{
    QList<ElementKey> operands;
    for(const auto &parameter : action.parameters) {
        if(parameter.kind!=ParamSpec::SelectedElement || !Actions::applies(parameter,values)) continue;
        const auto it=meshOperands.constFind(values.value(parameter.id+".identity"));
        if(!engine || !engine->ready || engine->busy() || !engine->inputContext().isEmpty())
            return "Wait for the engine's main prompt before capturing or sending operands.";
        if(it==meshOperands.cend()) return "Capture each operand from a confirmed selection.";
        const auto &key=it->key;
        if(it->session!=engine->session || key.generation!=engine->stateGeneration ||
           key.revision!=engine->stateRevision)
            return "A captured operand is stale. Select and capture each element again.";
        const auto expected=parameter.choices.size()>1?key.reference():
            (key.inverted && key.type!=ElementKey::Vertex?"-":"")+QString::number(key.ordinal);
        if(!parameter.choices.contains(key.typeWord()) || values.value(parameter.id)!=expected)
            return "The operand does not match its confirmed typed, oriented identity.";
        operands << key;
    }
    for(int i=0;i<operands.size();++i)
        for(int j=i+1;j<operands.size();++j)
            if(operands[i].type==operands[j].type && operands[i].ordinal==operands[j].ordinal)
                return operands.size()==2?
                    "Choose two different source elements, including across display copies.":
                    "Capture each element once, including across display copies.";
    return QString();
}

// 21am2. evalmore.c CREATE_VERTEX_ reads one coordinate per space dimension
// (a different count is parse ERROR 2217); CREATE_FACET_ takes oriented edges
// in the string and soapfilm models but writes exactly the given vertex IDs
// into a simplex facet's corner array, so a simplex count other than surface
// dimension + 1 would leave corners unset or write past them, and a Lagrange
// simplex facet would have no interior control points.
QString Shell::elementCreationProblem(const ActionSpec &action,const QMap<QString,QString> &values) const
{
    if(action.coverageRow!="model.create_elements" || !haveEngineState()) return QString();
    const auto published=publishedValues();
    if(action.id=="model.new_vertex") {
        const auto dimension=published.value("space_dimension").toString().toLongLong();
        const auto given=Actions::splitArguments(values.value("coordinates")).size();
        if(dimension>0 && given!=dimension)
            return QString("Enter exactly %1 coordinates, one per space dimension (engine ERROR 2217).").arg(dimension);
    }
    if(action.id=="model.new_facet") {
        const auto representation=published.value("representation").toString();
        const bool typed=values.value("loop")=="typed IDs";
        const auto given=typed?values.value("ids").split(QRegularExpression("[\\s,]+"),Qt::SkipEmptyParts).size():
            values.value("loop").section(' ',0,0).toInt();
        if(representation=="simplex") {
            const auto corners=published.value("surface_dimension").toString().toLongLong()+1;
            if(!typed) return "In the simplex model a facet is given by its vertices; type the vertex IDs.";
            if(published.value("model_type").toString()!="linear")
                return "new_facet sets only a simplex facet's corner vertices; convert to the linear model first.";
            if(given!=corners)
                return QString("A simplex facet here has exactly %1 vertices (surface dimension + 1).").arg(corners);
            if(values.value("ids").contains('-')) return "Simplex vertex IDs are positive.";
        } else if(representation=="soapfilm" && given<3)
            return "A soapfilm facet boundary needs at least three edges.";
    }
    return QString();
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
    const auto operandProblem=meshOperandProblem(action,values);
    if(!operandProblem.isEmpty()) {
        transcript->appendPlainText("["+action.title+" not sent: "+operandProblem+"]");
        return false;
    }
    const auto creationProblem=elementCreationProblem(action,values);
    if(!creationProblem.isEmpty()) {
        transcript->appendPlainText("["+action.title+" not sent: "+creationProblem+"]");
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
    if(action.id=="evolve.jiggle_once" || action.id=="evolve.longj" || action.id=="evolve.gravity_prompt" || action.id=="mesh.torus_duplicate" || action.id=="model.order_prompt") {
        if(!engine || !engine->ready || engine->busy() || !engine->inputContext().isEmpty() || !promptPlan.isEmpty()) return false;
        if(action.id=="mesh.torus_duplicate" && values.value("period").toLongLong()>
           publishedValues().value("space_dimension").toString().toLongLong()) {
            transcript->appendPlainText("[Torus duplication not sent: period exceeds the published space dimension]");
            return false;
        }
        // model.c change_model: a linear model above three dimensions returns
        // before its prompt, so the planned reply would wait for nothing.
        if(action.id=="model.order_prompt" && publishedValues().value("model_type").toString()=="linear" &&
           publishedValues().value("space_dimension").toString().toLongLong()>3) {
            transcript->appendPlainText("[M not sent: the engine supports space dimension > 3 only in the linear model]");
            return false;
        }
        if(action.id=="evolve.longj") {
            const int dimension=publishedValues().value("space_dimension").toString().toInt();
            for(const auto &key : {"wave","amplitude"}) {
                const auto v=values.value(key).trimmed();
                if(!v.isEmpty() && v!="r" && v.split(QRegularExpression("\\s+"),Qt::SkipEmptyParts).size()!=dimension) {
                    transcript->appendPlainText("[Long jiggle not sent: each vector needs "+QString::number(dimension)+" components]");
                    return false;
                }
            }
        }
        for(const auto &p : action.parameters) if(!p.prompt.isEmpty() && Actions::applies(p,values))
            promptPlan.append({p.prompt,values.value(p.id).trimmed(),false});
        promptPlanName=action.title;
        if(dispatch(command,origin)) return true;
        promptPlan.clear(); promptPlanName.clear(); return false;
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
