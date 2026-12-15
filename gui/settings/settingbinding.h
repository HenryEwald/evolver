#pragma once
// D-275: binds a page control to one registry key (plan Task 8). The control
// shows the store's value, writes with source "page" when the user changes
// it, and follows every later change. The binding ends when the control or
// the store is destroyed. The control gets the dynamic property settingKey.
#include <QString>

class QObject;
class SettingsStore;

namespace Settings {

// Supported: QCheckBox, QComboBox (item data, else the index into the row's
// choices), QSpinBox, QDoubleSpinBox, checkable QAction, QActionGroup (each
// action's data() is a choice value) and QLineEdit (Text and Path rows).
// Returns false, binding nothing, for an unknown key, an unsupported control
// or a Secret row.
bool bind(QObject *control,const QString &key,SettingsStore &store);

} // namespace Settings
