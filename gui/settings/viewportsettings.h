#pragma once
// D-275 Task 10: the viewport's presentation fields as registry keys. Window
// rows (viewport/style ... viewport/shrink) mirror the open window's
// ViewPresentation; viewport/mousePreset and viewport/animateViews are
// Application rows that mirror its preset and animate fields. When
// viewport/remember is on, each Window row also keeps a default key
// (viewport/defaultStyle, defaultLighting, defaultFlags, defaultShrink) that a
// new window starts from.
#include "presentation.h"
#include <QStringList>
#include <QVariant>

class SettingsStore;

namespace Settings {

// The Window rows that mirror a ViewPresentation field, in panel order.
QStringList presentationKeys();
// presentationKeys() plus viewport/mousePreset and viewport/animateViews.
QStringList mirroredKeys();

// The field's value as its row stores it; invalid for any other key.
QVariant presentationValue(const ViewPresentation &p,const QString &key);
// Writes value into the field; true when the field changed.
bool applyPresentationValue(ViewPresentation &p,const QString &key,const QVariant &value);

// The default key that remembers a Window row; empty for other keys.
QString rememberKey(const QString &windowKey);
// The remembered value of a Window row (defaultFlags is a comma list of the
// row names that are on, for example "gradientBackground,grid").
QVariant rememberedValue(const SettingsStore &store,const QString &windowKey);
// Writes the Window row's value into its default key without history.
void remember(SettingsStore &store,const QString &windowKey,const QVariant &value);

// Every mirrored key's value applied to base.
ViewPresentation fromStore(const SettingsStore &store,ViewPresentation base);
// Brings every mirrored key to the presentation's value without history
// (project load, camera mode swap and other whole-presentation changes).
void syncFromPresentation(SettingsStore &store,const ViewPresentation &p);
// A new window: when viewport/remember is on, each Window row takes its
// remembered value (no history).
void loadRemembered(SettingsStore &store);

} // namespace Settings
