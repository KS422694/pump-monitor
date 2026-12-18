#include "main_window.h"
#include "poll_worker.h"
#include <QMetaObject>
#include <QApplication>
#include <QDebug>
#include <QThread>
#include <QPlainTextEdit>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QWidget>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("泵站监控"));
    resize(480, 400);

    // QMainWindow 通过中央控件承载页面布局。
    auto *central = new QWidget(this);
    setCentralWidget(central);
    auto *page = new QVBoxLayout(central);

    auto *connection = new QFormLayout;
    page->addLayout(connection);

    auto *hostEdit = new QLineEdit(QStringLiteral("127.0.0.1"), central);
    auto *portEdit = new QSpinBox(central);
    portEdit->setRange(1, 65535);
    portEdit->setValue(1502);

    connection->addRow(QStringLiteral("地址"), hostEdit);
    connection->addRow(QStringLiteral("端口"), portEdit);

    auto *buttons = new QHBoxLayout;

    // 创建连接按钮并保存对象指针
    auto *connectButton = new QPushButton(QStringLiteral("连接"), central);

    // 将连接按钮添加到水平布局
    buttons->addWidget(connectButton);

    auto *disconnectButton = new QPushButton(QStringLiteral("断开"), central);
    disconnectButton->setEnabled(false);
    buttons->addWidget(disconnectButton);
    // 创建清空地址按钮，父控件为 central
    auto *clearHostButton = new QPushButton(QStringLiteral("清空地址"), central);

    // 将按钮添加到水平布局中
    buttons->addWidget(clearHostButton);

    // 点击按钮时，清空服务器地址输入框
    QObject::connect(clearHostButton, &QPushButton::clicked,
                     hostEdit, &QLineEdit::clear);
    connection->addRow(buttons);

    auto *status = new QLabel(QStringLiteral("未连接"), central);
    connection->addRow(QStringLiteral("连接状态"), status);
    // 采集接入之前，读数用占位符表示。
    auto *readings = new QFormLayout;
    readings->addRow(QStringLiteral("温度"), new QLabel(QStringLiteral("— °C"), central));
    readings->addRow(QStringLiteral("压力"), new QLabel(QStringLiteral("— bar"), central));
    readings->addRow(QStringLiteral("转速"), new QLabel(QStringLiteral("— rpm"), central));
    readings->addRow(QStringLiteral("状态字"), new QLabel(QStringLiteral("—"), central));
    page->addLayout(readings);

    // 事件区只用于显示程序生成的事件。
    page->addWidget(new QLabel(QStringLiteral("事件"), central));
    auto *events = new QPlainTextEdit(central);
    events->setReadOnly(true);
    events->setPlaceholderText(QStringLiteral("暂无事件"));
    page->addWidget(events, 1);

    // ================= 后台工作线程 =================

    // 1. 打印当前主线程的 ID
    qInfo() << "GUI thread ID:" << QThread::currentThreadId();

    // 2. 创建后台轮询工作对象，不设置父对象
    auto *worker = new PollWorker;

    // 3. 将工作对象移动到工作线程
    worker->moveToThread(&workerThread_);

    // 4. 检查工作对象的线程归属是否正确
    qInfo() << "Worker affinity OK:"
            << (worker->thread() == &workerThread_);

    // 5. 工作线程结束时，自动安排销毁工作对象
    QObject::connect(&workerThread_, &QThread::finished,
                     worker, &QObject::deleteLater);

    // 6. 工作线程启动后，打印工作线程 ID
    QObject::connect(&workerThread_, &QThread::started,
                     worker, []()
                     { qInfo() << "Worker thread ID:"
                               << QThread::currentThreadId(); });

    // 7. 当前阶段的基本退出保护
    // 应用程序退出时，先停止后台采集，再结束工作线程
    QObject::connect(qApp, &QCoreApplication::aboutToQuit,
                     this, [this, worker]()
                     {

        if (workerThread_.isRunning()) {

            // 请求工作线程执行 stop()
            // 等待 stop() 执行完毕后再继续
            QMetaObject::invokeMethod(
                worker,
                &PollWorker::stop,
                Qt::BlockingQueuedConnection
            );

            // 请求工作线程退出事件循环
            workerThread_.quit();

            // 等待工作线程完全结束
            workerThread_.wait();
        }

        qInfo() << "Worker thread stopped."; });

    // ================= 跨线程信号槽连接 =================

    // 1. 主线程请求启动采集
    const auto startConnection =
        QObject::connect(this, &MainWindow::startRequested,
                         worker, &PollWorker::start,
                         Qt::QueuedConnection);

    // 2. 主线程请求停止采集
    const auto stopConnection =
        QObject::connect(this, &MainWindow::stopRequested,
                         worker, &PollWorker::stop,
                         Qt::QueuedConnection);

    // 3. 主线程接收工作线程发送的采集样本
    const auto sampleConnection =
        QObject::connect(worker, &PollWorker::sampleReady, this, [](const PumpSample &sample)
                         {
                             // 打印当前接收数据的线程 ID
                             qInfo() << "Sample received in thread:"
                                     << QThread::currentThreadId();

                             // 打印本次采集的完整数据
                             qInfo() << "Session ID:" << sample.sessionId
                                     << "Temperature:" << sample.temperatureC
                                     << "Pressure:" << sample.pressureBar
                                     << "RPM:" << sample.rpm
                                     << "Status:" << sample.statusWord
                                     << "Running:" << sample.running
                                     << "Fault:" << sample.fault
                                     << "Time:" << sample.timestamp.toString("HH:mm:ss"); }, Qt::QueuedConnection);

    // 4. 主线程接收工作线程发送的通信状态
    const auto stateConnection =
        QObject::connect(worker, &PollWorker::stateChanged, this, [this, connectButton](quint64 sessionId, const QString &message)
                         {
                             // 忽略旧会话的状态信息
                             if (sessionId != currentSessionId_)
                             {
                                 return;
                             }

                             // 打印当前通信状态
                             qInfo() << "Session ID:" << sessionId
                                     << "State:" << message;

                             // 连接失败、读取失败或断开后，允许重新连接
                             if (message != QStringLiteral("连接成功"))
                             {
                                 connectButton->setEnabled(true);
                             }
                         },
                         Qt::QueuedConnection);

    // 检查四条信号槽连接是否全部建立成功
    qInfo() << "Worker connections OK:"
            << (startConnection && stopConnection && sampleConnection && stateConnection);

    // ================= 连接按钮 =================

    // 用户点击连接按钮时，向工作线程发送启动采集请求
    QObject::connect(connectButton, &QPushButton::clicked,
                     this, [this, hostEdit, portEdit, connectButton]()
                     {

        // 1. 获取地址输入框中的文本，并去掉首尾空白字符
        const QString host = hostEdit->text().trimmed();

        // 2. 获取端口号
        const int port = portEdit->value();

        // 3. 检查地址是否为空
        if (host.isEmpty()) {
            qInfo() << "设备地址不能为空";
            return;
        }

        // 4. 为本次连接分配新的会话编号
        ++currentSessionId_;

        // 5. 暂时禁用连接按钮，避免重复点击
        connectButton->setEnabled(false);

        // 6. 打印本次连接参数
        qInfo() << "Start requested:"
                << "Host:" << host
                << "Port:" << port
                << "Session ID:" << currentSessionId_;

        // 7. 发送信号，请求工作线程启动采集
        emit startRequested(host, port, currentSessionId_); });
    // 8. 启动工作线程
    workerThread_.start();
}