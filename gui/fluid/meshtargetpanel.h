#pragma once
#include <QJsonObject>
class QFormLayout;
class QString;
class Shell;
// SE-FIT C1, Screen 08: the Mesh panel's target rows. The check relaxes the
// loaded model through Shell::dispatch, so History shows the command, and
// measures the same final state. It never refines.
// SE-FIT C5 adds the distribution of that state, before and after, on fixed bins.
void buildMeshTargetForm(Shell &, QFormLayout *);
// A command ended. `neutral`: it is known not to change the model.
void meshTargetFinished(Shell &, const QString &outcome, bool neutral = false);
void meshTargetStateChanged(Shell &);                       // a published boundary
QJsonObject meshTargetRecord(Shell &);                      // the shown check, for the verify route
