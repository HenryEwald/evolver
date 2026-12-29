#pragma once
// D-297 Task 50: Learn for agents. evolver://learn/index lists the tutorials,
// evolver://learn/{id} has one lesson and evolver://learn/control/{id} the quick
// guide of one control. The bundled ones need no desktop app.
#include <QByteArray>
#include <QJsonObject>
#include <QList>

namespace Learn { struct Entry; }

namespace Mcp {
class AssistHost;
class ResourceRegistry;

constexpr int LearnIndexLimit = 10000;   // bytes, headings and the user's tutorials included

// `assist` is null without a desktop window; it must outlive the registry.
void registerLearnResources(ResourceRegistry &, const AssistHost *assist);

// The index text. Tutorials of the user that do not fit are counted, not listed.
QByteArray learnIndexText(const QList<Learn::Entry> &bundled, const QList<Learn::Entry> &own);
// The lesson without what would answer it: quiz answers, accepted blanks,
// solutions, and the hints and explanations of the steps that ask something.
QJsonObject withoutAnswers(QJsonObject lesson);
}
