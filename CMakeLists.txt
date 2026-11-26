cmake_minimum_required(VERSION 3.16)
project(pump_monitor LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(MODBUS REQUIRED IMPORTED_TARGET libmodbus)
add_executable(modbus_probe client/probe_main.cpp)
target_link_libraries(modbus_probe PRIVATE PkgConfig::MODBUS)

find_package(Qt6 REQUIRED COMPONENTS Widgets)
add_executable(pump_monitor app/main.cpp)
target_link_libraries(pump_monitor PRIVATE Qt6::Widgets)

