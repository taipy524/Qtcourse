/*
 * Onboard button driver: GPIO3, active low, pull-up, debounce,
 * real tick based short/long classification with one event per press.
 */

#include "button_driver.h"

#include "cmsis_os2.h"
#include "iot_errno.h"
#include "iot_gpio.h"
#include "iot_gpio_ex.h"

#define SP_BUTTON_GPIO        3
#define SP_BUTTON_POLL_MS     10
#define SP_DEBOUNCE_COUNT     3
#define SP_LONG_PRESS_MS      1500

static int g_ready = 0;
static int g_candidate = 1;
static int g_candidateCount = 0;
static int g_confirmed = 1;
static uint32_t g_pressStartMs = 0;
static int g_longFired = 0;

static uint32_t sp_tick_ms(void)
{
    uint32_t freq = osKernelGetTickFreq();
    uint32_t ticks = osKernelGetTickCount();

    if (freq == 0) {
        freq = 100;
    }
    return (uint32_t)(((uint64_t)ticks * 1000u) / (uint64_t)freq);
}

SpHwStatus sp_button_init(void)
{
    if (g_ready) {
        return SP_HW_OK;
    }

    if (IoTGpioInit(SP_BUTTON_GPIO) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioSetFunc(SP_BUTTON_GPIO, IOT_GPIO_FUNC_GPIO_3_GPIO) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioSetDir(SP_BUTTON_GPIO, IOT_GPIO_DIR_IN) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioSetPull(SP_BUTTON_GPIO, IOT_GPIO_PULL_UP) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }

    g_candidate = 1;
    g_candidateCount = 0;
    g_confirmed = 1;
    g_pressStartMs = 0;
    g_longFired = 0;
    g_ready = 1;
    return SP_HW_OK;
}

SpButtonEvent sp_button_poll(void)
{
    IotGpioValue value = IOT_GPIO_VALUE1;
    int raw;
    uint32_t nowMs;
    SpButtonEvent event = SP_BUTTON_NONE;

    if (!g_ready) {
        return SP_BUTTON_NONE;
    }
    if (IoTGpioGetInputVal(SP_BUTTON_GPIO, &value) != IOT_SUCCESS) {
        return SP_BUTTON_NONE;
    }
    nowMs = sp_tick_ms();
    raw = (value == IOT_GPIO_VALUE0) ? 0 : 1; /* low = pressed */

    if (raw == g_candidate) {
        if (g_candidateCount < SP_DEBOUNCE_COUNT) {
            g_candidateCount++;
        }
    } else {
        g_candidate = raw;
        g_candidateCount = 1;
    }

    if (g_candidateCount >= SP_DEBOUNCE_COUNT && g_confirmed != g_candidate) {
        g_confirmed = g_candidate;
        if (g_confirmed == 0) {
            g_pressStartMs = nowMs;
            g_longFired = 0;
        } else {
            /* Release: emit SHORT only if LONG was not already emitted. */
            if (!g_longFired) {
                event = SP_BUTTON_SHORT;
            }
            g_pressStartMs = 0;
        }
    }

    if (g_confirmed == 0) {
        uint32_t heldMs = nowMs - g_pressStartMs;
        if (heldMs >= SP_LONG_PRESS_MS && !g_longFired) {
            g_longFired = 1;
            event = SP_BUTTON_LONG;
        }
    }

    return event;
}
