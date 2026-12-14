#pragma once
// D-275: settings profiles (plan Task 6). A profile is a JSON file of
// Application and Window values; Engine rows and rows marked not exportable
// (the Gemini key, machine-local paths) never enter one.
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QVariant>

class SettingsStore;

namespace Settings {

struct Profile {
    QString name;
    QJsonObject values;     // key -> value, as read; checked by diff()
    bool defaults=false;    // "defaults": true (the built-in Default): every profile row at its default
};

struct ProfileChange {
    enum Status { Change, Unknown, Invalid };
    QString key;
    Status status=Change;
    QVariant before,after;  // Change: the store's value and the profile's validated value
    QString note;           // Unknown: "not recognised, skipped"; Invalid: "invalid, skipped"
};

QJsonObject exportProfile(const SettingsStore &store,const QString &name,bool modifiedOnly);
bool readProfile(const QByteArray &bytes,Profile *profile,QString *error);
// Rows the profile would change, then every entry it cannot apply, by key.
QList<ProfileChange> diff(const SettingsStore &store,const Profile &profile);

// Task 26: the built-in profiles in menu order (Default, Projector, Teaching,
// Large meshes), read from :/settings/profiles/.
QList<Profile> builtInProfiles();
// A built-in or user profile by name; false when none has that name.
bool findProfile(const SettingsStore &store,const QString &name,Profile *profile);
bool isBuiltIn(const QString &name);

} // namespace Settings
