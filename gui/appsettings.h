#pragma once
// The application's settings store. Test mode and verification routes switch
// QSettings::defaultFormat to an INI store inside their profile (main.cpp);
// QSettings("SurfaceEvolver","evolver-gui") always uses the native format and
// wrote recent models, console history and the theme to the user's registry.
#include <QSettings>

inline QSettings appSettings()
{
    return QSettings(QSettings::defaultFormat(), QSettings::UserScope, "SurfaceEvolver", "evolver-gui");
}
