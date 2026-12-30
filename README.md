# 基于 Modbus TCP 的泵站设备监控终端

在 Ubuntu 上用一个 C 模拟器提供循环水泵的温度、压力、转速和状态字。Qt 终端通过独立工作线程读取数据，在通信中断时清空读数并自动重连。命令行探针可单独验证协议，便于区分设备、通信和显示问题。

![模拟器第六次读取时，75.0 °C 高温与设备故障同时出现](docs/alarm.png)

## 快速运行

实测环境为 Ubuntu 24.04.4 LTS、GCC/G++ 13.3.0、CMake 3.28.3、Qt 6.4.2 和 libmodbus 3.1.10。需要 C11、C++17、CMake 3.16 或以上、pkg-config、Qt 6 Widgets 和 libmodbus 开发文件。Ubuntu 的对应开发包包括 `build-essential cmake pkg-config qt6-base-dev libmodbus-dev`。如已自行安装 libmodbus，先用下面的命令确认实际选用的版本。

在源码根目录执行以下命令。构建目录独立于源码。

```bash
pkg-config --modversion Qt6Widgets libmodbus
cmake -S . -B "$HOME/build/pump-monitor" -DCMAKE_BUILD_TYPE=Release
cmake --build "$HOME/build/pump-monitor" -j 3
```

在 Ubuntu 第一个终端启动模拟器。

```bash
"$HOME/build/pump-monitor/pump_sim" --mode normal
```

在 Ubuntu 图形桌面的第二个终端依次运行探针和监控终端。点击「连接」，默认使用 `127.0.0.1:1502`。如果远程终端没有图形显示环境，可从虚拟机桌面启动监控程序。

```bash
"$HOME/build/pump-monitor/modbus_probe"
"$HOME/build/pump-monitor/pump_monitor"
```

探针读三帧后退出。首次有效读取为 **42.0 °C、3.25 bar、1450 rpm、0x0001**。模拟器按进程累计有效读取次数，探针先跑会消耗三帧。要从第一帧演示窗口，请重启模拟器，直接用监控终端连接。模拟器一次服务一个客户端。

## 数据怎样到达界面

```mermaid
flowchart LR
    subgraph GUI["GUI 线程"]
        W["MainWindow"]
        A["AlarmRules"]
        W -->|有效样本| A
        A -->|触发或恢复| W
    end
    subgraph Worker["QThread 工作线程"]
        P["PollWorker + QTimer"]
        C["ModbusClient"]
        P --> C
    end
    W -->|启动 / 停止| P
    P -->|带会话号的样本、重试和停止确认| W
    C <-->|FC03| S["pump_sim"]
    T["modbus_probe"] <-->|同一客户端库| S
```

- [模拟器](simulator/pump_sim.c) 使用 POSIX socket，分两步收满 7 字节 MBAP 头和剩余 PDU，按大端解析请求。FC03 支持范围内的连续读取，非法功能、地址和数据值分别返回异常码 01、02、03。
- [客户端](client/modbus_client.cpp) 用带自定义删除器的 `unique_ptr` 管理连接。仅当一次读齐 4 个寄存器时更新样本。探针和界面复用同一个静态库。
- [轮询](app/poll_worker.cpp) 在工作线程启动后创建客户端和单次定时器。首次立即读取，此后每次成功约 1 秒后再读。失败时释放连接，约 2 秒后尝试连接并立即读首帧。响应超时设为 500 ms。
- [窗口](app/main_window.cpp) 只在收到有效样本后切换为在线。每次手动连接生成新的会话号，样本和重试通知要同时满足会话号匹配、窗口仍在采集。断开时立即失效，等工作线程确认停止后才允许再次连接。
- [告警](app/alarm_rules.cpp) 分别跟踪温度大于 70 °C、故障位置位。只记录触发和恢复。通信中断期间不更新告警判定，自动恢复后再依新样本判断。手动开启新会话会重置判定。
- 关闭窗口时，在工作线程中停定时器、释放客户端，再执行 `quit()` 和 `wait()`。线程结束时由 `finished → deleteLater` 释放工作对象。退出可能需要等本次阻塞读取结束。

## 寄存器约定

[共同定义](common/register_map.h) 采用从 0 开始的地址。模拟器仅监听本机回环地址。

| 偏移 | 内容 | 换算 | 首帧原始值 |
|---|---|---|---|
| 0 | 温度 | 除以 10，单位 °C | 420 |
| 1 | 压力 | 除以 100，单位 bar | 325 |
| 2 | 转速 | 单位 rpm | 1450 |
| 3 | 状态字 | bit0 运行，bit1 设备故障 | 0x0001 |

## 故障演示与回归

停止当前模拟器后，用 `--mode alarm` 演示高温、故障和恢复，或用 `--mode silent-once` 演示超时重连。[两分钟演示与实测记录](docs/demo.md) 包含步骤、截图和计时口径。

运行自动回归前，先关闭手动启动的模拟器和监控终端，并确保本机 1502、1503 端口空闲。测试会启动自己的模拟器和 Qt 窗口，使用 Qt 离屏平台，无需图形桌面。

```bash
cd "$HOME/build/pump-monitor"
ctest -V
QT_QPA_PLATFORM=offscreen ./pump_regression --soak
```

本版本针对单台模拟设备的只读监控。没有设备控制、多客户端并发、历史数据库或实际泵站部署。测试覆盖 Ubuntu TCP 回环环境。

[项目许可](LICENSE) · [第三方依赖](THIRD_PARTY.md)
