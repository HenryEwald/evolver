#pragma once
// SE-FIT D2 (Screen 10): the Planar cavity form in Properties. It reads the
// file on a worker, checks and groups it (planarcavity.h) and previews walls,
// gas start and potential in the viewport. The document, its Undo stack and
// the reference cache change only on Create cavity, in one step.
#include <QString>
class QFormLayout;
class Shell;
namespace Cad {
bool runPlanarCavityAction(Shell &);                     // asks for the file
bool openPlanarCavity(Shell &, const QString &path);     // routes start here
void closePlanarCavity(Shell &);
bool planarCavityFormOpen(Shell &);
bool buildPlanarCavityForm(Shell &, QFormLayout *);      // false when no draft is open
void refreshPlanarCavityPreview(Shell &);
}
