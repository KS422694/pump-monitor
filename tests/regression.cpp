#include "main_window.h"
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSpinBox>
#include <QThread>
#include <atomic>
#include <cstdio>
#include <stdexcept>

namespace {
std::atomic<bool> threadWarning{false};

void check(bool ok, const char* message)
{
    if (!ok)
        throw std::runtime_error(message);
}

template<class Condition>
void until(Condition condition, const char* error, int limit = 2500)
{
    QElapsedTimer t;
    t.start();
    while (!condition()) {
        check(t.elapsed() < limit, error);
        QApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(10);
    }
}

QString binary(const QString& name)
{
    return QCoreApplication::applicationDirPath() + "/" + name;
}

class Simulator {
public:
    QProcess child;
    QByteArray output;

    void start(const QString& mode = "normal")
    {
        output.clear();
        child.start(binary("pump_sim"), {"--mode", mode});
        check(child.waitForStarted(), "pump_sim start");
        until([&] {
            output += child.readAllStandardOutput();
            check(child.state() != QProcess::NotRunning, "pump_sim exited, check port 1502");
            return output.contains("127.0.0.1:1502");
        }, "listen");
    }

    void waitForSilence()
    {
        until([&] {
            output += child.readAllStandardOutput();
            return output.contains("silent-once:");
        }, "4th request", 4500);
    }

    void stop()
    {
        if (child.state() != QProcess::NotRunning) {
            child.terminate();
            check(child.waitForFinished(2000), "pump_sim stop");
        }
    }
    ~Simulator()
    {
        if (child.state() != QProcess::NotRunning) {
            child.kill();
            child.waitForFinished();
        }
    }
};

struct Screen {
    MainWindow window;
    QPushButton* start = window.findChild<QPushButton*>("connect");
    QPushButton* stop = window.findChild<QPushButton*>("disconnect");
    QPlainTextEdit* events = window.findChild<QPlainTextEdit*>();

    Screen()
    {
        check(start && stop && events, "missing controls");
        window.show();
    }
    QString label(const char* name) { return window.findChild<QLabel*>(name)->text(); }
    QString log() { return events->toPlainText(); }
    bool online() { return label("status") == "在线"; }
    void connectPump()
    {
        start->click();
        start->click();
        check(!start->isEnabled() && stop->isEnabled(), "repeated start");
        until([&] { return online(); }, "online");
    }
    void disconnectPump()
    {
        stop->click();
        check(label("status") == "停止中" && !start->isEnabled(), "stopping");
        until([&] { return start->isEnabled(); }, "disconnect");
        check(label("status") == "未连接" && !stop->isEnabled(), "idle");
        invalid();
    }
    void invalid()
    {
        for (auto field : {"temperature", "pressure", "speed", "word"})
            check(label(field) == "--", "stale value");
        check(label("alarm") == "暂无有效数据", "stale alarm");
    }
    void capture(const QString& name)
    {
        const auto dir = qEnvironmentVariable("PUMP_SHOTS");
        if (!dir.isEmpty())
            check(window.grab().save(QDir(dir).filePath(name + ".png")), "save image");
    }
    void close()
    {
        QElapsedTimer t;
        t.start();
        check(window.close(), "close");
        std::printf("close elapsed_ms=%lld\n", static_cast<long long>(t.elapsed()));
        check(t.elapsed() < 1600, "shutdown too slow");
    }
};

void probe(bool expected)
{
    QProcess p;
    p.start(binary("modbus_probe"), QStringList{});
    check(p.waitForFinished(3000) && p.exitStatus() == QProcess::NormalExit, "probe");
    check(p.exitCode() == (expected ? 0 : 1), "probe exit code");
    const auto data = p.readAllStandardOutput();
    if (expected) {
        check(data.contains("42.0") && data.contains("3.25") && data.contains("1450")
              && data.contains("0x0001") && data.contains("42.2"), "probe data");
        std::printf("%s", data.constData());
    }
}

void regression()
{
    AlarmRules rules;
    PumpSample edge;
    edge.temperatureC = 70.0;
    check(rules.update(edge).isEmpty(), "threshold at 70");
    edge.temperatureC = 70.1;
    check(rules.update(edge).size() == 1 && rules.update(edge).isEmpty(), "alarm repeat");

    Simulator sim;
    sim.start();
    probe(true);
    sim.stop();
    probe(false);
    {
        Screen ui;
        ui.window.findChild<QSpinBox*>("port")->setValue(1503);
        ui.start->click();
        until([&] { return ui.log().contains("连接失败"); }, "wrong port");
        ui.invalid();
        ui.close();
    }
    {
        Screen ui;
        ui.start->click();
        until([&] { return ui.log().contains("连接失败"); }, "server absent");
        ui.disconnectPump();
        sim.start();
        const auto log = ui.log();
        QElapsedTimer delay;
        delay.start();
        until([&] { return delay.elapsed() > 2300; }, "retry cancellation", 3000);
        check(log == ui.log() && !ui.online(), "unwanted retry");
        for (int i = 0; i < 5; ++i) {
            ui.connectPump();
            if (i == 0) {
                check(ui.label("temperature") == "42.0 °C" && ui.label("pressure") == "3.25 bar"
                      && ui.label("speed") == "1450 rpm" && ui.label("word") == "0x0001", "first frame");
                ui.capture("online");
            }
            // 首次失败的旧会话为 1，向当前窗口投递旧帧和旧错误。
            PumpSample late;
            late.sessionId = 1;
            late.temperatureC = 99;
            const auto before = ui.label("temperature");
            check(QMetaObject::invokeMethod(&ui.window, "showSample", Q_ARG(PumpSample, late)),
                  "late sample injection");
            check(QMetaObject::invokeMethod(&ui.window, "showRetry", Q_ARG(quint64, 1),
                                            Q_ARG(QString, QString("late"))), "late retry injection");
            check(ui.online() && before == ui.label("temperature"), "session isolation");
            ui.disconnectPump();
        }
        std::puts("PASS probe, unavailable, wrong port, cancel retry, 5 cycles, stale events");
        ui.connectPump();
        sim.stop();
        until([&] { return !ui.online(); }, "disconnect not detected");
        ui.invalid();
        sim.start();
        QElapsedTimer t;
        t.start();
        until([&] { return ui.online(); }, "restart recovery", 4000);
        std::printf("PASS restart_to_online_ms=%lld\n", static_cast<long long>(t.elapsed()));
        ui.close();
        sim.stop();
    }
    {
        sim.start("alarm");
        Screen ui;
        ui.connectPump();
        until([&] { return ui.label("word") == "0x0003"; }, "fault", 7000);
        check(ui.label("temperature") == "75.0 °C" && ui.online(), "alarm frame");
        ui.capture("alarm");
        until([&] { return ui.log().contains("设备故障恢复"); }, "alarm recovery", 5000);
        for (auto event : {"高温告警触发", "设备故障触发", "高温告警恢复", "设备故障恢复"})
            check(ui.log().count(event) == 1, "alarm count");
        std::printf("PASS alarm transitions\n%s\n", qPrintable(ui.log()));
        ui.close();
        sim.stop();
    }
    {
        sim.start("silent-once");
        Screen ui;
        ui.connectPump();
        sim.waitForSilence();
        QElapsedTimer t;
        t.start();
        const auto last = ui.label("last");
        int ticks = 0;
        until([&] { ++ticks; return ui.log().contains("读取超时"); }, "timeout", 1300);
        const auto elapsed = t.restart();
        check(elapsed >= 300 && elapsed < 1100 && ticks > 10, "timeout or UI blocked");
        ui.invalid();
        check(last == ui.label("last"), "last success changed on failure");
        ui.capture("timeout");
        until([&] { return ui.online(); }, "reconnect", 4000);
        check(ui.label("temperature") == "42.4 °C", "5th frame");
        std::printf("PASS timeout_observed_ms=%lld gui_iterations=%d retry_to_online_ms=%lld\n",
                    static_cast<long long>(elapsed), ticks, static_cast<long long>(t.elapsed()));
        ui.close();
        sim.stop();
    }
    {
        sim.start("silent-once");
        Screen ui;
        ui.connectPump();
        sim.waitForSilence();
        ui.close();
        sim.stop();
        std::puts("PASS close during unanswered read");
    }
}

void soak()
{
    Simulator sim;
    sim.start();
    Screen ui;
    ui.connectPump();
    QElapsedTimer t;
    t.start();
    QString previous;
    int changes = 0;
    qint64 lastUpdate = 0;
    int next = 60;
    until([&] {
        check(ui.online() && ui.log().count("采集在线") == 1 && !ui.log().contains("重试"),
              "lost connection");
        const auto value = ui.label("temperature");
        if (previous != value) {
            previous = value;
            lastUpdate = t.elapsed();
            ++changes;
        }
        check(t.elapsed() - lastUpdate < 3500, "stale display");
        if (t.elapsed() >= next * 1000) {
            std::printf("soak seconds=%d displayed_changes=%d\n", next, changes);
            next += 60;
        }
        return next > 600;
    }, "soak", 615000);
    ui.close();
    sim.stop();
}

} // namespace

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    qInstallMessageHandler([](QtMsgType type, const QMessageLogContext&, const QString& msg) {
        if (type >= QtWarningMsg && (msg.contains("QThread:") || msg.contains("QObject::")
            || msg.contains("QTimer::") || msg.contains("different thread")))
            threadWarning = true;
        std::fprintf(stderr, "%s\n", qPrintable(msg));
    });
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    qRegisterMetaType<PumpSample>();
    try {
        if (app.arguments().contains("--soak"))
            soak();
        else
            regression();
        check(!threadWarning, "thread or timer warning");
        std::puts("PASS no thread/timer warnings");
    } catch (const std::exception& e) {
        std::fprintf(stderr, "FAIL %s\n", e.what());
        return 1;
    }
    return 0;
}
