#include "newtonsolve.h"
namespace Fluid {
namespace {
using Authoring::Statement;
const char *const Flag = "fluid_relax_converged";
const char *const Energy = "fluid_solve_energy";
const char *const Failed = "solve_status == 5 and breakflag == 0";
Statement make(Statement::Kind kind)
{
    Statement s;
    s.authorId = Authoring::newAuthorId();
    s.kind = kind;
    return s;
}
Statement action(const QString &id, const QMap<QString, QString> &arguments)
{
    auto s = make(Statement::Kind::Action);
    s.actionId = id;
    s.arguments = arguments;
    return s;
}
Statement go(int count) { return action("evolve.go", {{"count", QString::number(count)}}); }
Statement solve()
{
    auto s = make(Statement::Kind::Runtime);
    s.verb = "solve";
    return s;
}
Statement when(const QString &condition, const QVector<Statement> &body)
{
    auto s = make(Statement::Kind::If);
    s.condition = condition;
    s.body = body;
    return s;
}
Statement assign(const Authoring::ProgramDocument &program, const char *name, const QString &expression)
{
    auto s = make(Statement::Kind::Assignment);
    s.variable = program.variableNamed(name)->authorId;
    s.expression = expression;
    return s;
}
}
QVector<Statement> newtonStage(int iterations)
{
    return {solve(), when(Failed, {go(iterations)})};
}
QVector<Statement> newtonFinish(const Authoring::ProgramDocument &program, const StudySettings &study, const QString &tolerance, bool plain)
{
    QVector<Statement> slide{go(40)};
    if (!plain) {
        slide.prepend(action("evolve.conjugate_gradient", {{"state", "on"}}));
        slide.append(action("evolve.conjugate_gradient", {{"state", "off"}}));
    }
    auto loop = action("evolve.converge", {{"tolerance", tolerance}, {"limit", QString::number(study.convergenceIterations)}});
    loop.spelling = "letter";
    // Order matters: a later solve_status test must not see the fallback's result.
    return {solve(), when("breakflag == 0", slide), solve(),
        when("solve_status <= 1 and breakflag == 0", {assign(program, Flag, "1")}),
        when(Failed, {go(40), loop, assign(program, Energy, "total_energy"), go(1),
            when("abs(" + QString(Energy) + " - total_energy) <= (" + tolerance + ") and breakflag == 0", {assign(program, Flag, "1")})})};
}
void newtonVariables(Authoring::ProgramDocument &program)
{
    for (const auto *name : {Flag, Energy}) {
        Authoring::ProgramVariable variable;
        variable.authorId = Authoring::newAuthorId();
        variable.name = name;
        program.variables.append(variable);
        program.statements.append(assign(program, name, "0"));
    }
}
Statement newtonReset(const Authoring::ProgramDocument &program)
{
    return assign(program, Flag, "0");
}
void newtonPlainSlide(QVector<Statement> &statements)
{
    for (auto &statement : statements) {
        statement.body.removeIf([](const Statement &s) { return s.actionId == "evolve.conjugate_gradient"; });
        newtonPlainSlide(statement.body);
    }
}
QString solverConflict(const StudySettings &study)
{
    if (study.solver != "gradient" && study.solver != "newton")
        return "study solver must be gradient or newton";
    if (study.solver == "newton" && (study.conjugateGradient || study.hessianInterleave || study.fixedScaleWindow))
        return "study solver newton cannot be combined with conjugate_gradient, hessian_interleave or fixed_scale_window; set solver to gradient first";
    return {};
}
QString solverReservedParameter(const FluidDesign &design)
{
    for (const auto &parameter : design.parameters)
        for (const auto *name : {Flag, Energy})
            if (parameter.name.compare(name, Qt::CaseInsensitive) == 0)
                return "study solver newton reserves the parameter name " + QString(name);
    return {};
}
}
