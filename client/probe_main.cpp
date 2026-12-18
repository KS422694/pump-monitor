#include "modbus_client.h"

#include <cerrno>
#include <cstdio>

int main()
{
    ModbusClient client;

    // 循环开始前只连接一次，三次读取共享这条连接。
    if (!client.open("127.0.0.1", 1502)) {
        std::fprintf(stderr, "连接失败：%s\n", modbus_strerror(errno));
        return 1;
    }

    PumpReading reading;
    constexpr int frameCount = 3;
    for (int frame = 1; frame <= frameCount; ++frame) {
        if (!client.readSample(reading)) {
            std::fprintf(stderr, "第 %d 帧读取失败：%s\n",
                         frame, modbus_strerror(errno));
            return 1;
        }

        std::printf("第 %d 帧：温度 %.1f °C / 压力 %.2f bar / 转速 %d rpm / 状态字 0x%04X\n",
                    frame, reading.temperatureC, reading.pressureBar,
                    reading.rpm, static_cast<unsigned int>(reading.statusWord));
    }

    // main 退出时，client 的析构会关闭连接并释放上下文。
    return 0;
}
