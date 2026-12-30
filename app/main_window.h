#pragma once

#include <QMainWindow>
#include <QThread>
#include "alarm_rules.h"

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class PollWorker;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

signals:
    void startRequested(QString host, int port, quint64 sessionId);
    void stopRequested();

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void showSample(const PumpSample& sample);
    void showRetry(quint64 session, const QString& reason);

private:
    enum class State { Idle, Connecting, Online, Stopping };
    void buildUi();
    void setState(State state);
    void clearValues();
    void logEvent(const QString& message);
    void startSession();
    void stopSession();
    void shutdown();
    bool accepts(quint64 session) const;

    QThread workerThread_;
    PollWorker* worker_ = nullptr;
    quint64 currentSessionId_ = 0;
    State state_ = State::Idle;
    AlarmRules alarms_;

    QLineEdit* host_;
    QSpinBox* port_;
    QPushButton *start_, *stop_, *clear_;
    QLabel *status_, *temperature_, *pressure_, *speed_, *word_, *last_, *alarm_;
    QPlainTextEdit* events_;
};
