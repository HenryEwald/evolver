// gui/motion.h
#pragma once
// Motion and polish (D-252, planning/gui/motion-preview/motion-plan.md): the
// one vocabulary every interface animation uses. Six durations, two curves,
// one travel distance and one exit factor. Call sites never write a literal
// millisecond count; they ask duration(token) so the user's mode applies.
//
// The engine stays the only numerical authority (D-003): nothing here
// interpolates published numbers or geometry. Animations are presentation
// only, never delay Shell::dispatch, and are retargeted from their current
// value, one per (object, channel).
//
// This file is pure logic over QtCore and is also built into evolver-gui-unit.
#include <QEasingCurve>
#include <QString>
#include <QVariant>
#include <functional>

class QObject;
class QVariantAnimation;

namespace Motion {

enum class Mode { Full, Reduced, Off };
// Entrance is a model arriving in Evolve (D-313), played on a FrameClock.
enum Token { Fast, Standard, Emphasis, Camera, Flash, Entrance };

// Tokens in milliseconds at scale 1 in Full mode.
int base(Token token);
// The only travel distance, in logical pixels (0 outside Full).
constexpr int SlideDistance = 8;
// Leaving runs faster than arriving.
constexpr double ExitFactor = 0.7;

Mode mode();
void setMode(Mode mode);
// Locks the mode for verification routes: setMode still works, but a saved
// preference read later (applyPreference) is ignored.
void lockForVerification();
bool verificationLocked();

// The platform's own setting: on Windows, "Show animations in Windows"
// (SPI_GETCLIENTAREAANIMATION) off selects Reduced; elsewhere Full.
Mode platformDefault();
Mode fromClientAreaAnimation(bool enabled);

// The saved preference ("system", "full", "reduced", "off").
QString settingName(Mode mode);
// "system" or anything unknown resolves to the platform default.
Mode resolve(const QString &setting, Mode platform);
QString modeLabel(Mode mode);
// Reads the preference from QSettings and applies it unless locked.
void applyPreference();
QString savedPreference();
void savePreference(const QString &setting);

// EVOLVER_MOTION_SCALE multiplies every duration (developer slow motion).
double scale();
void setScale(double factor);
double parseScale(const QByteArray &value);

// The duration a call site uses. Off: 0. Reduced: movement is 0 and every
// fade is at most Fast. Full: the token. Then the scale factor.
int durationFor(Mode mode, Token token, bool movement, double factor);
int duration(Token token, bool movement = false);
int exitDuration(Token token, bool movement = false);
int slide();
// Reduced keeps fades but stops loops (busy sweep, pulses).
bool loops();

double easeOutCubic(double t);
double easeInOutCubic(double t);
QEasingCurve out();
QEasingCurve inOut();

using Apply = std::function<void(const QVariant &)>;
// One live animation per (target, channel). A new call on a running channel
// starts from that animation's current value (from is then ignored), so a
// second click mid-transition continues smoothly to the new target. With a
// zero duration, apply(to) and done() run before this returns and the result
// is nullptr: Off reaches the final value in the same event-loop turn.
QVariantAnimation *animate(QObject *target, const char *channel, const QVariant &from,
                           const QVariant &to, int milliseconds, const QEasingCurve &curve,
                           Apply apply, std::function<void()> done = {});
QVariantAnimation *running(QObject *target, const char *channel);
// Jumps a running channel to its end value (apply and done run).
void finish(QObject *target, const char *channel);
// Live animations, for verification and tests.
int liveCount();

} // namespace Motion
