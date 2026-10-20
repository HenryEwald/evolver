#pragma once
#include "mcpserver.h"
#include "jsonrpc.h"
#include <QMutex>
#include <QThread>
#include <atomic>
namespace Mcp {
class StdioTransport:public QObject,public Transport {
public:
    explicit StdioTransport(QObject *parent=nullptr);
    ~StdioTransport() override;
    void start(std::function<void(const QByteArray &)> receive);
    void send(const QByteArray &line) override;
private:
    QMutex mutex; QThread *reader=nullptr; std::atomic<bool> stopping{false};
    LineReader lines;
    std::function<void(const QByteArray &)> receive;
    void consume(const QByteArray &bytes);
};
}
