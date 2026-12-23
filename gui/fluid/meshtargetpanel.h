#pragma once
#include <QJsonObject>
class QFormLayout;
class QString;
class Shell;
// SE-FIT C1, Screen 08: the Mesh panel's target rows. The check relaxes the
// loaded model through Shell::dispatch, so History shows the command, and
// measures the same final state. It never refines.
void buildMeshTargetForm(Shell &, QFormLayout *);
void meshTargetFinished(Shell &, const QString &outcome);   // a command ended
void meshTargetStateChanged(Shell &);                       // a published boundary
QJsonObject meshTargetRecord(Shell &);                      // the shown check, for the verify route
