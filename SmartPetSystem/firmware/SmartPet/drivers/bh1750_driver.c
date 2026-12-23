/*
 * BH1750 light sensor driver (I2C address 0x23).
 * Power-on in init, H-resolution measurement on every read.
 */

#include "bh1750_driver.h"

#include <stddef.h>
#include <unistd.h>

#include "i2c_bus.h"

#define SP_BH1750_ADDR         0x23
#define SP_BH1750_READ_DELAY_US 180000
#define SP_LUX_MIN             (0.0f)
#define SP_LUX_MAX             (200000.0f)

static int g_ready = 0;

SpHwStatus sp_bh1750_init(void)
{
    uint8_t cmd = 0x01;
    SpHwStatus status;

    if (g_ready) {
        return SP_HW_OK;
    }
    if (sp_i2c_bus_init() != SP_HW_OK) {
        return SP_HW_ERR_I2C_INIT;
    }
    status = sp_i2c_write(SP_BH1750_ADDR, &cmd, 1);
    if (status != SP_HW_OK) {
        return SP_HW_ERR_BH1750_COMM;
    }
    g_ready = 1;
    return SP_HW_OK;
}

SpHwStatus sp_bh1750_read(float *lightLux)
{
    uint8_t cmd;
    uint8_t buf[2] = { 0 };
    uint16_t raw;
    float lux;
    SpHwStatus status;

    if (lightLux == NULL) {
        return SP_HW_ERR_BH1750_COMM;
    }
    if (!g_ready) {
        status = sp_bh1750_init();
        if (status != SP_HW_OK) {
            return status;
        }
    }

    cmd = 0x10; /* H-resolution mode, start measurement */
    status = sp_i2c_write(SP_BH1750_ADDR, &cmd, 1);
    if (status != SP_HW_OK) {
        return SP_HW_ERR_BH1750_COMM;
    }
    usleep(SP_BH1750_READ_DELAY_US);

    status = sp_i2c_read(SP_BH1750_ADDR, buf, sizeof(buf));
    if (status != SP_HW_OK) {
        return SP_HW_ERR_BH1750_COMM;
    }

    raw = (uint16_t)(((uint16_t)buf[0] << 8) | buf[1]);
    lux = (float)raw / 1.2f;
    if (lux < SP_LUX_MIN || lux > SP_LUX_MAX) {
        return SP_HW_ERR_BH1750_RANGE;
    }

    *lightLux = lux;
    return SP_HW_OK;
}
