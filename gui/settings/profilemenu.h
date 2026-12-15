#pragma once
// D-275 Task 26: the profile menu (footer settingsProfileButton and status bar
// profileChip), the diff dialog profileDiff, and export, import and manage.
// Profiles never carry Engine rows or secrets (settingsprofile.h).
#include "settings/settingsprofile.h"
#include "settings/settingspec.h"

class QDialog;
class QMenu;
class QWidget;

namespace Settings {

// Fills `menu` again at every aboutToShow: each profile (check on the active
// one), then Save current as…, Export…, Import…, Manage….
void attachProfileMenu(QMenu *menu,SettingsStore *store,QWidget *parent);
// Opens the window-modal diff dialog profileDiff (table profileDiffTable:
// Setting, Now, After) without blocking; Apply (profileDiffApply) applies
// every change as one history group with source profile:<name>.
QDialog *showProfileDiff(SettingsStore *store,const Profile &profile,QWidget *parent);
QString profileValueText(const Spec &spec,const QVariant &value);
void saveCurrentProfile(SettingsStore *store,QWidget *parent);
void exportProfileFile(SettingsStore *store,QWidget *parent);
void importProfileFile(SettingsStore *store,QWidget *parent);
void manageProfiles(SettingsStore *store,QWidget *parent);

} // namespace Settings
