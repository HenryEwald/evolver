#pragma once
#include <QObject>
#include <QString>
#include <memory>

class McpCrashGuard : public QObject {
public:
    McpCrashGuard(const QString &profile,QObject *parent);
    ~McpCrashGuard() override;
    void observe(const QString &tool,const QJsonObject &arguments,const QString &outcome);
    static void verifyCrash();
    // --verify-hang-capture: blocks the calling (GUI) thread past the
    // watchdog's 10 s limit, then returns.
    static void verifyHang();

private:
    struct State;
    std::unique_ptr<State> state;
};
