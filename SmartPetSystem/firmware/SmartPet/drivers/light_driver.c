/*
 * E53_IA1 fill light driver: GPIO9, active high.
 */

#include "light_driver.h"

#include <stddef.h>

#include "iot_errno.h"
#include "iot_gpio.h"
#include "iot_gpio_ex.h"

#define SP_LIGHT_GPIO 9

static int g_ready = 0;

SpHwStatus sp_light_init(void)
{
    if (g_ready) {
        return SP_HW_OK;
    }
    if (IoTGpioInit(SP_LIGHT_GPIO) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioSetFunc(SP_LIGHT_GPIO, IOT_GPIO_FUNC_GPIO_9_GPIO) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioSetDir(SP_LIGHT_GPIO, IOT_GPIO_DIR_OUT) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioSetOutputVal(SP_LIGHT_GPIO, IOT_GPIO_VALUE0) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    g_ready = 1;
    return SP_HW_OK;
}

SpHwStatus sp_light_set(int on)
{
    IotGpioValue readback = IOT_GPIO_VALUE0;

    if (!g_ready) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioSetOutputVal(SP_LIGHT_GPIO, on ? IOT_GPIO_VALUE1 : IOT_GPIO_VALUE0) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioGetOutputVal(SP_LIGHT_GPIO, &readback) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if ((readback == IOT_GPIO_VALUE1) != (on != 0)) {
        return SP_HW_ERR_GPIO;
    }
    return SP_HW_OK;
}

SpHwStatus sp_light_get(int *on)
{
    IotGpioValue readback = IOT_GPIO_VALUE0;

    if (on == NULL || !g_ready) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioGetOutputVal(SP_LIGHT_GPIO, &readback) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    *on = (readback == IOT_GPIO_VALUE1);
    return SP_HW_OK;
}
