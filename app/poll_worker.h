#pragma once

#include <QObject>
#include <QString>
#include <memory>
#include "pump_sample.h"

class QTimer;
class ModbusClient;

class PollWorker : public QObject {
    Q_OBJECT
public:
    explicit PollWorker(QObject* parent = nullptr);
    ~PollWorker() override;

public slots:
    void start(const QString& host, int port, quint64 sessionId);
    void stop();

signals:
    void sampleReady(PumpSample sample);
    void retrying(quint64 sessionId, QString reason);
    void stopped(quint64 sessionId);

private:
    void pollOnce();
    void scheduleRetry(const QString& reason);

    QTimer* timer_ = nullptr;
    std::unique_ptr<ModbusClient> client_;
    QString host_;
    int port_ = 0;
    quint64 sessionId_ = 0; // 0 表示已停止，包括不再重试。
};
