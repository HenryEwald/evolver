// gui/appearancedialog.h
#pragma once
// D-252: Preferences > Appearance. "Interface motion: System default, Full,
// Reduced, Off" with a live preview swatch. The choice is saved under
// appearance/motion and applied at once; verification routes apply it to
// the running window only.
class QWidget;
class SettingsStore;
// D-275 Task 9: with a store, the dialog shows its value and writes
// appearance/motion through it (source page) on OK; Cancel changes nothing.
bool editAppearance(QWidget *parent, SettingsStore *store = nullptr);
