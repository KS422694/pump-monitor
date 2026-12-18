#pragma once

#include <QDateTime> // Qt 日期和时间类型
#include <QMetaType> // Qt 元类型系统
#include <QtGlobal>  // quint64 等基础数据类型
#include <cstdint>   // std::uint16_t

// 一次完整的泵站采集样本，用于线程之间传递数据
struct PumpSample
{
    quint64 sessionId = 0; // 连接会话编号

    double temperatureC = 0.0; // 温度，单位 ℃
    double pressureBar = 0.0;  // 压力，单位 bar
    int rpm = 0;               // 转速，单位 r/min

    std::uint16_t statusWord = 0; // 原始状态字
    bool running = false;         // 是否正在运行
    bool fault = false;           // 是否存在故障

    QDateTime timestamp; // 本次成功采集的时间
};

// 将自定义结构体声明为 Qt 元类型
Q_DECLARE_METATYPE(PumpSample)