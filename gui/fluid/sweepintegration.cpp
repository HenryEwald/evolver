#include "sweepinternal.h"
#include "evaluator.h"
#include "obstacleunion.h"
#include "tankvolume.h"
#include "../authoring/programsource.h"
#include <QRegularExpression>
#include <cmath>
#include <functional>
#include <limits>
#include <algorithm>
namespace Fluid {
namespace {
Authoring::Statement call(const Authoring::ProgramDocument &program,const QString &name,const QString &argument={})
{
    Authoring::Statement statement;
    statement.authorId=Authoring::newAuthorId();
    statement.kind=Authoring::Statement::Kind::Call;
    if(const auto variable=program.variableNamed(name))
        statement.variable=variable->authorId;
    if(!argument.isEmpty())
        statement.values={argument};
    return statement;
}
void remap(Authoring::Statement &statement,const QMap<Authoring::AuthorId,Authoring::AuthorId> &ids)
{
    statement.variable=ids.value(statement.variable,statement.variable);
    for(auto &parameter:statement.parameters)
        parameter=ids.value(parameter,parameter);
    for(auto list:{&statement.body,&statement.elseBody,&statement.init,&statement.step})
        for(auto &child:*list)
            remap(child,ids);
}
bool appendProcedures(GeneratedStudy &study,const QString &source)
{
    const auto imported=Authoring::importProgramText(source.toUtf8());
    if(!imported.valid||!imported.opaque.isEmpty()) {
        study.errors.append("generated sweep procedures could not be imported as typed Program blocks");
        for(const auto &diagnostic:imported.diagnostics)
            study.errors.append(diagnostic.message);
        for(const auto &opaque:imported.opaque) {
            const auto statement=imported.program.find(opaque.authorId);
            study.errors.append("untyped generated procedure block ("+opaque.coverageId+"): "+
                (statement?statement->text.trimmed():opaque.label));
        }
        return false;
    }
    auto program=imported.program;
    QSet<QString> modelNames,parameterNames;
    for(const auto &parameter:study.model.parameters) {
        modelNames.insert(parameter.name.toLower());
        parameterNames.insert(parameter.name.toLower());
    }
    for(const auto &quantity:study.model.quantities)
        modelNames.insert(quantity.name.toLower());
    for(const auto &method:study.model.methodInstances)
        modelNames.insert(method.name.toLower());
    for(const auto &attribute:study.model.attributes)
        modelNames.insert(attribute.name.toLower());
    if(modelNames.contains("fluid_obstacle_near")) {
        study.errors.append("generated obstacle attribute collides with model symbol: fluid_obstacle_near");
        return false;
    }
    QMap<Authoring::AuthorId,Authoring::AuthorId> ids;
    QSet<Authoring::AuthorId> replaced;
    for(const auto &variable:program.variables) {
        if(variable.role=="local"||variable.role=="parameter")
            continue;
        const auto folded=variable.name.toLower();
        const QSet<QString> generatedGlobals{"fluid_bond","fluid_relax_iterations","fluid_obstacle_crossings","fluid_obstacle_deepest"};
        const bool existingParameter=variable.role=="global"&&study.runtimeParameters.contains(variable.name)&&parameterNames.contains(folded)&&!generatedGlobals.contains(folded);
        const bool controlParameter=variable.role=="global"&&parameterNames.contains(folded)&&
            (folded=="gx"||folded=="gy"||folded=="gz"||
             (study.seam.enabled && QSet<QString>{"fluid_bond","fluid_ax","fluid_ay","fluid_az","fluid_fill","fluid_tank_volume"}.contains(folded))||
             std::any_of(study.bodyBondLoads.cbegin(),study.bodyBondLoads.cend(),[&](const auto &load){return load.parameter.toLower()==folded;}));
        if(modelNames.contains(folded)&&!existingParameter&&!controlParameter) {
            study.errors.append("generated sweep symbol collides with model symbol: "+variable.name);
            return false;
        }
        if(const auto old=study.program.variableNamed(variable.name)) {
            const bool stub=(variable.name=="fluid_obstacle_refine"||variable.name=="fluid_obstacle_check")&&old->role=="procedure";
            if(!stub) {
                study.errors.append("generated sweep symbol collides with Program symbol: "+variable.name);
                return false;
            }
            ids[variable.authorId]=old->authorId;
            replaced.insert(old->authorId);
        }
    }
    // Keep the existing callable identities used by every Task 7 hook.
    study.program.statements.removeIf([&](const auto &statement) {
        return replaced.contains(statement.variable)&&statement.kind==Authoring::Statement::Kind::Procedure;
    });
    for(auto &statement:program.statements)
        remap(statement,ids);
    for(auto variable:program.variables) {
        if(ids.contains(variable.authorId)) {
            const auto identity=ids.value(variable.authorId);
            for(auto &old:study.program.variables)if(old.authorId==identity) {
                variable.authorId=identity;
                old=variable;
                break;
            }
        } else
            study.program.variables.append(variable);
    }
    study.program.statements=program.statements+study.program.statements;
    return true;
}
void protectRefinements(GeneratedStudy &study,QVector<Authoring::Statement> &statements)
{
    QVector<Authoring::Statement> guarded;
    // Bare vertex[n] indexes the global vertex list, even in an edge selector.
    // Bind the selected edge explicitly before reading its two endpoints.
    const QString binding = "fluid_obstacle_edge";
    const auto safe="fluid_obstacle_cuts("+SweepDetail::crossingArguments(binding)+")==0";
    const QRegularExpression edgeSelector("^edge(?:\\s+where\\s+(.+))?$",QRegularExpression::DotMatchesEverythingOption);
    for(auto statement:statements) {
        if(statement.actionId=="mesh.refine")
            guarded.append(call(study.program,"fluid_obstacle_guard"));
        else if(statement.actionId.startsWith("mesh.refine")) {
            const auto selector=statement.arguments.value("selector").trimmed();
            const auto match=edgeSelector.match(selector);
            if(!match.hasMatch()) {
                study.errors.append("obstacle refinement requires a protected edge selector: "+selector);
                return;
            }
            statement.arguments["selector"]="edge "+binding+" where "+(match.captured(1).isEmpty()?QString():"("+match.captured(1)+") and ")+safe;
            // The advisory checker also tracks operation bindings globally.
            // Give the aggregate its own name so it cannot be mistaken for an
            // out-of-scope operation binding before the aggregate is parsed.
            const QString budgetBinding = "fluid_obstacle_budget_edge";
            QString budgetSelector = statement.arguments.value("selector");
            budgetSelector.replace(QRegularExpression("\\b" + binding + "\\b"), budgetBinding);
            guarded.append(call(study.program,"fluid_obstacle_budget_guard","sum("+budgetSelector+","+budgetBinding+".valence)"));
        }
        for(auto list:{&statement.body,&statement.elseBody,&statement.init,&statement.step})
            if(!list->isEmpty())
                protectRefinements(study,*list);
        guarded.append(statement);
    }
    statements=guarded;
}
}
bool appendGeneratedProcedures(GeneratedStudy &study,const QString &source)
{
    return appendProcedures(study,source);
}
void integrateSweepProcedures(GeneratedStudy &study,const FluidDesign &design)
{
    using namespace SweepDetail;
    const bool obstacles=!study.obstacles.isEmpty(),sweep=!design.sweep.body.isEmpty();
    if(!study.errors.isEmpty()||(!obstacles&&!sweep))
        return;
    if(!study.gravityConstants.isEmpty()) {
        study.errors.append("obstacle load ramps and sweeps require runtime fixed-face gravity correction; fixed disks and contact corners are unsupported");
        return;
    }
    if(study.bodyBondLoads.size()!=study.model.bodies.size()) {
        study.errors.append("generated load ramps require signed Bond metadata for every body");
        return;
    }
    Evaluator evaluator(design);
    auto evaluated=[&](const QString &expression) {
        QString why;
        const auto value=evaluator.value(expression,&why);
        if(!value||!std::isfinite(*value)) {
            study.errors.append("sweep/load expression: "+(why.isEmpty()?expression+" must be finite":why));
            return std::numeric_limits<double>::quiet_NaN();
        }
        return *value;
    };
    SweepSettings settings=design.sweep;
    double tolerance=evaluated(sweep?settings.tolerance:design.study.tolerance);
    const int maxIterations=sweep?settings.maxIterations:600;
    if(!(tolerance>0)||maxIterations<=0) {
        study.errors.append("load relaxation tolerance and iteration limit must be positive");
        return;
    }
    QString source;
    if(obstacles) {
        QStringList errors;
        const auto groups=obstacleCrossingGroups(study.obstacles,&errors);
        study.errors+=errors;
        if(groups.size()!=study.obstacles.size()||!study.errors.isEmpty())
            return;
        source=obstacleProcedureText(study,0);
        if(source.isEmpty()) {
            study.errors.append("obstacle procedures could not be generated");
            return;
        }
    }
    source+=loadProcedureText(study,tolerance,maxIterations);
    if(sweep) {
        for(auto expression:{&settings.from,&settings.to,&settings.step,&settings.tolerance,&settings.pushBond})
            *expression=number(evaluated(*expression));
        QString label;
        for(auto member=study.bodyFeatureMembers.cbegin();member!=study.bodyFeatureMembers.cend();++member)
            if(member.value().contains(settings.body)) {
                if(!label.isEmpty()) {
                    study.errors.append("sweep body feature resolves to multiple bodies");
                    return;
                }
                label=member.key();
            }
        if(label.isEmpty()) {
            study.errors.append("sweep body is not an active generated fluid body");
            return;
        }
        QVector<Vec3> pushes;
        for(const auto &push:settings.pushes)
            pushes.append({evaluated(push.x),evaluated(push.y),evaluated(push.z)});
        if(!study.errors.isEmpty())
            return;
        QVector<int> containers;
        for(int k=0;k<study.containers.size();++k)
            if(study.containerBodies.value(study.containerFeatures.value(k)).contains(label))
                containers.append(k);
        if(containers.size()!=1) {
            study.errors.append("sweep body requires one unambiguous closed container");
            return;
        }
        const auto moments=containmentMoments(study.containers[containers[0]]);
        if(!moments) {
            study.errors.append("sweep container has unavailable exact moments");
            return;
        }
        source+=sweepText(study,settings,moments->volume,label,pushes,&study.errors);
        if(!study.errors.isEmpty())
            return;
    }
    if(!appendProcedures(study,source))
        return;
    if(obstacles) {
        for(auto &parameter:study.model.parameters)
            for(const auto &load:study.bodyBondLoads)
                if(parameter.name==load.parameter)
                    parameter.value="0";
        for(auto &statement:study.program.statements) {
            const auto variable=study.program.variable(statement.variable);
            if(statement.kind!=Authoring::Statement::Kind::Command||!variable||variable->name!="fluid_solve")
                continue;
            protectRefinements(study,statement.body);
            int after=0;
            for(int k=0;k<statement.body.size();++k)if(statement.body[k].actionId.startsWith("mesh.refine")) {
                after=k+1;
                if(after<statement.body.size()) {
                    const auto hook=study.program.variable(statement.body[after].variable);
                    if(hook&&hook->name=="fluid_obstacle_refine")++after;
                }
            }
            statement.body.insert(after,call(study.program,"fluid_set_bond",number(study.requestedBaseBond)));
        }
    }
    QStringList parameters;
    for(const auto &parameter:study.model.parameters)
        parameters.append(parameter.name);
    for(const auto &diagnostic:study.program.validate(parameters))
        if(diagnostic.severity==Authoring::Diagnostic::Error)
            study.errors.append("generated sweep Program: "+diagnostic.message);
}
}
