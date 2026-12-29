#ifndef SMARTPET_TCP_H
#define SMARTPET_TCP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Blocking IPv4 TCP client connect; returns fd >= 0 or -1. */
int sp_tcp_connect(const char *host, uint16_t port);

/* Non-blocking-polls with a short bounded send timeout; 0 ok, -1 error. */
int sp_tcp_send(int fd, const char *data, size_t len, uint32_t timeoutMs);

/* Returns >0 bytes read, 0 when no data is ready, -1 on close/error. */
int sp_tcp_recv(int fd, char *buffer, size_t capacity);

void sp_tcp_close(int fd);

#ifdef __cplusplus
}
#endif

#endif /* SMARTPET_TCP_H */
