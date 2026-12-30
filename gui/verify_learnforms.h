#pragma once
// D-297 Task 42: the part of the route learn-maker that makes one question of
// each type and a prediction, then plays them.
#include <QDir>
#include <QString>
#include <functional>

class Engine;
class Shell;

// Checks the Tab order and width of the selected step's form and saves pictures.
void lookAtForm(Shell &shell, const QDir &out, const std::function<bool(bool, const QString &)> &check, const QString &name, const QString &focus);
// Task 43: a blank and a repair, made and played (verify_learnexercise.cpp).
void verifyLearnExercise(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check);
// Task 44: a try and a challenge, made and played (verify_learngoals.cpp).
void verifyLearnGoals(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check);
// Task 45: typing on the step's card, and testing (verify_learntest.cpp).
void verifyLearnTest(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check);
// Task 47: Record, then Test (verify_learnrecord.cpp).
void verifyLearnRecord(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check);
// Task 48: share, delete, import and play (verify_learnshare.cpp).
void verifyLearnShare(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check);
void verifyLearnForms(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check);
// Task 49: a tutorial of each category from an empty start (verify_learnwhole.cpp).
void verifyLearnWhole(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check);
