// gui/fluid/tankfamilypanel.h
// SE-FIT D1 (Screen 09): the Tank family form in the Properties dock. A draft
// previews in the viewport; Apply commits one Design Undo step.
#pragma once
#include "fluiddesign.h"
class QFormLayout;
class Shell;
// Starts a draft: the selected tank (or the tank of the selected baffle or bubble), else a new one.
bool openTankFamily(Shell &);
bool tankFamilyFormOpen(Shell &);
// Fills the Properties form while a draft is open and the selection has not moved on.
bool buildTankFamilyForm(Shell &, QFormLayout *);
// Draws the draft again after the Shell drew the document.
void refreshTankFamilyPreview(Shell &);
