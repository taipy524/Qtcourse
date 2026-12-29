#ifndef FAKE_UART_H
#define FAKE_UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "pinctrl.h"

/*
 * Host-test fake mirroring the declarations in the WS63 SDK include/driver/
 * uart.h and hal_uart.h used by gps_uart.c. This is NOT the target SDK and is
 * only compiled into host tests through -I tests/fake_sdk.
 */
typedef uint32_t errcode_t;

#define ERRCODE_SUCC 0UL
#define ERRCODE_FAIL 0xFFFFFFFFUL
#define ERRCODE_INVALID_PARAM 0x80000001UL
#define ERRCODE_NOT_SUPPORT 0x80000002UL
#define ERRCODE_UART_INIT_TRX_STATE_FAIL 0x80001044UL

typedef enum {
    UART_BUS_0 = 0,
    UART_BUS_1 = 1,
    UART_BUS_2 = 2,
    UART_BUS_NONE = 3
} uart_bus_t;

typedef struct {
    int tx_pin;
    int rx_pin;
    int cts_pin;
    int rts_pin;
} uart_pin_config_t;

typedef enum {
    UART_DATA_BIT_5 = 0,
    UART_DATA_BIT_6,
    UART_DATA_BIT_7,
    UART_DATA_BIT_8
} uart_data_bit_t;

typedef enum {
    UART_PARITY_NONE = 0,
    UART_PARITY_ODD,
    UART_PARITY_EVEN
} uart_parity_t;

typedef enum {
    UART_STOP_BIT_1 = 0,
    UART_STOP_BIT_2
} uart_stop_bit_t;

typedef enum {
    UART_FLOW_CTRL_NONE = 0,
    UART_FLOW_CTS = 1,
    UART_FLOW_RTS = 2,
    UART_FLOW_CTRL_RTS_CTS = 3
} uart_flow_ctrl_t;

typedef struct {
    uint32_t baud_rate;
    uint8_t data_bits;
    uint8_t stop_bits;
    uint8_t parity;
    uint8_t flow_ctrl;
} uart_attr_t;

typedef struct {
    bool tx_dma_enable;
    uint8_t tx_int_threshold;
    bool rx_dma_enable;
    uint8_t rx_int_threshold;
} uart_extra_attr_t;

typedef struct {
    void *rx_buffer;
    size_t rx_buffer_size;
} uart_buffer_config_t;

typedef enum {
    UART_RX_CONDITION_FULL_OR_IDLE = 5,
    UART_RX_CONDITION_FULL_OR_SUFFICIENT_DATA = 6,
    UART_RX_CONDITION_FULL_OR_SUFFICIENT_DATA_OR_IDLE = 7
} uart_rx_condition_t;

typedef void (*uart_rx_callback_t)(const void *buffer, uint16_t length,
                                   bool error);

errcode_t uapi_uart_init(uart_bus_t bus, const uart_pin_config_t *pins,
                         const uart_attr_t *attr,
                         const uart_extra_attr_t *extra_attr,
                         uart_buffer_config_t *uart_buffer_config);
errcode_t uapi_uart_deinit(uart_bus_t bus);
errcode_t uapi_uart_register_rx_callback(uart_bus_t bus,
                                         uart_rx_condition_t condition,
                                         uint32_t size,
                                         uart_rx_callback_t callback);
void uapi_uart_unregister_rx_callback(uart_bus_t bus);

#endif /* FAKE_UART_H */
