/*
 * lwIP TCP client transport for SmartPet firmware.
 * Non-blocking receive and bounded non-blocking sends keep the network task
 * responsive to link loss and heartbeats.
 */

#include "smartpet_tcp.h"

#include <errno.h>
#include <string.h>

#include "cmsis_os2.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"

static uint32_t sp_tcp_now_ms(void)
{
    uint32_t freq = osKernelGetTickFreq();
    uint32_t ticks = osKernelGetTickCount();

    if (freq == 0u) {
        freq = 100u;
    }
    return (uint32_t)(((uint64_t)ticks * 1000u) / (uint64_t)freq);
}

static void sp_tcp_sleep_ms(uint32_t ms)
{
    uint32_t freq = osKernelGetTickFreq();
    uint32_t ticks;

    if (freq == 0u) {
        freq = 100u;
    }
    ticks = (uint32_t)(((uint64_t)ms * (uint64_t)freq + 999u) / 1000u);
    if (ticks == 0u) {
        ticks = 1u;
    }
    (void)osDelay(ticks);
}

static int sp_tcp_would_block(void)
{
    return errno == EAGAIN || errno == EWOULDBLOCK;
}

int sp_tcp_connect(const char *host, uint16_t port)
{
    int fd;
    int ret;
    struct sockaddr_in address;

    if (host == NULL || host[0] == '\0' || port == 0u) {
        return -1;
    }
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    if (inet_pton(AF_INET, host, &address.sin_addr) != 1) {
        return -1;
    }

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        return -1;
    }
    ret = connect(fd, (struct sockaddr *)&address, sizeof(address));
    if (ret != 0) {
        closesocket(fd);
        return -1;
    }
    return fd;
}

int sp_tcp_send(int fd, const char *data, size_t len, uint32_t timeoutMs)
{
    size_t sent = 0;
    uint32_t start = sp_tcp_now_ms();

    if (fd < 0 || data == NULL || len == 0u) {
        return -1;
    }
    while (sent < len) {
        int n = (int)send(fd, data + sent, len - sent, MSG_DONTWAIT);
        if (n > 0) {
            sent += (size_t)n;
            continue;
        }
        if (n < 0 && sp_tcp_would_block()) {
            if ((uint32_t)(sp_tcp_now_ms() - start) >= timeoutMs) {
                return -1;
            }
            sp_tcp_sleep_ms(10u);
            continue;
        }
        return -1;
    }
    return 0;
}

int sp_tcp_recv(int fd, char *buffer, size_t capacity)
{
    int n;

    if (fd < 0 || buffer == NULL || capacity == 0u) {
        return -1;
    }
    n = (int)recv(fd, buffer, capacity, MSG_DONTWAIT);
    if (n > 0) {
        return n;
    }
    if (n == 0) {
        return -1; /* peer closed */
    }
    if (sp_tcp_would_block()) {
        return 0;
    }
    return -1;
}

void sp_tcp_close(int fd)
{
    if (fd >= 0) {
        (void)closesocket(fd);
    }
}
