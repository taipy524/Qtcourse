#ifndef FAKE_UART_HELPERS_H
#define FAKE_UART_HELPERS_H

#include "uart.h"

#ifdef __cplusplus
extern "C" {
#endif

void fake_uart_reset(void);
void fake_uart_set_init_result(errcode_t result);
void fake_uart_set_register_result(errcode_t result);
void fake_uart_set_deinit_result(errcode_t result);

int fake_uart_init_calls(void);
int fake_uart_register_calls(void);
int fake_uart_unregister_calls(void);
int fake_uart_deinit_calls(void);
bool fake_uart_is_inited(void);
uart_rx_callback_t fake_uart_get_callback(void);
const uart_attr_t *fake_uart_last_attr(void);
const uart_pin_config_t *fake_uart_last_pins(void);
size_t fake_uart_last_buffer_size(void);
uart_rx_condition_t fake_uart_last_condition(void);
uint32_t fake_uart_last_trigger_size(void);

/* Deliver an SDK-style RX callback block. Returns 0 if no callback is set. */
int fake_uart_emit(const void *data, uint16_t length, bool error);

#ifdef __cplusplus
}
#endif

#endif /* FAKE_UART_HELPERS_H */
