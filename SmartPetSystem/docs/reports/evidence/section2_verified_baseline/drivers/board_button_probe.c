/*
 * BearPi-HM Nano 2 onboard button probe: GPIO3, active low, pull-up,
 * 10 ms poll, 3-sample debounce, short/long press classification.
 */

#include <stdint.h>
#include <unistd.h>

#include "iot_errno.h"
#include "iot_gpio.h"
#include "iot_gpio_ex.h"
#include "smartpet_hw_check.h"

#define SP_BUTTON_GPIO        3
#define SP_BUTTON_POLL_MS     10
#define SP_DEBOUNCE_COUNT     3
#define SP_LONG_PRESS_MS      1500

static int g_button_ready = 0;
static int g_candidate = 1;
static int g_candidate_count = 0;
static int g_confirmed = 1;
static uint32_t g_pressed_ms = 0;
static int g_long_fired = 0;

SpHwStatus sp_button_init(void)
{
    if (g_button_ready) {
        return SP_HW_OK;
    }

    IoTGpioInit(SP_BUTTON_GPIO);
    IoTGpioSetFunc(SP_BUTTON_GPIO, IOT_GPIO_FUNC_GPIO_3_GPIO);
    IoTGpioSetDir(SP_BUTTON_GPIO, IOT_GPIO_DIR_IN);
    IoTGpioSetPull(SP_BUTTON_GPIO, IOT_GPIO_PULL_UP);

    g_candidate = 1;
    g_candidate_count = 0;
    g_confirmed = 1;
    g_pressed_ms = 0;
    g_long_fired = 0;
    g_button_ready = 1;
    return SP_HW_OK;
}

SpButtonEvent sp_button_poll(void)
{
    IotGpioValue value = IOT_GPIO_VALUE1;
    int raw;
    SpButtonEvent event = SP_BUTTON_NONE;

    if (!g_button_ready) {
        return SP_BUTTON_NONE;
    }
    if (IoTGpioGetInputVal(SP_BUTTON_GPIO, &value) != IOT_SUCCESS) {
        return SP_BUTTON_NONE;
    }

    raw = (value == IOT_GPIO_VALUE0) ? 0 : 1; /* low = pressed */

    if (raw == g_candidate) {
        if (g_candidate_count < SP_DEBOUNCE_COUNT) {
            g_candidate_count++;
        }
    } else {
        g_candidate = raw;
        g_candidate_count = 1;
    }

    if (g_candidate_count >= SP_DEBOUNCE_COUNT && g_confirmed != g_candidate) {
        g_confirmed = g_candidate;
        if (g_confirmed == 0) {
            g_pressed_ms = 0;
            g_long_fired = 0;
        } else {
            if (!g_long_fired) {
                event = SP_BUTTON_SHORT;
            }
            g_pressed_ms = 0;
        }
    }

    if (g_confirmed == 0) {
        g_pressed_ms += SP_BUTTON_POLL_MS;
        if (g_pressed_ms >= SP_LONG_PRESS_MS && !g_long_fired) {
            g_long_fired = 1;
            event = SP_BUTTON_LONG;
        }
    }

    return event;
}
