#pragma once
// D-297 Task 67: names, focus marks and Tab order in Learn, on the tutorial
// card and in the maker. Run the routes with QT_SCALE_FACTOR for other scales.
#include <QDir>
#include <QString>
#include <functional>

class Engine;
class Shell;

// The part of the route learn (EVOLVER_LEARN_ONLY=access runs it alone).
void verifyLearnAccess(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check);
// The part of the route learn-maker (EVOLVER_MAKER_ONLY=access).
void verifyMakerAccess(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check);
