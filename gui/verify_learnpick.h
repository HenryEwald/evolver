#pragma once
// D-297 Task 41: the part of the route learn-maker that picks on screen.
#include <QDir>
#include <QString>
#include <functional>

class Engine;
class Shell;

void verifyLearnPick(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check);
