/*
 * E53_IA1 motor driver: GPIO11, active high.
 * Kept as a short-pulse capability in stage 2/3; no ventilation claim.
 */

#include "motor_driver.h"

#include <stddef.h>

#include "iot_errno.h"
#include "iot_gpio.h"
#include "iot_gpio_ex.h"

#define SP_MOTOR_GPIO 11

static int g_ready = 0;

SpHwStatus sp_motor_init(void)
{
    if (g_ready) {
        return SP_HW_OK;
    }
    if (IoTGpioInit(SP_MOTOR_GPIO) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioSetFunc(SP_MOTOR_GPIO, IOT_GPIO_FUNC_GPIO_11_GPIO) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioSetDir(SP_MOTOR_GPIO, IOT_GPIO_DIR_OUT) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioSetOutputVal(SP_MOTOR_GPIO, IOT_GPIO_VALUE0) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    g_ready = 1;
    return SP_HW_OK;
}

SpHwStatus sp_motor_set(int on)
{
    IotGpioValue readback = IOT_GPIO_VALUE0;

    if (!g_ready) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioSetOutputVal(SP_MOTOR_GPIO, on ? IOT_GPIO_VALUE1 : IOT_GPIO_VALUE0) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioGetOutputVal(SP_MOTOR_GPIO, &readback) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if ((readback == IOT_GPIO_VALUE1) != (on != 0)) {
        return SP_HW_ERR_GPIO;
    }
    return SP_HW_OK;
}

SpHwStatus sp_motor_get(int *on)
{
    IotGpioValue readback = IOT_GPIO_VALUE0;

    if (on == NULL || !g_ready) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioGetOutputVal(SP_MOTOR_GPIO, &readback) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    *on = (readback == IOT_GPIO_VALUE1);
    return SP_HW_OK;
}
