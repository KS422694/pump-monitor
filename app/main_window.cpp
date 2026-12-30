#include "main_window.h"
#include "poll_worker.h"
#include <QApplication>
#include <QCloseEvent>
#include <QDebug>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <arpa/inet.h>

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent)
{
    buildUi();
    clearValues();
    setState(State::Idle);

    worker_ = new PollWorker;
    worker_->moveToThread(&workerThread_);
    connect(&workerThread_, &QThread::finished, worker_, &QObject::deleteLater);
    connect(&workerThread_, &QThread::started, worker_, [] {
        qInfo() << "Worker thread ID:" << QThread::currentThreadId();
    });
    connect(this, &MainWindow::startRequested, worker_, &PollWorker::start, Qt::QueuedConnection);
    connect(this, &MainWindow::stopRequested, worker_, &PollWorker::stop, Qt::QueuedConnection);
    connect(worker_, &PollWorker::sampleReady, this, &MainWindow::showSample, Qt::QueuedConnection);
    connect(worker_, &PollWorker::retrying, this, &MainWindow::showRetry, Qt::QueuedConnection);
    connect(worker_, &PollWorker::stopped, this, [this](quint64 id) {
        if (id == currentSessionId_ && state_ == State::Stopping) {
            setState(State::Idle);
            logEvent("已断开，自动重连已停止");
        }
    }, Qt::QueuedConnection);
    connect(qApp, &QCoreApplication::aboutToQuit, this, &MainWindow::shutdown);
    qInfo() << "GUI thread ID:" << QThread::currentThreadId();
    workerThread_.start();
}

void MainWindow::buildUi()
{
    setWindowTitle("泵站监控终端");
    resize(760, 510);
    auto* panel = new QWidget(this);
    setCentralWidget(panel);
    panel->setObjectName("panel");
    setStyleSheet(R"(
        QWidget { color: #17344a; font-size: 15px; }
        #panel { background: #f2f6f8; }
        #title { font-size: 22px; font-weight: bold; }
        #status { padding: 5px 16px; border-radius: 10px; font-weight: bold; }
        QLineEdit, QSpinBox, QPlainTextEdit, QPushButton, QFrame[card="true"] {
            border: 1px solid #d2dfe5; border-radius: 7px; background: white;
        }
        QLineEdit, QSpinBox, QPushButton { padding: 7px 12px; }
        QPushButton:enabled:hover { border-color: #008575; }
        QPushButton#connect:enabled { color: white; background: #007c70; }
        QPushButton:disabled { color: #889aaa; background: #e7edf1; }
        QLabel[metric="true"] { font-size: 23px; font-weight: bold; }
        QPlainTextEdit { padding: 8px; font-size: 14px; }
    )");
    auto* page = new QVBoxLayout(panel);
    page->setContentsMargins(22, 18, 22, 20);
    page->setSpacing(14);
    auto* heading = new QHBoxLayout;
    auto* title = new QLabel("循环水泵监控   /   P-01");
    title->setObjectName("title");
    heading->addWidget(title);
    heading->addStretch();
    status_ = new QLabel;
    status_->setObjectName("status");
    heading->addWidget(status_);
    page->addLayout(heading);

    auto* row = new QHBoxLayout;
    host_ = new QLineEdit("127.0.0.1");
    host_->setObjectName("host");
    host_->setPlaceholderText("IPv4 地址");
    port_ = new QSpinBox;
    port_->setObjectName("port");
    port_->setRange(1, 65535);
    port_->setValue(1502);
    start_ = new QPushButton("连接");
    start_->setObjectName("connect");
    stop_ = new QPushButton("断开");
    stop_->setObjectName("disconnect");
    clear_ = new QPushButton("清空地址");
    row->addWidget(new QLabel("地址"));
    row->addWidget(host_, 1);
    row->addWidget(new QLabel("端口"));
    row->addWidget(port_);
    row->addWidget(start_);
    row->addWidget(stop_);
    row->addWidget(clear_);
    page->addLayout(row);
    connect(clear_, &QPushButton::clicked, host_, &QLineEdit::clear);
    connect(start_, &QPushButton::clicked, this, &MainWindow::startSession);
    connect(stop_, &QPushButton::clicked, this, &MainWindow::stopSession);

    auto* cards = new QHBoxLayout;
    auto metric = [cards](const QString& caption, const QString& name) {
        auto* frame = new QFrame;
        frame->setProperty("card", true);
        auto* column = new QVBoxLayout(frame);
        column->setContentsMargins(14, 12, 14, 14);
        column->addWidget(new QLabel(caption));
        auto* value = new QLabel;
        value->setObjectName(name);
        value->setProperty("metric", true);
        column->addWidget(value);
        cards->addWidget(frame, 1);
        return value;
    };
    temperature_ = metric("温度", "temperature");
    pressure_ = metric("压力", "pressure");
    speed_ = metric("转速", "speed");
    word_ = metric("状态字", "word");
    page->addLayout(cards);

    auto* info = new QHBoxLayout;
    alarm_ = new QLabel;
    alarm_->setObjectName("alarm");
    last_ = new QLabel("--");
    last_->setObjectName("last");
    info->addWidget(alarm_);
    info->addStretch();
    info->addWidget(new QLabel("最近成功采集"));
    info->addWidget(last_);
    page->addLayout(info);
    page->addWidget(new QLabel("事件记录"));
    events_ = new QPlainTextEdit;
    events_->setReadOnly(true);
    events_->setMaximumBlockCount(300);
    events_->setPlaceholderText("连接设备后显示通信和告警事件");
    page->addWidget(events_, 1);
}

void MainWindow::setState(State state)
{
    state_ = state;
    const bool idle = state == State::Idle;
    for (QWidget* control : QList<QWidget*>{host_, port_, start_, clear_})
        control->setEnabled(idle);
    stop_->setEnabled(state == State::Connecting || state == State::Online);
    switch (state) {
    case State::Idle:       status_->setText("未连接"); break;
    case State::Connecting: status_->setText("连接中"); break;
    case State::Online:     status_->setText("在线"); break;
    case State::Stopping:   status_->setText("停止中"); break;
    }
    status_->setStyleSheet(state == State::Online ? "background:#d4f3ea;color:#006853;"
        : idle ? "background:#dfe8ee;" : "background:#fff0ce;color:#875100;");
}

void MainWindow::logEvent(const QString& message)
{
    events_->appendPlainText(QTime::currentTime().toString("HH:mm:ss  ") + message);
}

void MainWindow::clearValues()
{
    for (auto* label : {temperature_, pressure_, speed_, word_})
        label->setText("--");
    alarm_->setStyleSheet("color:#577186;");
    alarm_->setText("暂无有效数据");
}

void MainWindow::startSession()
{
    if (state_ != State::Idle)
        return;
    const QString address = host_->text().trimmed();
    in_addr ip{};
    if (inet_pton(AF_INET, address.toUtf8().constData(), &ip) != 1) {
        logEvent("请输入有效的 IPv4 地址");
        return;
    }
    ++currentSessionId_;
    alarms_ = AlarmRules{};
    last_->setText("--");
    setState(State::Connecting);
    logEvent(QString("正在连接 %1:%2").arg(address).arg(port_->value()));
    emit startRequested(address, port_->value(), currentSessionId_);
}

bool MainWindow::accepts(quint64 session) const
{
    // 停止请求发出到收到确认之间，队列里还可能有最后一帧。
    return session == currentSessionId_ &&
           (state_ == State::Connecting || state_ == State::Online);
}

void MainWindow::stopSession()
{
    if (!accepts(currentSessionId_))
        return;
    setState(State::Stopping);
    clearValues();
    emit stopRequested();
}

void MainWindow::showRetry(quint64 session, const QString& reason)
{
    if (!accepts(session))
        return;
    setState(State::Connecting);
    clearValues();
    logEvent(reason + "，2 秒后重试");
}

void MainWindow::showSample(const PumpSample& sample)
{
    if (!accepts(sample.sessionId))
        return;
    if (state_ != State::Online) {
        setState(State::Online);
        logEvent("采集在线");
    }
    temperature_->setText(QString::number(sample.temperatureC, 'f', 1) + " °C");
    pressure_->setText(QString::number(sample.pressureBar, 'f', 2) + " bar");
    speed_->setText(QString::number(sample.rpm) + " rpm");
    word_->setText(QString("0x%1").arg(sample.statusWord, 4, 16, QChar('0')));
    last_->setText(sample.timestamp.toString("yyyy-MM-dd HH:mm:ss"));

    for (const auto& event : alarms_.update(sample))
        logEvent(event);
    QStringList flags;
    flags << (sample.running ? "运行" : "停机");
    if (alarms_.hot()) flags << "高温";
    if (alarms_.fault()) flags << "设备故障";
    const bool alert = alarms_.hot() || alarms_.fault();
    if (!alert) flags << "无告警";
    alarm_->setStyleSheet(alert ? "color:#ae3518;font-weight:bold;" : "color:#007062;");
    alarm_->setText(flags.join("  /  "));
}

void MainWindow::shutdown()
{
    if (!workerThread_.isRunning())
        return;
    state_ = State::Stopping;
    // 仅在退出时同步等待。stop 不回调 GUI，普通断开仍是异步的。
    QMetaObject::invokeMethod(worker_, &PollWorker::stop, Qt::BlockingQueuedConnection);
    workerThread_.quit();
    workerThread_.wait();
    qInfo() << "Worker thread stopped.";
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    shutdown();
    event->accept();
}

MainWindow::~MainWindow()
{
    shutdown();
}
