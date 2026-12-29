/*
 * Device service layer: owns hardware state and delegates to drivers.
 */

#include "device_service.h"

#include <stddef.h>

#include "bh1750_driver.h"
#include "button_driver.h"
#include "cmsis_os2.h"
#include "i2c_bus.h"
#include "light_driver.h"
#include "motor_driver.h"
#include "sht30_driver.h"

static SpDeviceState g_state;
static osMutexId_t g_initMutex = NULL;

SpHwStatus sp_device_init_guard_init(void)
{
    if (g_initMutex != NULL) {
        return SP_HW_OK;
    }
    g_initMutex = osMutexNew(NULL);
    if (g_initMutex == NULL) {
        return SP_HW_ERR_INIT_SYNC;
    }
    return SP_HW_OK;
}

static uint32_t sp_device_tick_ms(void)
{
    uint32_t freq = osKernelGetTickFreq();
    uint32_t ticks = osKernelGetTickCount();

    if (freq == 0) {
        freq = 100;
    }
    return (uint32_t)(((uint64_t)ticks * 1000u) / (uint64_t)freq);
}

SpHwStatus sp_device_init(void)
{
    SpHwStatus busStatus;
    SpHwStatus lightStatus;
    SpHwStatus motorStatus;
    SpHwStatus buttonStatus;
    SpHwStatus status;

    if (g_initMutex == NULL) {
        return SP_HW_ERR_INIT_SYNC;
    }
    if (osMutexAcquire(g_initMutex, osWaitForever) != osOK) {
        return SP_HW_ERR_INIT_SYNC;
    }

    if (g_state.initialized) {
        if (osMutexRelease(g_initMutex) != osOK) {
            return SP_HW_ERR_INIT_SYNC;
        }
        return SP_HW_OK;
    }

    busStatus = sp_i2c_bus_init();
    lightStatus = sp_light_init();
    motorStatus = sp_motor_init();
    buttonStatus = sp_button_init();

    g_state.lightStatus = lightStatus;
    g_state.motorStatus = motorStatus;
    g_state.buttonStatus = buttonStatus;

    status = busStatus;
    if (status == SP_HW_OK) {
        status = lightStatus;
    }
    if (status == SP_HW_OK) {
        status = motorStatus;
    }
    if (status == SP_HW_OK) {
        status = buttonStatus;
    }

    if (status != SP_HW_OK) {
        g_state.initStatus = status;
        g_state.initialized = 0;
    } else {
        g_state.initialized = 1;
        g_state.initStatus = SP_HW_OK;
        g_state.sampleValid = 0;
        g_state.sht30Status = SP_HW_ERR_SHT30_COMM;
        g_state.bh1750Status = SP_HW_ERR_BH1750_COMM;
    }

    if (osMutexRelease(g_initMutex) != osOK) {
        g_state.initialized = 0;
        g_state.initStatus = SP_HW_ERR_INIT_SYNC;
        return SP_HW_ERR_INIT_SYNC;
    }
    return status;
}

SpHwStatus sp_device_read_sample(SpEnvironmentSample *sample)
{
    SpHwStatus shtStatus;
    SpHwStatus bhStatus;

    if (sample == NULL) {
        return SP_HW_ERR_I2C_COMM;
    }
    if (!g_state.initialized) {
        return SP_HW_ERR_I2C_INIT;
    }

    shtStatus = sp_sht30_read(&sample->temperatureC, &sample->humidityPct);
    bhStatus = sp_bh1750_read(&sample->lightLux);
    g_state.sht30Status = shtStatus;
    g_state.bh1750Status = bhStatus;

    if (shtStatus == SP_HW_OK && bhStatus == SP_HW_OK) {
        g_state.temperatureC = sample->temperatureC;
        g_state.humidityPct = sample->humidityPct;
        g_state.lightLux = sample->lightLux;
        g_state.sampleValid = 1;
        g_state.sampleSeq++;
        g_state.lastSampleMs = sp_device_tick_ms();
        return SP_HW_OK;
    }

    /* Invalid readings must not be published as normal data. */
    g_state.sampleValid = 0;
    if (shtStatus != SP_HW_OK) {
        return shtStatus;
    }
    return bhStatus;
}

SpHwStatus sp_device_set_light(int on)
{
    SpHwStatus status;

    if (!g_state.initialized) {
        return SP_HW_ERR_I2C_INIT;
    }
    status = sp_light_set(on);
    g_state.lightStatus = status;
    if (status == SP_HW_OK) {
        g_state.lightOn = on;
    }
    return status;
}

SpHwStatus sp_device_set_motor(int on)
{
    SpHwStatus status;

    if (!g_state.initialized) {
        return SP_HW_ERR_I2C_INIT;
    }
    status = sp_motor_set(on);
    g_state.motorStatus = status;
    if (status == SP_HW_OK) {
        g_state.motorOn = on;
    }
    return status;
}

SpButtonEvent sp_device_button_poll(void)
{
    if (!g_state.initialized) {
        return SP_BUTTON_NONE;
    }
    return sp_button_poll();
}

const SpDeviceState *sp_device_state(void)
{
    return &g_state;
}
