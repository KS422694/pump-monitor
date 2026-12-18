#pragma once

#include <QMainWindow>
#include <QThread>
#include <QString>
#include <QtGlobal>

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    // 主窗口构造函数
    explicit MainWindow(QWidget* parent = nullptr);

signals:

    // 请求工作线程启动采集
    void startRequested(const QString& host,
                        int port,
                        quint64 sessionId);

    // 请求工作线程停止采集
    void stopRequested();

private:

    // 工作线程管理对象
    QThread workerThread_;

    // 当前连接的会话编号
    quint64 currentSessionId_ = 0;
};