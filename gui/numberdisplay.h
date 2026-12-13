#pragma once
// Critique F2 (2026-12-11): one display precision for published engine
// numbers. The engine stays the numerical authority: these strings are for
// reading only, and every caller keeps the exact published decimal in its
// tooltip, copy action or exactText property.
#include <QString>
namespace NumberDisplay {
constexpr int DefaultDigits = 10;
// Significant digits shown; 0 shows the published decimal unchanged.
int significantDigits();
void setSignificantDigits(int digits);
// D-275: the session value SettingsStore applies. It wins over QSettings, so
// verification runs never read or write the user's store. -1 clears it.
void setSessionDigits(int digits);
// A published decimal at the display precision. Non-numeric text, and
// numbers that already fit, come back unchanged.
QString format(const QString &published, int digits);
QString format(const QString &published);
}
