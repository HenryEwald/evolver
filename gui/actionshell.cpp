// Phase 11 - the shell side of the shared action registry.
//
// The menus are built from the registry, the action search searches it, the
// generated forms are built from it, and the phase-10 toolbar controls run
// through it. Everything ends in `Shell::dispatch`, the single dispatcher of
// D-031, so History still records the exact command that was sent.
#include "learn/recordstage.h"
#include "actions.h"
#include "theme.h"
#include "engine.h"
#include "shell.h"
#include "refreshprobe.h"
#include "researchpanel.h"
#include "criticalpanel.h"
#include "constraintview.h"
#include "viewport.h"
#include <QAction>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QFileInfo>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QScreen>
#include <QStatusBar>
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
    if(!engine || !engine->ready || engine->busy() || !selectionIdentityProblem().isEmpty() ||
       selection.fingerprint.isEmpty() ||
       !parameter.choices.contains(selection.typeWord()) || selection.ordinal>INT_MAX)
        return QString();
    // Bound retained captures. An evicted form refuses; it cannot retarget.
    if(meshOperands.size()>=64) meshOperands.clear();
    const auto token=QUuid::createUuid().toString();
    meshOperands.insert(token,{selection,engine->session,selectionEntry});
    *value=parameter.orientedReference?
        selection.typeWord()+"["+(selection.inverted?"-":"")+QString::number(selection.ordinal)+"]":
        parameter.choices.size()>1?selection.reference():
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
        const auto expected=parameter.orientedReference?
            key.typeWord()+"["+(key.inverted?"-":"")+QString::number(key.ordinal)+"]":
            parameter.choices.size()>1?key.reference():
            (key.inverted && key.type!=ElementKey::Vertex?"-":"")+QString::number(key.ordinal);
        if(!parameter.choices.contains(key.typeWord()) || values.value(parameter.id)!=expected)
            return "The operand does not match its confirmed typed, oriented identity.";
        if(action.id=="analysis.dihedral" &&
           key.typeWord()!=(publishedValues().value("representation").toString()=="string"?"vertex":"edge"))
            return "dihedral requires a string vertex (ERROR 1466) or soap-film edge (ERROR 1465).";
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

// 21an. Measured with bin/evolver.exe -p1 on fe/cube.fe: `set facet frontbody
// 9` with no body 9 silently clears the facet's body and `frontbody 0` makes
// it some other body, so only a published body is sent. Period shifts need
// the torus model, one shift per period (space dimension).
QString Shell::elementFlagProblem(const ActionSpec &action,const QMap<QString,QString> &values) const
{
    if(action.coverageRow!="model.orientation_and_wrap" || !haveEngineState()) return QString();
    const auto published=publishedValues();
    if((action.id=="model.frontbody" || action.id=="model.backbody") && values.value("operation")=="set") {
        const auto body=values.value("body").trimmed();
        for(const auto &v : published.value("bodies").toArray())
            if(v.toObject().value("ordinal").toString()==body) return QString();
        const auto listed=published.value("bodies_listed").toString().toLongLong();
        const auto total=published.value("counts").toObject().value("bodies").toString().toLongLong();
        return listed<total?
            QString("Body %1 is not in the engine's published body list, which is truncated; it cannot be confirmed.").arg(body):
            QString("There is no body %1 in this model. Create one with Create body.").arg(body);
    }
    if(action.id=="model.wrap_vertex" && values.value("transform")=="torus period shifts") {
        if(!published.value("capabilities").toObject().value("torus").toBool())
            return "Period shifts need a torus model; use a group element code.";
        const auto dimension=published.value("space_dimension").toString().toLongLong();
        const auto given=values.value("shifts").split(QRegularExpression("[\\s,]+"),Qt::SkipEmptyParts).size();
        if(given!=dimension)
            return QString("Enter exactly %1 period shifts, one per period.").arg(dimension);
    }
    return QString();
}

// 21ao. The published quantity entry with this name, or the quantity whose
// attached method instance has it.
static QJsonObject publishedQuantity(const QJsonObject &published,const QString &name,
                                     bool instance,QJsonObject *method=nullptr)
{
    for(const auto &item : published.value("quantities").toArray()) {
        const auto q=item.toObject();
        if(!instance) { if(q.value("name").toString()==name) return q; continue; }
        for(const auto &m : q.value("methods").toArray())
            if(m.toObject().value("name").toString()==name) {
                if(method) *method=m.toObject();
                return q;
            }
    }
    return QJsonObject();
}

// 21ao. Measured with bin/evolver.exe -p1 on fe/cube.fe: an unknown name is
// ERROR 4004 (on_quantity), 3813 (on_method_instance) or 1899 (list), so a
// quantity is checked against the published list. Method instances are
// published only when attached to a quantity, and `define method_instance`
// can add others, so an unpublished instance name is left to the engine.
QString Shell::quantityToolProblem(const ActionSpec &action,const QMap<QString,QString> &values) const
{
    // UI sweep: a procedure-name field is checked against the procedure and
    // function names the engine publishes in `symbols` (bridge.c
    // add_symbols), so the form refuses "pp" in a model that has no pp
    // instead of sending a command the engine rejects.
    if((action.id=="debug.breakpoint" || action.id=="debug.exprint") && haveEngineState()) {
        const auto published=publishedValues();
        if(!published.contains("symbols")) return QString();
        const auto name=values.value("procedure").trimmed();
        if(published.value("extra_symbol_names").toString().split(' ',Qt::SkipEmptyParts).contains(name)) return QString();
        QStringList known;
        for(const auto &item : published.value("symbols").toArray()) {
            const auto s=item.toObject();
            const auto kind=s.value("kind").toString();
            if(kind=="procedure" || kind=="function") known << s.value("name").toString();
        }
        if(known.contains(name)) return QString();
        return known.isEmpty()?QString("This model defines no procedures or functions."):
            QString("There is no procedure or function %1 in this model (it has %2).")
                .arg(name,known.mid(0,6).join(", ")+(known.size()>6?", ...":""));
    }
    // UI sweep: graphgen.c refuses slice_view with every normal component of
    // slice_coeff zero (ERROR 1900), and the GUI asks for a display after each
    // command, so turning it on first made every later command fail.
    if(action.id=="display.slice_view" && values.value("state")=="on" && haveEngineState()) {
        const auto display=publishedValues().value("display").toObject();
        if(!display.contains("slice_coeff")) return QString();
        const auto coeff=display.value("slice_coeff").toArray();
        bool normal=false;
        for(int i=0;i+1<coeff.size();++i) normal|=coeff[i].toString().toDouble()!=0.0;
        if(!normal)
            return "Set the slice plane first (View > Set a slice-plane coefficient): "
                   "the engine refuses slice_view while every slice_coeff normal component is 0.";
        return QString();
    }
    // UI sweep: pop_tri_to_edge and pop_quad_to_quad act on facets and
    // pop_edge_to_tri on edges (doc/commands.htm); the engine refuses any
    // other element type (ERROR 2804).
    if(action.id=="mesh.pop_modes") {
        const auto mode=values.value("mode");
        const QString needed=mode=="pop_edge_to_tri"?"edge":"facet";
        const auto selector=values.value("selector").trimmed().toLower();
        if(!selector.startsWith(needed))
            return QString("%1 acts on %2s; the elements must be %2s, for example %2[1].").arg(mode,needed);
        return QString();
    }
    if((action.id!="analysis.list_quantity" && action.id!="analysis.on_quantity" &&
        action.id!="analysis.total") || !haveEngineState())
        return QString();
    const auto published=publishedValues();
    const auto name=values.value("name").trimmed();
    if(!publishedQuantity(published,name,false).isEmpty()) return QString();
    const auto listed=published.value("quantities_listed").toString().toLongLong();
    const auto total=published.value("counts").toObject().value("quantities").toString().toLongLong();
    return listed<total?
        QString("Quantity %1 is not in the engine's published quantity list, which is truncated; it cannot be confirmed.").arg(name):
        QString("There is no quantity %1 in this model.").arg(name);
}

// 21an. What the engine last published for the captured element, so the form
// shows the value its command changes.
QString Shell::operandCurrentValue(const ActionSpec &action,const QMap<QString,QString> &values) const
{
    // 21at: the published owner flag the toggle changes.
    if(action.id=="hessian.metric_convert" || action.id=="hessian_menu.project_constraints") {
        if(!haveEngineState()) return QString();
        const auto so=publishedValues().value("second_order").toObject();
        const QString key=action.id=="hessian.metric_convert"?"metric_convert":"move_constraints";
        if(!so.contains(key)) return "Current: not published by this engine";
        const bool on=so.value(key).toBool();
        return action.id=="hessian.metric_convert"?
            QString("Current: metric_convert %1").arg(on?"on":"off"):
            QString("Current: projecting global constraints in move %1; M changes it to %2")
                .arg(on?"on":"off",on?"off":"on");
    }
    // 21ao: the published quantity, method instance or quantity mode.
    if(action.id=="model.convert_to_quantities") {
        if(!haveEngineState()) return QString();
        return publishedValues().value("everything_quantities").toBool()?
            "Current: everything_quantities 1 (already named quantities)":
            "Current: everything_quantities 0 (old-style energies)";
    }
    if(action.id=="analysis.solve") return haveEngineState()?Actions::solveResult(publishedValues()):QString();
    if(action.id.startsWith("analysis.") && action.coverageRow!="model.orientation_and_wrap") {
        if(!haveEngineState()) return QString();
        const bool instance=action.id.endsWith("method_instance");
        const auto name=values.value("name").trimmed();
        QJsonObject m;
        const auto q=publishedQuantity(publishedValues(),name,instance,&m);
        if(q.isEmpty())
            return instance?"Current: "+name+" is not a published method instance (only "
                            "instances attached to a quantity are published)":
                            "Current: "+name+" is not a published quantity";
        if(!instance)
            return QString("Current: %1 %2 quantity, value %3, %4 method instance%5")
                .arg(name,q.value("kind").toString(),q.value("value").toString())
                .arg(q.value("method_count").toString()).arg(q.value("method_count").toString()=="1"?"":"s");
        QStringList options;
        if(m.value("global").toBool()) options << "global";
        if(m.value("ignore_constraints").toBool()) options << "ignore_constraints";
        if(m.value("ignore_fixed").toBool()) options << "ignore_fixed";
        return QString("Current: %1 method %2 on %3 of quantity %4, value %5%6")
            .arg(name,m.value("method").toString(),m.value("element_type").toString(),
                 q.value("name").toString(),m.value("value").toString())
            .arg(options.isEmpty()?QString():", "+options.join(", "));
    }
    if(action.coverageRow!="model.orientation_and_wrap") return QString();
    const auto id=action.id=="model.wrap_vertex"?QString("vertex"):QString("operand");
    if(action.id!="model.wrap_vertex" && values.value("scope")!="confirmed selection")
        return "Whole model: every "+values.value("element")+
               " the where condition selects. Capture a selection to see one element's current value.";
    const auto it=meshOperands.constFind(values.value(id+".identity"));
    if(it==meshOperands.cend() || it->entry.isEmpty()) return "Capture an element to see its current value.";
    const auto &e=it->entry;
    const auto name=it->key.reference();
    auto yes=[&](const char *key) {
        return e.contains(key)?QString(e.value(key).toBool()?"yes":"no"):QString("not published");
    };
    auto body=[&](const char *key) {
        const auto ref=e.value(key).toObject();
        return ref.value("null").toBool()?QString("none"):"body "+ref.value("ordinal").toString();
    };
    const auto word=action.id.section('.',1);
    if(action.id=="model.wrap_vertex") {
        QStringList x;
        for(const auto &c : e.value("coordinates").toArray()) x << c.toString();
        return "Current: "+name+" at ("+x.join(", ")+")";
    }
    if(action.id=="model.reverse_orientation") {
        const auto orientation=e.value("orientation").toString();
        if(it->key.typeWord()=="edge")
            return "Current: "+name+" from vertex "+e.value("tail").toObject().value("ordinal").toString()+
                   " to vertex "+e.value("head").toObject().value("ordinal").toString()+
                   ", orientation "+(orientation.isEmpty()?"not published":orientation);
        return "Current: "+name+" front "+body("front_body")+", back "+body("back_body")+
               ", orientation "+(orientation.isEmpty()?"not published":orientation);
    }
    if(word=="frontbody" || word=="backbody")
        return "Current: "+name+" front "+body("front_body")+", back "+body("back_body");
    return "Current: "+name+" "+word+" "+yes(word.toUtf8().constData());
}

bool Shell::runAction(const ActionSpec &action,const QMap<QString,QString> &values,
                      const QString &origin,bool useLetterDefinition)
{
    const int recorded=recordStage?recordStage->actionStarts(action.id,action.title,origin):0;
    const QString title=action.title;   // a menu may be rebuilt meanwhile
    const bool done=carryOutAction(action,values,origin,useLetterDefinition);
    if(!done && recorded) recordStage->actionRefused(recorded,title);
    return done;
}

bool Shell::carryOutAction(const ActionSpec &action,const QMap<QString,QString> &values,
                           const QString &origin,bool useLetterDefinition)
{
    if(runResearchAction(*this,action.id)) return true;
    if(Critical::runAction(*this,action.id)) return true;   // D-243: stability.* open their docks
    if(action.id.startsWith("agent.")) { if(auto control=registryActions.value(action.id)) { control->trigger(); return true; } return false; }
    if(action.id=="automation.preferences") { showAutomationPreferences();return true; }
    if(action.id.startsWith("design."))return runDesignAction(action.id);
    if(action.id=="fluid.report")return updateFluidReport();
    if(action.id=="fluid.sweep")return runFluidSweep();
    if(action.id=="fluid.virtual_work"||action.id=="fluid.stability")return runFluidResultsAction(action.id,values.value("offset"));
    const auto prepared=Actions::prepare(action,values,publishedValues(),haveEngineState(),useLetterDefinition);
    const auto &status=prepared.capability;
    if(!status.usable()&&!(designMode&&action.id.startsWith("viewport."))) {
        transcript->appendPlainText("["+action.title+" not sent: "+
                                    status.explanation+"]");
        return false;
    }
    if(action.id.startsWith("viewport.")) {
        if(auto control=viewport->findChild<QAction *>(action.id)) {control->trigger();return true;}
        for(auto control:findChildren<QAction *>())
            if(control->property("navigationId").toString()==action.id) {control->trigger();return true;}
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
    auto flagProblem=elementFlagProblem(action,values);
    if(flagProblem.isEmpty()) flagProblem=quantityToolProblem(action,values);
    if(!flagProblem.isEmpty()) {
        transcript->appendPlainText("["+action.title+" not sent: "+flagProblem+"]");
        return false;
    }
    QString problem=prepared.error;
    const auto &command=prepared.command;
    if(command.isEmpty()) {
        transcript->appendPlainText("["+action.title+" not sent: "+problem+"]");
        return false;
    }
    // 21ax: a Debug prompt answer goes out only while the engine asks at a
    // breakpoint's Debug prompt; anywhere else it would mean something else.
    if(action.id=="debug.step" || action.id=="debug.continue" || action.id=="debug.abort" ||
       action.id=="debug.whereami") {
        if(!engine || engine->inputContext().isEmpty() || !engine->promptFor().startsWith("Debug")) {
            transcript->appendPlainText("["+action.title+" not sent: the engine is not stopped at a breakpoint's Debug prompt]");
            return false;
        }
        return dispatchAnswer(command,origin,currentPrompt());
    }
    // `load` is the one action with two engine routes: the startup file-name
    // prompt takes the bare path, READY_MAIN takes this `load` command. The
    // routing lives in openModel, which builds the READY_MAIN command from
    // this same registry entry, so the two stay one description (D-032).
    if(action.id=="startup.load") {
        const auto path=values.value("path");
        const bool sent=openSharedDatafile(path,"Open");
        // In the Design workspace the file also becomes the Design document;
        // otherwise Open model would change only the engine and Design would
        // look as if the file never opened.
        if(sent&&designMode&&QFileInfo(path).isFile()) {
            const auto suffix=QFileInfo(path).suffix().toLower();
            if(suffix=="fe"||suffix=="evfd") {
                QString why;
                if(!openDesign(path,&why)&&!why.isEmpty())notify(why);
            }
        }
        return sent;
    }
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
    if(action.id=="evolve.jiggle_once" || action.id=="evolve.longj" || action.id=="evolve.gravity_prompt" || action.id=="mesh.torus_duplicate" || action.id=="model.order_prompt" || action.id=="analysis.force_dump" || action.id=="flow.deturck" || action.id=="flow.homothety" || action.id=="debug.alice") {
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
            promptPlan.append({p.prompt,p.kind==ParamSpec::FilePath?
                QFileInfo(values.value(p.id).trimmed()).absoluteFilePath():values.value(p.id).trimmed(),false});
        promptPlanName=action.title;
        if(dispatch(command,origin)) return true;
        promptPlan.clear(); promptPlanName.clear(); return false;
    }
    // 21at: hessian_menu answers only its planned menu letters and replies.
    if(action.id.startsWith("hessian_menu.")) {
        if(!engine || !engine->ready || engine->busy() || !engine->inputContext().isEmpty() || !promptPlan.isEmpty()) return false;
        for(const auto &reply : Actions::hessianMenuReplies(action,values))
            promptPlan.append({reply.first,reply.second,false});
        promptPlanName=action.title;
        if(dispatch(command,origin)) return true;
        promptPlan.clear(); promptPlanName.clear(); return false;
    }
    // Read-back files belong to the exact reviewed form, not a raw command.
    const auto path=vertexInspectionPaths.value(action.commandTemplate);
    if(!path.isEmpty()) {
        if(!vertexInspectionPendingPath.isEmpty()) return false;
        vertexInspectionPendingPath=path;
        vertexInspectionPendingAttribute=action.id.section('.',1);
        vertexInspectionPendingKey=meshOperands.value(values.value("operand.identity")).key;
        vertexInspectionSession=engine->session;
        if(dispatch(command,origin)) return true;
        vertexInspectionPendingPath.clear();
        return false;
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
    if(runResearchAction(*this,id)) return nullptr;
    if(Critical::runAction(*this,id)) return nullptr;
    if(id.startsWith("agent.")) { runAction(id,{},"Agent"); return nullptr; }
    if(id=="display.constraints"){showConstraintView(*this);return nullptr;}
    if(id.startsWith("design.")) {runDesignAction(id);return nullptr;}
    if(id.startsWith("viewport.")) {runAction(id,{},"Navigation");return nullptr;}
    // 21ae: these two have their own dialogs, which show the engine's help
    // text and its published working directory next to the same command.
    if(id=="session.help") { showCommandHelp(); return nullptr; }
    if(id=="session.chdir") { showWorkingDirectory(); return nullptr; }
    if(id=="analysis.mean_curvature" || id=="analysis.vertexnormal" ||
       id=="analysis.length" || id=="analysis.area" || id=="analysis.valence" ||
       id=="analysis.oid" || (Actions::find(id) && Actions::find(id)->coverageRow=="analysis.geometry_queries")) return openVertexInspection(id);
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

QMenu *Shell::workspaceMenu(const QString &workspace)
{
    const QString name=workspace=="Evolve"?"evolutionMenu":"fluidDesignMenu";
    if(auto found=findChild<QMenu *>(name)) return found;
    for(auto entry:menuBar()->actions()) {
        auto model=entry->menu();
        if(!model || QString(entry->text()).remove('&')!="Model") continue;
        auto menu=new QMenu(workspace=="Evolve"?"&Evolution":"&Fluid design",model);
        menu->setObjectName(name);
        auto separator=findChild<QAction *>("modelWorkspaceSeparator");
        if(!separator) {
            separator=new QAction(model);
            separator->setObjectName("modelWorkspaceSeparator");
            separator->setSeparator(true);
            model->insertAction(model->actions().value(0),separator);
        }
        model->insertMenu(separator,menu);
        return menu;
    }
    return nullptr;
}

void Shell::buildActionMenus()
{
    setProperty("availabilitySnapshot",QVariant());
    for(const auto &action : Actions::all()) {
        // VP4 has boundary-aware checkable controls and the same popup in View
        // and the HUD; action search routes to those production controls.
        if(action.id=="viewport.section" || action.id.startsWith("viewport.section_")) {
            registryActions.insert(action.id,nullptr);continue;
        }
        // Open and Save snapshot already have File-menu entries that run these
        // same registry rows, so they are not added twice. They stay in the
        // registry for the action search and for their generated forms.
        // 21ae: Command help and Working directory are dialogs of their own
        // (gui/session.cpp) that run these rows.
        if(action.id=="automation.preferences" || action.id.startsWith("agent.")) continue;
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
        // D-310: Evolve and Design name workspaces. Their commands are in
        // submenus at the top of Model, so the menu bar does not repeat the tabs.
        if(!target && (action.menu=="Evolve" || action.menu=="Design")) target=workspaceMenu(action.menu);
        if(!target) continue;
        // The provisional placeholder is replaced the first time a real action
        // lands in its menu.
        for(auto existing : target->actions())
            if(!existing->isEnabled() &&
               existing->text().startsWith("Provisional shell"))
                target->removeAction(existing);
        auto item=new QAction(action.title,this);
        if(!action.icon.isEmpty())Theme::themed(item,action.icon);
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
    REFRESH_PROBE("Shell::refreshActionAvailability");
    const auto values=publishedValues();
    const bool have=haveEngineState();
    // D-154: state and command-status callbacks can refresh the same owner
    // snapshot repeatedly. Reuse only an exactly equal published object and
    // have-state flag; menu reconstruction invalidates this result.
    const auto previous=property("availabilitySnapshot");
    if(previous.isValid() && previous.value<QJsonObject>()==values &&
       property("availabilityHaveState").toBool()==have) {
        // renderSession also updates this QAction. Preserve the registry's
        // final rule after that independent update, even for the same state.
        if(auto close=registryActions.value("session.quit"))
            close->setEnabled(Actions::availability(*Actions::find("session.quit"),values,have).usable());
        return;
    }
    for(auto entry=registryActions.constBegin();entry!=registryActions.constEnd();++entry) {
        auto action=Actions::find(entry.key());
        if(!action || !entry.value()) continue;
        const auto status=Actions::availability(*action,values,have);
        entry.value()->setEnabled(status.usable());
        // D-149: the registry's default command text is immutable. Retain
        // that text; availability and letter disclosure still use this state.
        auto commandTip=entry.value()->property("defaultCommandTip");
        if(!commandTip.isValid()) {
            QString error;
            const auto preview=Actions::preview(*action,Actions::defaults(*action),&error);
            commandTip=action->parameters.isEmpty()?
                "Sends the engine command \""+preview+"\"":
                "Opens a form; sends \""+preview+"\" with these values";
            entry.value()->setProperty("defaultCommandTip",commandTip);
        }
        QString tip=status.usable()?commandTip.toString():status.explanation;
        if(action->id.startsWith("design."))tip="Edits the local Design document; no engine command";
        if(action->id.startsWith("stability."))tip="Opens the Stability tools; their buttons send engine commands through History";
        if(action->id=="stability.convergence")tip="Opens the Convergence monitor; it only reads output and sends no command";
        const auto disclosure=Actions::letterDisclosure(*action,values,have);
        if(!disclosure.isEmpty()) tip+="\n"+disclosure;
        entry.value()->setToolTip(tip);
    }
    setProperty("availabilitySnapshot",QVariant::fromValue(values));
    setProperty("availabilityHaveState",have);
}

void Shell::openActionSearchFor(const QString &text)
{
    auto search=new ActionSearch(this,this);
    search->setAttribute(Qt::WA_DeleteOnClose);
    if(auto *filter=search->findChild<QLineEdit *>("actionSearchFilter")) filter->setText(text);
    search->show();
    search->raise();
    search->activateWindow();
}
