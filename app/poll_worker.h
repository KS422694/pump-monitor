#pragma once

#include <QObject>
#include <QString>
#include <memory>

#include "pump_sample.h"

// 前向声明，具体头文件在 .cpp 中引入
class QTimer;
class ModbusClient;

// 泵站后台轮询工作对象
class PollWorker : public QObject
{
    Q_OBJECT

public:
    // 构造函数
    explicit PollWorker(QObject* parent = nullptr);

    // 析构函数
    ~PollWorker() override;

public slots:

    // 启动采集：接收设备地址、端口和会话编号
    void start(const QString& host, int port, quint64 sessionId);

    // 停止采集并释放连接
    void stop();

signals:

    // 成功采集到一组数据后，发送给主线程
    void sampleReady(PumpSample sample);

    // 将通信状态和提示信息发送给主线程
    void stateChanged(quint64 sessionId, QString message);

private slots:

    // 定时器每次超时时，执行一次采集
    void pollOnce();

private:

    // 定时器，在工作线程中创建
    QTimer* timer_ = nullptr;

    // Modbus 客户端，由智能指针管理
    std::unique_ptr<ModbusClient> client_;

    // 当前采集任务所属的会话编号
    quint64 sessionId_ = 0;
};