#pragma once

#include <cstdint>
#include <memory>
#include <modbus.h>

// 一次读取并解码后的泵站数据。
struct PumpReading {
    double temperatureC = 0.0;
    double pressureBar = 0.0;
    int rpm = 0;
    std::uint16_t statusWord = 0;
    bool running = false;
    bool fault = false;
};

class ModbusClient {
public:
    // 连接成功时返回 true。
    bool open(const char* host, int port);

    // 读齐 4 个寄存器后才更新 reading，并返回 true。
    bool readSample(PumpReading& reading);

    // 关闭连接并释放上下文，可以重复调用。
    void close() noexcept;

private:
    // 先关闭已建立的连接，再释放 libmodbus 上下文。
    struct ContextDeleter {
        void operator()(modbus_t* ctx) const noexcept;
    };

    std::unique_ptr<modbus_t, ContextDeleter> ctx_{nullptr};
};
