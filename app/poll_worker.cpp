#include <QDateTime>  // 获取当前采集时间
#include <QByteArray> // 用于保存地址转换后的字节数据
#include <cerrno>     // 用于获取错误码 errno
#include "poll_worker.h"
#include "../client/modbus_client.h"

#include <QTimer>
#include <QThread>
#include <QDebug>

// 构造函数
PollWorker::PollWorker(QObject *parent)
    : QObject(parent)
{
    // 暂时不创建定时器和 Modbus 客户端
    // 等进入工作线程后，在 start() 中创建
}

// 析构函数，使用编译器生成的默认实现
PollWorker::~PollWorker() = default;

void PollWorker::start(const QString &host, int port, quint64 sessionId)
{
    // 1. 防止重复启动采集
    if (timer_ && timer_->isActive())
    {
        return;
    }

    // 2. 保存本次连接的会话编号
    sessionId_ = sessionId;

    // 打印当前执行该函数的线程 ID，方便后续验证
    qInfo() << "Worker thread ID:" << QThread::currentThreadId();

    // 3. 在工作线程中创建 Modbus 客户端
    client_ = std::make_unique<ModbusClient>();

    // 4. 将 QString 类型的地址转换为 UTF-8 字节数组
    const QByteArray address = host.toUtf8();

    // 5. 尝试连接 Modbus 服务器
    if (!client_->open(address.constData(), port))
    {

        // 保存连接失败时的错误码
        const int errorCode = errno;

        // 释放 ModbusClient 对象
        client_.reset();

        // 通知主线程连接失败
        emit stateChanged(
            sessionId_,
            QStringLiteral("连接失败，错误码：%1").arg(errorCode));

        return;
    }

    // 6. 首次连接成功时创建定时器
    if (!timer_)
    {

        // 将当前 PollWorker 对象作为定时器的父对象
        timer_ = new QTimer(this);

        // 定时器超时时，执行一次数据采集
        QObject::connect(timer_, &QTimer::timeout,
                         this, &PollWorker::pollOnce);
    }

    // 7. 启动定时器，每隔 1000 毫秒触发一次
    timer_->start(1000);

    // 8. 通知主线程连接成功
    emit stateChanged(sessionId_, QStringLiteral("连接成功"));
}

// 执行一次泵站数据采集
void PollWorker::pollOnce()
{
    // 1. 检查客户端是否存在，防止使用空指针
    if (!client_) {
        return;
    }

    // 2. 创建一个对象，用于接收客户端读取的数据
    PumpReading reading;

    // 3. 从设备读取一次完整的寄存器数据
    if (!client_->readSample(reading)) {

        // 保存读取失败时的错误码
        const int errorCode = errno;

        // 停止定时采集
        timer_->stop();

        // 释放客户端及其管理的 Modbus 连接
        client_.reset();

        // 区分读取超时和其他读取错误
        if (errorCode == ETIMEDOUT) {
            emit stateChanged(sessionId_, QStringLiteral("读取超时"));
        } else {
            emit stateChanged(
                sessionId_,
                QStringLiteral("读取失败，错误码：%1").arg(errorCode)
            );
        }

        // 读取失败，不向主线程发送采集样本
        return;
    }

    // 4. 创建用于跨线程传递的采集样本
    PumpSample sample;

    // 5. 填写当前连接的会话编号
    sample.sessionId = sessionId_;

    // 6. 将客户端读取到的数据复制到采集样本中
    sample.temperatureC = reading.temperatureC;
    sample.pressureBar = reading.pressureBar;
    sample.rpm = reading.rpm;
    sample.statusWord = reading.statusWord;
    sample.running = reading.running;
    sample.fault = reading.fault;

    // 7. 记录本次成功采集的时间
    sample.timestamp = QDateTime::currentDateTime();

    // 8. 发出信号，将完整采集样本传递给主线程
    emit sampleReady(sample);
}

// 停止后台轮询，释放通信资源
void PollWorker::stop()
{
    // 1. 如果定时器已经创建，则停止定时器
    if (timer_) {
        timer_->stop();
    }

    // 2. 如果客户端已经不存在，则直接返回
    // 避免重复发送断开状态
    if (!client_) {
        return;
    }

    // 3. 释放 ModbusClient 对象
    // 自动关闭 TCP 连接并释放 Modbus 上下文
    client_.reset();

    // 4. 通知主线程，当前连接已经断开
    emit stateChanged(sessionId_, QStringLiteral("未连接"));
}