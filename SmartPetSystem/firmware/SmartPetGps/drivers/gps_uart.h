#ifndef GPS_UART_H
#define GPS_UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(__has_include)
# if __has_include("gps_config.h")
#  include "gps_config.h"
# else
#  include "gps_config.example.h"
# endif
#else
# include "gps_config.example.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

/*
 * GPS UART2 bounded receive module.
 *
 * The only hardware entry points are uapi_uart_init(),
 * uapi_uart_unregister_rx_callback(), uapi_uart_register_rx_callback(),
 * uapi_uart_deinit() and the SDK RX callback registered here. This module
 * never calls uapi_uart_read(), IoTUartRead() or E53ST1ReadData().
 */

typedef enum {
    GPS_UART_OK = 0,
    GPS_UART_ERR_NOT_INITIALIZED = 1,
    GPS_UART_ERR_ALREADY_INITIALIZED = 2,
    GPS_UART_ERR_INVALID_ARGUMENT = 3,
    GPS_UART_ERR_INIT_FAILED = 4,
    GPS_UART_ERR_CALLBACK_FAILED = 5,
    GPS_UART_ERR_DEINIT_FAILED = 6
} GpsUartStatus;

typedef struct {
    uint32_t rx_callbacks;            /* All RX callback invocations. */
    uint32_t rx_bytes;                /* Non-error callback bytes presented. */
    uint32_t enqueued_bytes;          /* Bytes actually copied into ring. */
    uint32_t dropped_bytes;           /* Bytes dropped because ring was full. */
    uint32_t overflow_events;         /* Callbacks that lost at least one byte. */
    uint32_t line_error_callbacks;    /* Callbacks with error == true. */
    uint32_t line_error_dropped_bytes;/* Bytes discarded from error blocks. */
    uint32_t buffered_bytes;          /* Current ring occupancy snapshot. */
} GpsUartStats;

/*
 * Initialize UART2 (9600 8N1, UART_BUS_2) and register the bounded RX callback.
 * On any error this returns a non-OK status, logs [GPS][ERROR] once in task
 * context, leaves the module uninitialized and does not leave a callback set.
 * Must be called from task context, not from an ISR.
 */
GpsUartStatus gps_uart_init(void);

/*
 * Unregister the RX callback and deinitialize UART2. Does not touch GPIO11,
 * I2C, lights, motor, button or any other environment-board resource.
 */
GpsUartStatus gps_uart_deinit(void);

bool gps_uart_is_initialized(void);
GpsUartStatus gps_uart_get_status(void);
const char *gps_uart_status_name(GpsUartStatus status);

/* Non-blocking bounded read. Returns 0 immediately when no byte is buffered. */
size_t gps_uart_read(uint8_t *buffer, size_t max_len);

/* Non-blocking ring occupancy query. */
size_t gps_uart_available(void);

/* Copy a diagnostic snapshot of RX/overflow/error counters. */
void gps_uart_get_stats(GpsUartStats *out_stats);

#ifdef __cplusplus
}
#endif

#endif /* GPS_UART_H */
