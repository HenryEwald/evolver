#pragma once
#include "fluiddesign.h"
#include "../authoring/programdocument.h"
namespace Fluid {
// D-284: the parts of a generated fluid_solve that use the engine's solve
// command (study.solver "newton").
// One relaxation stage: solve, or the gradient stage where solve reports status 5.
QVector<Authoring::Statement> newtonStage(int iterations);
// The final relaxation. It solves, slides the vertices along the surface with
// 40 gradient steps (conjugate unless `plain`), and solves again. The flag
// fluid_relax_converged records solve_status 0 or 1; after status 5 the
// gradient convergence loop runs and its own test sets the flag.
QVector<Authoring::Statement> newtonFinish(const Authoring::ProgramDocument &, const StudySettings &, const QString &tolerance, bool plain);
// Declares the flag and its helper; call it before the statements above are made.
void newtonVariables(Authoring::ProgramDocument &);
// Clears the flag, for the start of fluid_solve.
Authoring::Statement newtonReset(const Authoring::ProgramDocument &);
// D-165: removes the conjugate-gradient toggles inside the final relaxation.
void newtonPlainSlide(QVector<Authoring::Statement> &);
// Why the solver choice is refused; empty if it is valid.
QString solverConflict(const StudySettings &);
QString solverReservedParameter(const FluidDesign &);
}
