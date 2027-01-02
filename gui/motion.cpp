// gui/motion.cpp
// The motion vocabulary (motion.h, D-252).
#include "motion.h"
#include "appsettings.h"
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSettings>
#include <QVariantAnimation>
#include <cmath>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
Motion::Mode currentMode = Motion::Mode::Full;
bool locked = false;
double factor = -1;   // read from the environment on first use

struct Key {
    QObject *target;
    QByteArray channel;
    bool operator==(const Key &o) const { return target == o.target && channel == o.channel; }
};
size_t qHash(const Key &k, size_t seed = 0) { return qHashMulti(seed, k.target, k.channel); }
QHash<Key, QPointer<QVariantAnimation>> &live()
{
    static QHash<Key, QPointer<QVariantAnimation>> map;
    return map;
}
QSettings settings() { return appSettings(); }
} // namespace

int Motion::base(Token token)
{
    switch (token) {
    case Fast: return 120;
    case Standard: return 200;
    case Emphasis: return 280;
    case Camera: return 250;
    case Flash: return 700;
    case Entrance: return 1000;
    }
    return 200;
}

Motion::Mode Motion::mode() { return currentMode; }
void Motion::setMode(Mode m) { currentMode = m; }
void Motion::lockForVerification() { locked = true; currentMode = Mode::Off; }
bool Motion::verificationLocked() { return locked; }

Motion::Mode Motion::fromClientAreaAnimation(bool enabled) { return enabled ? Mode::Full : Mode::Reduced; }

Motion::Mode Motion::platformDefault()
{
#ifdef Q_OS_WIN
    BOOL enabled = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0))
        return fromClientAreaAnimation(enabled != FALSE);
#endif
    return Mode::Full;
}

QString Motion::settingName(Mode m)
{
    switch (m) {
    case Mode::Full: return "full";
    case Mode::Reduced: return "reduced";
    case Mode::Off: return "off";
    }
    return "system";
}

QString Motion::modeLabel(Mode m)
{
    switch (m) {
    case Mode::Full: return "Full";
    case Mode::Reduced: return "Reduced";
    case Mode::Off: return "Off";
    }
    return QString();
}

Motion::Mode Motion::resolve(const QString &setting, Mode platform)
{
    const QString s = setting.trimmed().toLower();
    if (s == "full") return Mode::Full;
    if (s == "reduced") return Mode::Reduced;
    if (s == "off") return Mode::Off;
    return platform;
}

QString Motion::savedPreference() { return settings().value("appearance/motion", "system").toString(); }
void Motion::savePreference(const QString &setting) { if (!locked) settings().setValue("appearance/motion", setting); }

void Motion::applyPreference()
{
    if (locked) return;
    currentMode = resolve(savedPreference(), platformDefault());
}

double Motion::parseScale(const QByteArray &value)
{
    bool ok = false;
    const double v = value.trimmed().toDouble(&ok);
    return ok && std::isfinite(v) && v >= 0 && v <= 20 ? v : 1.0;
}

double Motion::scale()
{
    if (factor < 0) factor = qEnvironmentVariableIsSet("EVOLVER_MOTION_SCALE")
        ? parseScale(qgetenv("EVOLVER_MOTION_SCALE")) : 1.0;
    return factor;
}
void Motion::setScale(double f) { factor = f < 0 ? 1.0 : f; }

int Motion::durationFor(Mode m, Token token, bool movement, double f)
{
    if (m == Mode::Off) return 0;
    int ms = base(token);
    if (m == Mode::Reduced) {
        if (movement) return 0;
        ms = qMin(ms, base(Fast));
    }
    return int(std::lround(ms * f));
}

int Motion::duration(Token token, bool movement) { return durationFor(currentMode, token, movement, scale()); }
int Motion::exitDuration(Token token, bool movement) { return int(std::lround(duration(token, movement) * ExitFactor)); }
int Motion::slide() { return currentMode == Mode::Full ? SlideDistance : 0; }
bool Motion::loops() { return currentMode == Mode::Full; }

double Motion::easeOutCubic(double t)
{
    t = qBound(0.0, t, 1.0);
    const double u = 1 - t;
    return 1 - u * u * u;
}

double Motion::easeInOutCubic(double t)
{
    t = qBound(0.0, t, 1.0);
    return t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2;
}

QEasingCurve Motion::out() { return QEasingCurve(QEasingCurve::OutCubic); }
QEasingCurve Motion::inOut() { return QEasingCurve(QEasingCurve::InOutCubic); }

QVariantAnimation *Motion::running(QObject *target, const char *channel)
{
    auto it = live().find(Key{target, QByteArray(channel)});
    if (it == live().end()) return nullptr;
    if (!it.value() || it.value()->state() != QAbstractAnimation::Running) return nullptr;
    return it.value();
}

namespace {
// A transition is anchored to the wall clock from the moment it is asked
// for. Qt starts an animation's clock at its first timer tick, so a frame
// blocked by the change itself (a new page's first paint) would push the
// whole transition back; this one catches up and ends on time instead.
class AnchoredAnimation : public QVariantAnimation {
public:
    using QVariantAnimation::QVariantAnimation;
    QElapsedTimer clock;
protected:
    void updateCurrentTime(int time) override
    {
        const int wall = int(qMin<qint64>(clock.elapsed(), duration()));
        if (!catching && clock.isValid() && wall > time) {
            catching = true;
            setCurrentTime(wall);
            catching = false;
            return;
        }
        QVariantAnimation::updateCurrentTime(time);
    }
private:
    bool catching = false;
};
} // namespace

QVariantAnimation *Motion::animate(QObject *target, const char *channel, const QVariant &from,
                                   const QVariant &to, int ms, const QEasingCurve &curve,
                                   Apply apply, std::function<void()> done)
{
    const Key key{target, QByteArray(channel)};
    QVariant start = from;
    if (auto previous = live().value(key)) {
        // Retarget: continue from wherever the running one is now.
        if (previous->state() == QAbstractAnimation::Running) start = previous->currentValue();
        previous->disconnect();
        previous->stop();
        previous->deleteLater();
    }
    live().remove(key);
    if (ms <= 0 || !target) {
        if (apply) apply(to);
        if (done) done();
        return nullptr;
    }
    auto animation = new AnchoredAnimation(target);
    animation->clock.start();
    animation->setStartValue(start);
    animation->setEndValue(to);
    animation->setDuration(ms);
    animation->setEasingCurve(curve);
    if (apply) QObject::connect(animation, &QVariantAnimation::valueChanged, animation, apply);
    QObject::connect(animation, &QAbstractAnimation::finished, animation, [key, animation, done] {
        if (live().value(key) == animation) live().remove(key);
        if (done) done();
        animation->deleteLater();
    });
    QObject::connect(target, &QObject::destroyed, animation, [key] { live().remove(key); });
    live().insert(key, animation);
    if (apply) apply(start);
    animation->start();
    return animation;
}

void Motion::finish(QObject *target, const char *channel)
{
    if (auto a = running(target, channel)) a->setCurrentTime(a->duration());
}

int Motion::liveCount()
{
    int n = 0;
    for (const auto &a : live()) n += a && a->state() == QAbstractAnimation::Running;
    return n;
}
