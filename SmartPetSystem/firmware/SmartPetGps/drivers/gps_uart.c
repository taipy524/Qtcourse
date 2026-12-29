/*
 * GPS UART2 bounded receive path for BearPi-HM Nano 2 (WS63 SDK).
 *
 * SDK facts verified from the target SDK:
 *   - uapi_uart_init() takes a static RX buffer; the SDK stores its pointer.
 *   - uapi_uart_register_rx_callback() delivers blocks in interrupt context;
 *     the callback buffer is released immediately after the callback returns.
 *   - uapi_uart_register_rx_callback signature:
 *       errcode_t uapi_uart_register_rx_callback(uart_bus_t bus,
 *           uart_rx_condition_t condition, uint32_t size,
 *           uart_rx_callback_t callback);
 *     where uart_rx_callback_t is
 *       void (*)(const void *buffer, uint16_t length, bool error).
 *   - uapi_uart_read() ignores its timeout and is not used here.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "pinctrl.h"
#include "uart.h"

#include "gps_uart.h"

#if (GPS_UART_RING_BUFFER_SIZE < 2)
#error "GPS_UART_RING_BUFFER_SIZE must be at least 2"
#endif

#if (GPS_UART_HW_RX_BUFFER_SIZE < 1)
#error "GPS_UART_HW_RX_BUFFER_SIZE must be at least 1"
#endif

#if (GPS_UART_RX_TRIGGER_SIZE < 1)
#error "GPS_UART_RX_TRIGGER_SIZE must be at least 1"
#endif

#define GPS_UART_BUS_ID ((uart_bus_t)GPS_UART_BUS)

/* SDK keeps this pointer for the lifetime of UART2; must be static storage. */
static uint8_t g_uart_hw_rx_buffer[GPS_UART_HW_RX_BUFFER_SIZE];

/*
 * SPSC ring buffer between the SDK RX interrupt (producer, head) and the GPS
 * parsing task (consumer, tail). Monotonic 32-bit counters make full/empty
 * checks wrap-safe and avoid modulo on the indices except for array access.
 */
static uint8_t g_uart_ring[GPS_UART_RING_BUFFER_SIZE];
static volatile uint32_t g_ring_head;
static volatile uint32_t g_ring_tail;

static volatile uint32_t g_rx_callbacks;
static volatile uint32_t g_rx_bytes;
static volatile uint32_t g_enqueued_bytes;
static volatile uint32_t g_dropped_bytes;
static volatile uint32_t g_overflow_events;
static volatile uint32_t g_line_error_callbacks;
static volatile uint32_t g_line_error_dropped_bytes;

static bool g_uart_initialized;
static GpsUartStatus g_uart_status = GPS_UART_ERR_NOT_INITIALIZED;

static void gps_uart_reset_counters_and_ring(void)
{
    g_ring_head = 0U;
    g_ring_tail = 0U;
    g_rx_callbacks = 0U;
    g_rx_bytes = 0U;
    g_enqueued_bytes = 0U;
    g_dropped_bytes = 0U;
    g_overflow_events = 0U;
    g_line_error_callbacks = 0U;
    g_line_error_dropped_bytes = 0U;
}

static const char *gps_uart_errcode_name(errcode_t code)
{
    switch (code) {
    case ERRCODE_SUCC:
        return "ERRCODE_SUCC";
    case ERRCODE_INVALID_PARAM:
        return "ERRCODE_INVALID_PARAM";
    case ERRCODE_UART_INIT_TRX_STATE_FAIL:
        return "ERRCODE_UART_INIT_TRX_STATE_FAIL";
    case ERRCODE_NOT_SUPPORT:
        return "ERRCODE_NOT_SUPPORT";
    default:
        return "OTHER";
    }
}

/*
 * SDK RX callback context: interrupt context, bounded, no logging/allocation/
 * parsing/blocking. Corrupted line-error blocks are discarded; normal blocks
 * copy as many bytes as fit and count any tail bytes dropped on ring-full.
 */
static void gps_uart_rx_isr(const void *buffer, uint16_t length, bool error)
{
    uint32_t head;
    uint32_t tail;
    uint32_t used;
    uint32_t free_bytes;
    uint32_t copy_bytes;
    const uint8_t *src;
    uint32_t i;

    g_rx_callbacks++;

    if (error) {
        g_line_error_callbacks++;
        g_line_error_dropped_bytes += (uint32_t)length;
        return;
    }

    if (buffer == NULL || length == 0U) {
        return;
    }

    src = (const uint8_t *)buffer;
    g_rx_bytes += (uint32_t)length;

    head = g_ring_head;
    tail = g_ring_tail;
    used = head - tail;
    if (used >= (uint32_t)GPS_UART_RING_BUFFER_SIZE) {
        free_bytes = 0U;
    } else {
        free_bytes = (uint32_t)GPS_UART_RING_BUFFER_SIZE - used;
    }

    copy_bytes = (uint32_t)length;
    if (copy_bytes > free_bytes) {
        copy_bytes = free_bytes;
    }

    for (i = 0U; i < copy_bytes; i++) {
        g_uart_ring[(head + i) % (uint32_t)GPS_UART_RING_BUFFER_SIZE] = src[i];
    }

    if (copy_bytes > 0U) {
        g_ring_head = head + copy_bytes;
        g_enqueued_bytes += copy_bytes;
    }

    if (copy_bytes < (uint32_t)length) {
        uint32_t lost = (uint32_t)length - copy_bytes;

        g_dropped_bytes += lost;
        g_overflow_events++;
    }
}

GpsUartStatus gps_uart_init(void)
{
    uart_attr_t attr;
    uart_pin_config_t pins;
    uart_buffer_config_t buffer_config;
    errcode_t ret;

    if (g_uart_initialized) {
        return GPS_UART_ERR_ALREADY_INITIALIZED;
    }

    gps_uart_reset_counters_and_ring();

    memset(&attr, 0, sizeof(attr));
    attr.baud_rate = GPS_UART_BAUD_RATE;
    attr.data_bits = UART_DATA_BIT_8;
    attr.stop_bits = UART_STOP_BIT_1;
    attr.parity = UART_PARITY_NONE;
    attr.flow_ctrl = UART_FLOW_CTRL_NONE;

    memset(&pins, 0, sizeof(pins));
    pins.tx_pin = S_MGPIO8;
    pins.rx_pin = S_MGPIO7;
    pins.cts_pin = PIN_NONE;
    pins.rts_pin = PIN_NONE;

    memset(&buffer_config, 0, sizeof(buffer_config));
    buffer_config.rx_buffer = g_uart_hw_rx_buffer;
    buffer_config.rx_buffer_size = sizeof(g_uart_hw_rx_buffer);

    ret = uapi_uart_init(GPS_UART_BUS_ID, &pins, &attr, NULL, &buffer_config);
    if (ret != ERRCODE_SUCC) {
        g_uart_status = GPS_UART_ERR_INIT_FAILED;
        printf("[GPS][ERROR] uart%d init failed: ret=0x%08lX (%s)\r\n",
               (int)GPS_UART_BUS, (unsigned long)ret, gps_uart_errcode_name(ret));
        return g_uart_status;
    }

    /* Clear any stale callback state from an earlier owner before registering. */
    uapi_uart_unregister_rx_callback(GPS_UART_BUS_ID);
    ret = uapi_uart_register_rx_callback(
        GPS_UART_BUS_ID,
        UART_RX_CONDITION_FULL_OR_SUFFICIENT_DATA_OR_IDLE,
        (uint32_t)GPS_UART_RX_TRIGGER_SIZE,
        gps_uart_rx_isr);
    if (ret != ERRCODE_SUCC) {
        g_uart_status = GPS_UART_ERR_CALLBACK_FAILED;
        printf("[GPS][ERROR] uart%d RX callback register failed: ret=0x%08lX (%s)\r\n",
               (int)GPS_UART_BUS, (unsigned long)ret, gps_uart_errcode_name(ret));
        uapi_uart_unregister_rx_callback(GPS_UART_BUS_ID);
        (void)uapi_uart_deinit(GPS_UART_BUS_ID);
        return g_uart_status;
    }

    g_uart_initialized = true;
    g_uart_status = GPS_UART_OK;
    return GPS_UART_OK;
}

GpsUartStatus gps_uart_deinit(void)
{
    errcode_t ret;

    if (!g_uart_initialized) {
        g_uart_status = GPS_UART_ERR_NOT_INITIALIZED;
        return g_uart_status;
    }

    uapi_uart_unregister_rx_callback(GPS_UART_BUS_ID);
    ret = uapi_uart_deinit(GPS_UART_BUS_ID);
    g_uart_initialized = false;

    if (ret != ERRCODE_SUCC) {
        g_uart_status = GPS_UART_ERR_DEINIT_FAILED;
        printf("[GPS][ERROR] uart%d deinit failed: ret=0x%08lX (%s)\r\n",
               (int)GPS_UART_BUS, (unsigned long)ret, gps_uart_errcode_name(ret));
        return g_uart_status;
    }

    g_uart_status = GPS_UART_OK;
    return GPS_UART_OK;
}

bool gps_uart_is_initialized(void)
{
    return g_uart_initialized;
}

GpsUartStatus gps_uart_get_status(void)
{
    return g_uart_status;
}

const char *gps_uart_status_name(GpsUartStatus status)
{
    switch (status) {
    case GPS_UART_OK:
        return "ok";
    case GPS_UART_ERR_NOT_INITIALIZED:
        return "not_initialized";
    case GPS_UART_ERR_ALREADY_INITIALIZED:
        return "already_initialized";
    case GPS_UART_ERR_INVALID_ARGUMENT:
        return "invalid_argument";
    case GPS_UART_ERR_INIT_FAILED:
        return "init_failed";
    case GPS_UART_ERR_CALLBACK_FAILED:
        return "callback_failed";
    case GPS_UART_ERR_DEINIT_FAILED:
        return "deinit_failed";
    default:
        return "unknown";
    }
}

size_t gps_uart_read(uint8_t *buffer, size_t max_len)
{
    uint32_t head;
    uint32_t tail;
    uint32_t available;
    uint32_t copy_bytes;
    uint32_t i;

    if (buffer == NULL || max_len == 0U) {
        return 0U;
    }

    head = g_ring_head;
    tail = g_ring_tail;
    available = head - tail;
    if (available == 0U) {
        return 0U;
    }

    copy_bytes = available;
    if ((size_t)copy_bytes > max_len) {
        copy_bytes = (uint32_t)max_len;
    }

    for (i = 0U; i < copy_bytes; i++) {
        buffer[i] = g_uart_ring[(tail + i) % (uint32_t)GPS_UART_RING_BUFFER_SIZE];
    }

    g_ring_tail = tail + copy_bytes;
    return (size_t)copy_bytes;
}

size_t gps_uart_available(void)
{
    uint32_t head = g_ring_head;
    uint32_t tail = g_ring_tail;

    return (size_t)(head - tail);
}

void gps_uart_get_stats(GpsUartStats *out_stats)
{
    if (out_stats == NULL) {
        return;
    }

    memset(out_stats, 0, sizeof(*out_stats));
    out_stats->rx_callbacks = g_rx_callbacks;
    out_stats->rx_bytes = g_rx_bytes;
    out_stats->enqueued_bytes = g_enqueued_bytes;
    out_stats->dropped_bytes = g_dropped_bytes;
    out_stats->overflow_events = g_overflow_events;
    out_stats->line_error_callbacks = g_line_error_callbacks;
    out_stats->line_error_dropped_bytes = g_line_error_dropped_bytes;
    out_stats->buffered_bytes = (uint32_t)(g_ring_head - g_ring_tail);
}
