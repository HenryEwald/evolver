#pragma once
// Latency audit section 2: call counts and inclusive elapsed time for the
// workflow and panel refresh functions. Verification routes read and reset
// them; a probe only counts, it never changes what the function does.
#include <QElapsedTimer>
#include <QHash>
#include <QString>
#include <QStringList>

namespace RefreshProbe {
struct Count { qint64 calls=0, ns=0; };
inline QHash<QString,Count> &counts() { static QHash<QString,Count> table; return table; }
// The probes currently open, outermost first, so a route can say which
// refresh caused an event it observed.
inline QStringList &stack() { static QStringList open; return open; }
inline void reset() { counts().clear(); }
// Adds n to a named tally (for example lines lexed) without timing anything.
inline void add(const char *name,qint64 n=1) { counts()[QString::fromLatin1(name)].calls+=n; }
inline void add(const QString &name,qint64 n=1) { counts()[name].calls+=n; }
class Scope {
public:
    explicit Scope(const char *name) : name(QString::fromLatin1(name)) { stack().append(this->name); timer.start(); }
    ~Scope() { auto &c=counts()[name]; ++c.calls; c.ns+=timer.nsecsElapsed(); stack().removeLast(); }
    Scope(const Scope &)=delete;
    Scope &operator=(const Scope &)=delete;
private:
    QString name;
    QElapsedTimer timer;
};
}

#define REFRESH_PROBE_JOIN2(a,b) a##b
#define REFRESH_PROBE_JOIN(a,b) REFRESH_PROBE_JOIN2(a,b)
#define REFRESH_PROBE(label) RefreshProbe::Scope REFRESH_PROBE_JOIN(refreshProbeScope_,__LINE__)(label)
