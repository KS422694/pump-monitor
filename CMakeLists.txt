cmake_minimum_required(VERSION 3.16)
project(pump_monitor LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(MODBUS REQUIRED IMPORTED_TARGET libmodbus)
add_library(modbus_client STATIC client/modbus_client.cpp)
target_link_libraries(modbus_client PUBLIC PkgConfig::MODBUS)

add_executable(modbus_probe client/probe_main.cpp)
target_link_libraries(modbus_probe PRIVATE modbus_client)

# 查找 Qt6 Widgets 组件
find_package(Qt6 REQUIRED COMPONENTS Widgets)

# 开启 Qt 元对象自动编译
set(CMAKE_AUTOMOC ON)

# 创建泵站监控程序，指定参与构建的源文件
add_executable(pump_monitor
    app/main.cpp
    app/main_window.cpp
    app/main_window.h
    app/poll_worker.cpp
    app/poll_worker.h
    app/pump_sample.h
)

# 链接 Qt 界面库和 Modbus 客户端静态库
target_link_libraries(pump_monitor PRIVATE
    Qt6::Widgets
    modbus_client
)

