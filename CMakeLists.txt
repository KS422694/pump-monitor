cmake_minimum_required(VERSION 3.16)
project(pump_monitor VERSION 1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra)

add_executable(pump_sim simulator/pump_sim.c)

find_package(PkgConfig REQUIRED)
pkg_check_modules(MODBUS REQUIRED IMPORTED_TARGET libmodbus)
add_library(modbus_client STATIC client/modbus_client.cpp)
target_link_libraries(modbus_client PUBLIC PkgConfig::MODBUS)

add_executable(modbus_probe client/probe_main.cpp)
target_link_libraries(modbus_probe PRIVATE modbus_client)

find_package(Qt6 REQUIRED COMPONENTS Widgets)
set(CMAKE_AUTOMOC ON)
# GUI 和回归程序使用同一套窗口、轮询与告警代码。
add_library(pump_ui STATIC
    app/main_window.cpp app/main_window.h
    app/poll_worker.cpp app/poll_worker.h
    app/alarm_rules.cpp app/alarm_rules.h app/pump_sample.h)
target_link_libraries(pump_ui PUBLIC Qt6::Widgets modbus_client)
target_include_directories(pump_ui PUBLIC app)

add_executable(pump_monitor app/main.cpp)
target_link_libraries(pump_monitor PRIVATE pump_ui)

include(CTest)
if(BUILD_TESTING)
    add_executable(pump_regression tests/regression.cpp)
    target_link_libraries(pump_regression PRIVATE pump_ui)
    add_dependencies(pump_regression pump_sim modbus_probe)
    add_test(NAME loopback COMMAND pump_regression)
    set_tests_properties(loopback PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 90)
endif()
