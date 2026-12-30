# 第三方依赖

| 组件 | 验证版本 | 用途与上游资料 |
|---|---|---|
| libmodbus | 3.1.10 | 探针和 Qt 客户端的 Modbus TCP 通信。上游头文件标注 LGPL-2.1-or-later，见 [源文件](https://github.com/stephane/libmodbus/blob/v3.1.10/src/modbus.h) 和 [许可文本](https://github.com/stephane/libmodbus/blob/v3.1.10/COPYING.LESSER)。 |
| Qt 6 Core、Gui、Widgets | 6.4.2 | 事件循环、线程与界面。Qt Widgets 提供 LGPL v3 等许可选项，见 [Qt Widgets 许可说明](https://doc.qt.io/qt-6/qtwidgets-index.html#licenses) 和 [Qt 许可说明](https://doc.qt.io/qt-6/licensing.html)。 |

项目通过 pkg-config 和 CMake 查找开发环境提供的库。仓库未附带这些库的源码或二进制文件。模拟器仅使用 C 和 Linux/POSIX 接口。
