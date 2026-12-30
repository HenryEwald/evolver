#pragma once
// Learn (D-297 Task 10): plays lessons in the real window from their walk files.
#include <QDir>
#include <QJsonObject>
#include <QStringList>
class Engine;
class Shell;

// Plays each lesson from Start to Finish and writes checks.txt and a picture
// of every step to `out`. 0 when every check passed. A batch route is a small
// function that calls this with its lesson ids.
int walkLessons(Shell &, Engine &, const QString &out, const QStringList &ids);
// Chooses a registry action in its menu of the menu bar, by keyboard.
bool chooseInMenu(Shell &, const QString &actionId);
// Plays the tutorial the maker is testing, from its first step to Finish, with
// one entry of a walk file for each step. Writes `name`-walk.txt to `out`.
bool walkTest(Shell &, Engine &, const QDir &out, const QString &name, const QList<QJsonObject> &steps);

int verifyLearn(Shell &, Engine &, const QString &directory);   // --verify-learn (verify_learn.cpp)
int verifyLearnReview(Shell &, Engine &, const QString &directory);   // --verify-learn-review (verify_learn.cpp)
int verifyLearnOwn(Shell &, Engine &, const QString &directory);   // --verify-learn-own (verify_learnown.cpp)
int verifyLearnAgent(Shell &, Engine &, const QString &directory);   // --verify-learn-agent (verify_learnagent.cpp)
int verifyLearnMaker(Shell &, Engine &, const QString &directory);   // --verify-learn-maker (verify_learnmaker.cpp)
int verifyLearnWalkCurrent(Shell &, Engine &, const QString &directory);   // --verify-learn-walk-current
int verifyLearnWalkSplit(Shell &, Engine &, const QString &directory);   // --verify-learn-walk-split
int verifyLearnWalkFirst(Shell &, Engine &, const QString &directory);   // --verify-learn-walk-first
int verifyLearnWalkEvolve(Shell &, Engine &, const QString &directory);  // --verify-learn-walk-evolve
int verifyLearnWalkDesign(Shell &, Engine &, const QString &directory);  // --verify-learn-walk-design
int verifyLearnWalkStudy(Shell &, Engine &, const QString &directory);  // --verify-learn-walk-study
int verifyLearnWalkEditor(Shell &, Engine &, const QString &directory);  // --verify-learn-walk-editor
int verifyLearnWalkProblems(Shell &, Engine &, const QString &directory);  // --verify-learn-walk-problems
int verifyLearnWalkAgent(Shell &, Engine &, const QString &directory);  // --verify-learn-walk-agent
