#pragma once
// Learn (D-297 Task 10): plays lessons in the real window from their walk files.
#include <QStringList>
class Engine;
class Shell;

// Plays each lesson from Start to Finish and writes checks.txt and a picture
// of every step to `out`. 0 when every check passed. A batch route is a small
// function that calls this with its lesson ids.
int walkLessons(Shell &, Engine &, const QString &out, const QStringList &ids);

int verifyLearn(Shell &, Engine &, const QString &directory);   // --verify-learn (verify_learn.cpp)
int verifyLearnReview(Shell &, Engine &, const QString &directory);   // --verify-learn-review (verify_learn.cpp)
int verifyLearnOwn(Shell &, Engine &, const QString &directory);   // --verify-learn-own (verify_learnown.cpp)
int verifyLearnMaker(Shell &, Engine &, const QString &directory);   // --verify-learn-maker (verify_learnmaker.cpp)
int verifyLearnWalkCurrent(Shell &, Engine &, const QString &directory);   // --verify-learn-walk-current
int verifyLearnWalkSplit(Shell &, Engine &, const QString &directory);   // --verify-learn-walk-split
int verifyLearnWalkFirst(Shell &, Engine &, const QString &directory);   // --verify-learn-walk-first
