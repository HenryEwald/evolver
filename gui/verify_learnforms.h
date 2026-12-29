#pragma once
// D-297 Task 42: the part of the route learn-maker that makes one question of
// each type and a prediction, then plays them.
#include <QDir>
#include <QString>
#include <functional>

class Engine;
class Shell;

void verifyLearnForms(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check);
