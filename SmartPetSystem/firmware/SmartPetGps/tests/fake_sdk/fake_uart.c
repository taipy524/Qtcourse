/*
 * Host-test fake UART driver. It mirrors only the calls made by gps_uart.c;
 * no real SDK/hardware is involved.
 */

#include <stddef.h>
#include <string.h>

#include "fake_uart.h"

static uart_rx_callback_t g_callback;
static uart_attr_t g_last_attr;
static uart_pin_config_t g_last_pins;
static size_t g_last_buffer_size;
static uart_rx_condition_t g_last_condition;
static uint32_t g_last_trigger_size;
static int g_init_calls;
static int g_register_calls;
static int g_unregister_calls;
static int g_deinit_calls;
static bool g_inited;
static errcode_t g_init_result;
static errcode_t g_register_result;
static errcode_t g_deinit_result;

void fake_uart_reset(void)
{
    memset(&g_last_attr, 0, sizeof(g_last_attr));
    memset(&g_last_pins, 0, sizeof(g_last_pins));
    g_callback = NULL;
    g_last_buffer_size = 0U;
    g_last_condition = UART_RX_CONDITION_FULL_OR_IDLE;
    g_last_trigger_size = 0U;
    g_init_calls = 0;
    g_register_calls = 0;
    g_unregister_calls = 0;
    g_deinit_calls = 0;
    g_inited = false;
    g_init_result = ERRCODE_SUCC;
    g_register_result = ERRCODE_SUCC;
    g_deinit_result = ERRCODE_SUCC;
}

void fake_uart_set_init_result(errcode_t result)
{
    g_init_result = result;
}

void fake_uart_set_register_result(errcode_t result)
{
    g_register_result = result;
}

void fake_uart_set_deinit_result(errcode_t result)
{
    g_deinit_result = result;
}

int fake_uart_init_calls(void)
{
    return g_init_calls;
}

int fake_uart_register_calls(void)
{
    return g_register_calls;
}

int fake_uart_unregister_calls(void)
{
    return g_unregister_calls;
}

int fake_uart_deinit_calls(void)
{
    return g_deinit_calls;
}

bool fake_uart_is_inited(void)
{
    return g_inited;
}

uart_rx_callback_t fake_uart_get_callback(void)
{
    return g_callback;
}

const uart_attr_t *fake_uart_last_attr(void)
{
    return &g_last_attr;
}

const uart_pin_config_t *fake_uart_last_pins(void)
{
    return &g_last_pins;
}

size_t fake_uart_last_buffer_size(void)
{
    return g_last_buffer_size;
}

uart_rx_condition_t fake_uart_last_condition(void)
{
    return g_last_condition;
}

uint32_t fake_uart_last_trigger_size(void)
{
    return g_last_trigger_size;
}

errcode_t uapi_uart_init(uart_bus_t bus, const uart_pin_config_t *pins,
                         const uart_attr_t *attr,
                         const uart_extra_attr_t *extra_attr,
                         uart_buffer_config_t *uart_buffer_config)
{
    (void)bus;
    (void)extra_attr;
    g_init_calls++;
    if (pins != NULL) {
        g_last_pins = *pins;
    }
    if (attr != NULL) {
        g_last_attr = *attr;
    }
    if (uart_buffer_config != NULL) {
        g_last_buffer_size = uart_buffer_config->rx_buffer_size;
    }
    if (g_init_result == ERRCODE_SUCC) {
        g_inited = true;
    }
    return g_init_result;
}

errcode_t uapi_uart_deinit(uart_bus_t bus)
{
    (void)bus;
    g_deinit_calls++;
    if (g_deinit_result == ERRCODE_SUCC) {
        g_inited = false;
    }
    return g_deinit_result;
}

errcode_t uapi_uart_register_rx_callback(uart_bus_t bus,
                                         uart_rx_condition_t condition,
                                         uint32_t size,
                                         uart_rx_callback_t callback)
{
    (void)bus;
    g_register_calls++;
    g_last_condition = condition;
    g_last_trigger_size = size;
    if (g_register_result == ERRCODE_SUCC) {
        g_callback = callback;
    }
    return g_register_result;
}

void uapi_uart_unregister_rx_callback(uart_bus_t bus)
{
    (void)bus;
    g_unregister_calls++;
    g_callback = NULL;
}

int fake_uart_emit(const void *data, uint16_t length, bool error)
{
    if (g_callback == NULL) {
        return 0;
    }
    g_callback(data, length, error);
    return 1;
}
