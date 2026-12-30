#pragma once
// D-297 Tasks 7 and 51: twenty questions as a user types them, with the
// tutorial that must come first.
#include <QList>
#include <QPair>
#include <QString>

inline const QList<QPair<QString, QString>> &learnQuestions()
{
    static const QList<QPair<QString, QString>> questions = {
        {"hessian", "hessian-step"},
        {"drop falls", "pendant"},
        {"leak", "cavity"},
        {"my volume drifts", "fix-vol"},
        {"contact angel", "fluid"},
        {"wetting", "fluid"},
        {"blow up", "fix-up"},
        {"why does the energy go up?", "fix-up"},
        {"is my surface stable", "stability"},
        {"eigenvalues", "eigenmodes"},
        {"how do I refine the mesh", "refine"},
        {"mesh has spikes", "fix-spike"},
        {"datafile won't load", "fix-load"},
        {"hessian step fails", "fix-hess"},
        {"liquid goes through the wall", "fix-wall"},
        {"save a picture", "export"},
        {"bond number", "loads"},
        {"soap film", "catenoid"},
        {"elliptic tube", "p5-elliptic-end-drop"},
        {"first run", "evolve-first-run"},
    };
    return questions;
}
