#pragma once
// Guided tutorials, milestone 5 (tutorial-system-plan.md, "Authoring
// contract"): the JSON Schema for lesson and module files, generated from the
// loader's own catalog (targets, events, checkers) and field lists, so the
// shipped gui/tutorials/tutorial.schema.json cannot drift from what the loader
// accepts. The unit suite tutorialSchema compares the shipped file with this.
//
// The schema describes the shape; the loader still checks what a schema
// cannot (files exist, modules resolve, no cycles, blanks match markers).
#include <QByteArray>
#include <QJsonObject>
#include <QString>

namespace Tutorial {

QJsonObject schema();
// The shipped file's exact bytes: indented JSON with a trailing newline.
QByteArray schemaBytes();
// A plain-text listing of the catalog (targets, events, checkers), the
// same rows the author catalog view shows.
QString catalogText();

} // namespace Tutorial
