// gui/appearancedialog.h
#pragma once
// D-252: Preferences > Appearance. "Interface motion: System default, Full,
// Reduced, Off" with a live preview swatch. The choice is saved under
// appearance/motion and applied at once; verification routes apply it to
// the running window only.
class QWidget;
bool editAppearance(QWidget *parent);
