#include "modbus_client.h"
#include "../common/register_map.h"

#include <cerrno>

void ModbusClient::ContextDeleter::operator()(modbus_t* ctx) const noexcept
{
    modbus_close(ctx);
    modbus_free(ctx);
}

bool ModbusClient::open(const char* host, int port)
{
    // 如果已有连接，先关闭，再尝试连接新地址。
    close();

    modbus_t* ctx = modbus_new_tcp(host, port);
    if (ctx == nullptr) {
        return false;
    }

    // 统一设置连接/响应等待时间。关闭逐字节续时，避免半帧拖长等待。
    if (modbus_set_response_timeout(ctx, 0, 500000) == -1 ||
        modbus_set_byte_timeout(ctx, 0, 0) == -1 ||
        modbus_connect(ctx) == -1) {
        // 保留连接错误，供调用方显示。
        const int connectError = errno;
        modbus_free(ctx);
        errno = connectError;
        return false;
    }

    // 连接成功后，把上下文交给 unique_ptr 管理。
    ctx_.reset(ctx);
    return true;
}

void ModbusClient::close() noexcept
{
    // ctx_ 有值时调用删除器，已经为空时可直接返回。
    ctx_.reset();
}

bool ModbusClient::readSample(PumpReading& reading)
{
    if (!ctx_) {
        errno = ENOTCONN;
        return false;
    }

    // 从温度寄存器开始，一次读取四个连续的保持寄存器。
    std::uint16_t registers[PUMP_REG_COUNT]{};
    const int received = modbus_read_registers(
        ctx_.get(), PUMP_REG_TEMPERATURE, PUMP_REG_COUNT, registers);

    if (received != PUMP_REG_COUNT) {
        // 读取失败时保留 libmodbus 的错误。数量不符时设置协议错误。
        if (received >= 0) {
            errno = EPROTO;
        }
        return false;
    }

    // 先解码完整样本，再一次性更新调用方的读数。
    PumpReading sample;
    sample.temperatureC = registers[PUMP_REG_TEMPERATURE] / PUMP_TEMPERATURE_DIVISOR;
    sample.pressureBar = registers[PUMP_REG_PRESSURE] / PUMP_PRESSURE_DIVISOR;
    sample.rpm = registers[PUMP_REG_RPM];
    sample.statusWord = registers[PUMP_REG_STATUS];
    sample.running = (sample.statusWord & PUMP_STATUS_RUNNING_MASK) != 0;
    sample.fault = (sample.statusWord & PUMP_STATUS_FAULT_MASK) != 0;
    reading = sample;
    return true;
}
