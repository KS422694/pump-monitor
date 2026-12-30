#include "poll_worker.h"
#include "../client/modbus_client.h"
#include <QTimer>
#include <cerrno>

PollWorker::PollWorker(QObject* parent) : QObject(parent) {}
PollWorker::~PollWorker() = default;

void PollWorker::start(const QString& host, int port, quint64 sessionId)
{
    if (sessionId_ != 0 || sessionId == 0)
        return;

    host_ = host;
    port_ = port;
    sessionId_ = sessionId;
    if (!timer_) {
        // 在工作线程创建，采集与重连共用一个单次定时器，避免重复排队。
        timer_ = new QTimer(this);
        timer_->setSingleShot(true);
        timer_->setTimerType(Qt::PreciseTimer);
        connect(timer_, &QTimer::timeout, this, &PollWorker::pollOnce);
    }
    pollOnce();
}

void PollWorker::scheduleRetry(const QString& reason)
{
    client_.reset();
    emit retrying(sessionId_, reason);
    timer_->start(2000);
}

void PollWorker::pollOnce()
{
    if (sessionId_ == 0)
        return;

    if (!client_) {
        client_ = std::make_unique<ModbusClient>();
        if (!client_->open(host_.toUtf8().constData(), port_)) {
            const int code = errno;
            scheduleRetry(QStringLiteral("连接失败 (%1)").arg(code));
            return;
        }
    }

    PumpReading reading;
    if (!client_->readSample(reading)) {
        const int code = errno;
        scheduleRetry(code == ETIMEDOUT ? QStringLiteral("读取超时")
                                        : QStringLiteral("读取失败 (%1)").arg(code));
        return;
    }

    PumpSample sample;
    sample.sessionId = sessionId_;
    sample.temperatureC = reading.temperatureC;
    sample.pressureBar = reading.pressureBar;
    sample.rpm = reading.rpm;
    sample.statusWord = reading.statusWord;
    sample.running = reading.running;
    sample.fault = reading.fault;
    sample.timestamp = QDateTime::currentDateTime();
    emit sampleReady(sample);
    timer_->start(1000);
}

void PollWorker::stop()
{
    if (timer_)
        timer_->stop();
    client_.reset();
    const auto previous = sessionId_;
    sessionId_ = 0;
    if (previous)
        emit stopped(previous);
}
