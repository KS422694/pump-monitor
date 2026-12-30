#include "../common/register_map.h"
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static ssize_t recv_all(int fd, unsigned char *buffer, size_t length)
{
    size_t total = 0;

    while (total < length)
    {
        // 从尚未填充的位置开始，只接收剩余的字节数
        ssize_t count = recv(fd, buffer + total, length - total, 0);
        if (count > 0)
        {
            total += (size_t)count;
        }
        else if (count == 0)
        {
            // 对端关闭发送方向，返回已经收到的字节数
            break;
        }
        else if (errno != EINTR)
        {
            return -1;
        }
        // EINTR 表示调用被信号打断，继续接收
    }

    return (ssize_t)total;
}

static int send_all(int fd, const unsigned char *buffer, size_t length)
{
    size_t sent = 0;

    while (sent < length)
    {
        ssize_t count = send(fd, buffer + sent, length - sent, MSG_NOSIGNAL);
        if (count == -1 && errno == EINTR)
        {
            continue;
        }
        if (count == -1)
        {
            perror("send");
            return 1;
        }
        if (count == 0)
        {
            fputs("发送未前进\n", stderr);
            return 1;
        }
        sent += (size_t)count;
    }

    return 0;
}

static int send_exception(int fd, const unsigned char header[7],
                          unsigned char function_code,
                          unsigned char exception_code)
{
    // 长度 3 = Unit ID 1 字节 + 异常 PDU 2 字节。
    const unsigned char response[] = {
        header[0], header[1], 0x00, 0x00, 0x00, 0x03, header[6],
        (unsigned char)(function_code | 0x80), exception_code};

    return send_all(fd, response, sizeof response);
}

enum mode { NORMAL, ALARM, SILENT_ONCE };

static int send_fc03_response(int fd, const unsigned char header[7],
                              unsigned int start_address,
                              unsigned int quantity, enum mode mode)
{
    enum
    {
        REGISTER_COUNT = PUMP_REG_COUNT,
        RESPONSE_PREFIX_SIZE = 9
    };

    // 先检查寄存器数量，再检查地址范围。
    if (quantity == 0 || quantity > 125)
    {
        return send_exception(fd, header, 0x03, 0x03);
    }

    if (start_address >= REGISTER_COUNT ||
        quantity > REGISTER_COUNT - start_address)
    {
        return send_exception(fd, header, 0x03, 0x02);
    }

    // 第一次读偏移为 0。之后逐步升到 10，再逐步降回 0。
    static unsigned long read_count = 0;
    const unsigned int phase = (unsigned int)(read_count % 20);
    const unsigned int offset = phase <= 10 ? phase : 20 - phase;
    ++read_count;
    // 按进程累计有效读取次数。重连不会重复制造第 4 帧超时。
    if (mode == SILENT_ONCE && read_count == 4) {
        puts("silent-once: 第 4 次有效读取，保持连接但不回复");
        return 0;
    }

    unsigned int registers[REGISTER_COUNT] = {
        [PUMP_REG_TEMPERATURE] = 420 + offset,
        [PUMP_REG_PRESSURE] = 325 + offset,
        [PUMP_REG_RPM] = 1450 + offset,
        [PUMP_REG_STATUS] = PUMP_STATUS_RUNNING_MASK};

    // read_count 已经加 1，所以第一次有效读取时它等于 1。
    if (mode == ALARM && read_count >= 4 && read_count <= 8) {
        registers[PUMP_REG_TEMPERATURE] = 750;  // 原始值 750 对应 75.0 °C。

        if (read_count >= 6) {
            // 保留运行位，同时置位故障位。
            registers[PUMP_REG_STATUS] |= PUMP_STATUS_FAULT_MASK;
        }
    }

    unsigned int byte_count = 2 * quantity;
    // 依次填入事务 ID、协议 ID、长度、Unit ID、功能码和数据字节数。
    unsigned char response[RESPONSE_PREFIX_SIZE + 2 * REGISTER_COUNT] = {
        header[0], header[1], 0x00, 0x00,
        0x00, (unsigned char)(3 + byte_count), header[6],
        0x03, (unsigned char)byte_count};

    for (unsigned int i = 0; i < quantity; ++i)
    {
        unsigned int value = registers[start_address + i];
        size_t offset = RESPONSE_PREFIX_SIZE + 2 * i;

        // 先写高字节，再写低字节。
        response[offset] = (unsigned char)(value >> 8);
        response[offset + 1] = (unsigned char)(value & 0xFF);
    }
    return send_all(fd, response, RESPONSE_PREFIX_SIZE + byte_count);
}

static int handle_request(int client_fd, enum mode mode)
{
    unsigned char header[7];
    ssize_t received = recv_all(client_fd, header, sizeof header);

    if (received == 0)
    {
        return 1; // 结束当前连接的读请求循环。
    }

    int status = 1;

    if (received == -1)
    {
        perror("接收 MBAP 头");
    }
    else if (received < (ssize_t)sizeof header)
    {
        fprintf(stderr, "MBAP 头不完整，只收到 %zd 字节\n", received);
    }
    else
    {
        printf("收到 MBAP 头");
        for (size_t i = 0; i < sizeof header; ++i)
        {
            printf(" %02X", (unsigned int)header[i]);
        }
        putchar('\n');

        /* 长度字段按高字节在前存放，包含 Unit ID 和 PDU。 */
        size_t mbap_length = ((size_t)header[4] << 8) | header[5];
        unsigned char pdu[253];

        /* 至少要有 1 字节 Unit ID 和 1 字节功能码。 */
        if (header[2] != 0 || header[3] != 0)
        {
            fputs("MBAP 协议标识无效\n", stderr);
        }
        else if (mbap_length < 2 || mbap_length > sizeof pdu + 1)
        {
            fprintf(stderr, "MBAP 长度无效：%zu\n", mbap_length);
        }
        else
        {
            /* Unit ID 已随 MBAP 头读入，继续接收剩余的 PDU。 */
            size_t pdu_length = mbap_length - 1;
            ssize_t pdu_received = recv_all(client_fd, pdu, pdu_length);

            if (pdu_received == -1)
            {
                perror("接收 PDU");
            }
            else if (pdu_received < (ssize_t)pdu_length)
            {
                fprintf(stderr, "PDU 不完整，收到 %zd/%zu 字节\n",
                        pdu_received, pdu_length);
            }
            else
            {
                printf("收到 PDU");
                for (size_t i = 0; i < pdu_length; ++i)
                {
                    printf(" %02X", (unsigned int)pdu[i]);
                }
                putchar('\n');
                if (pdu[0] != 0x03)
                {
                    fprintf(stderr, "暂不支持功能码 0x%02X\n",
                            (unsigned int)pdu[0]);
                    status = send_exception(client_fd, header, pdu[0], 0x01);
                }
                else if (pdu_length != 5)
                {
                    fprintf(stderr, "FC03 请求应有 5 字节，实际收到 %zu 字节\n",
                            pdu_length);
                    status = send_exception(client_fd, header, 0x03, 0x03);
                }
                else
                {
                    unsigned int start_address = ((unsigned int)pdu[1] << 8) | pdu[2];
                    unsigned int quantity = ((unsigned int)pdu[3] << 8) | pdu[4];

                    printf("FC03 请求：起始地址=%u，寄存器数量=%u\n",
                           start_address, quantity);
                    status = send_fc03_response(client_fd, header, start_address, quantity, mode);
                }
            }
        }
    }
    return status;
}

int main(int argc, char *argv[])
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    // 不传参数时，默认按 normal 模式启动。
    const char *mode = "normal";

    if (argc != 1)
    {
        if (argc != 3 || strcmp(argv[1], "--mode") != 0)
        {
            fprintf(stderr, "用法：%s [--mode normal|alarm|silent-once]\n", argv[0]);
            return 2;
        }

        mode = argv[2];
        if (strcmp(mode, "normal") != 0 && strcmp(mode, "alarm") != 0 &&
            strcmp(mode, "silent-once") != 0)
        {
            fprintf(stderr, "未知工况：%s。可选 normal、alarm 或 silent-once。\n", mode);
            return 2;
        }
    }

    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd == -1)
    {
        perror("socket");
        return 1;
    }
    int reuse_addr = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR,
                   &reuse_addr, sizeof reuse_addr) == -1)
    {
        perror("setsockopt");
        close(listen_fd);
        return 1;
    }

    struct sockaddr_in server_addr = {0};
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    server_addr.sin_port = htons(1502);

    if (bind(listen_fd, (const struct sockaddr *)&server_addr,
             sizeof server_addr) == -1)
    {
        perror("bind");
        close(listen_fd);
        return 1;
    }

    if (listen(listen_fd, 4) == -1)
    {
        perror("listen");
        close(listen_fd);
        return 1;
    }

    printf("工况：%s，正在监听 127.0.0.1:1502，等待客户端连接\n", mode);

    const enum mode run_mode = strcmp(mode, "alarm") == 0 ? ALARM :
                               strcmp(mode, "silent-once") == 0 ? SILENT_ONCE : NORMAL;

    for (;;)
    {
        int client_fd = accept(listen_fd, NULL, NULL);
        if (client_fd == -1)
        {
            if (errno == EINTR)
            {
                continue;
            }
            perror("accept");
            close(listen_fd);
            return 1;
        }

        printf("已接收连接，listen_fd = %d，client_fd = %d\n",
               listen_fd, client_fd);

        // 请求处理中的错误已有日志，结束本次连接后继续接客。
        while (handle_request(client_fd, run_mode) == 0)
        {
            // 已应答一帧，继续读取同一连接的下一帧。
        }

        close(client_fd);
    }
}
