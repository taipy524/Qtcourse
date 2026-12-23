/*
 * SHT30 driver for E53_IA1 (I2C address 0x44).
 * Periodic measurement command 0x2236, CRC validation, protocol range check.
 */

#include "sht30_driver.h"

#include <stddef.h>
#include <unistd.h>

#include "i2c_bus.h"

#define SP_SHT30_ADDR        0x44
#define SP_SHT30_INIT_WAIT_US 20000

#define SP_TEMP_MIN_C        (-40.0f)
#define SP_TEMP_MAX_C        (80.0f)
#define SP_HUM_MIN_PCT       (0.0f)
#define SP_HUM_MAX_PCT       (100.0f)

static int g_ready = 0;

static uint8_t sht3x_crc(const uint8_t *data, uint32_t len)
{
    uint8_t crc = 0xFF;
    uint32_t i;
    uint32_t bit;

    for (i = 0; i < len; i++) {
        crc ^= data[i];
        for (bit = 0; bit < 8; bit++) {
            if (crc & 0x80) {
                crc = (uint8_t)((crc << 1) ^ 0x31);
            } else {
                crc = (uint8_t)(crc << 1);
            }
        }
    }
    return crc;
}

SpHwStatus sp_sht30_init(void)
{
    uint8_t cmd[2] = { 0x22, 0x36 };
    SpHwStatus status;

    if (g_ready) {
        return SP_HW_OK;
    }
    if (sp_i2c_bus_init() != SP_HW_OK) {
        return SP_HW_ERR_I2C_INIT;
    }
    status = sp_i2c_write(SP_SHT30_ADDR, cmd, sizeof(cmd));
    if (status != SP_HW_OK) {
        return SP_HW_ERR_SHT30_COMM;
    }
    /* Wait for the first periodic measurement before fetching data. */
    usleep(SP_SHT30_INIT_WAIT_US);
    g_ready = 1;
    return SP_HW_OK;
}

SpHwStatus sp_sht30_read(float *temperatureC, float *humidityPct)
{
    uint8_t cmd[2] = { 0xE0, 0x00 };
    uint8_t buf[6] = { 0 };
    uint8_t crcData[2];
    uint16_t rawT;
    uint16_t rawRh;
    float t;
    float rh;
    SpHwStatus status;

    if (temperatureC == NULL || humidityPct == NULL) {
        return SP_HW_ERR_SHT30_COMM;
    }
    if (!g_ready) {
        status = sp_sht30_init();
        if (status != SP_HW_OK) {
            return status;
        }
    }

    status = sp_i2c_write_read(SP_SHT30_ADDR, cmd, sizeof(cmd), buf, sizeof(buf));
    if (status != SP_HW_OK) {
        return SP_HW_ERR_SHT30_COMM;
    }

    crcData[0] = buf[0];
    crcData[1] = buf[1];
    if (sht3x_crc(crcData, 2) != buf[2]) {
        return SP_HW_ERR_SHT30_CRC;
    }
    crcData[0] = buf[3];
    crcData[1] = buf[4];
    if (sht3x_crc(crcData, 2) != buf[5]) {
        return SP_HW_ERR_SHT30_CRC;
    }

    rawT = (uint16_t)(((uint16_t)buf[0] << 8) | buf[1]);
    rawT &= (uint16_t)~0x0003;
    t = -45.0f + 175.0f * (float)rawT / 65535.0f;

    rawRh = (uint16_t)(((uint16_t)buf[3] << 8) | buf[4]);
    rawRh &= (uint16_t)~0x0003;
    rh = 100.0f * (float)rawRh / 65535.0f;

    if (t < SP_TEMP_MIN_C || t > SP_TEMP_MAX_C || rh < SP_HUM_MIN_PCT || rh > SP_HUM_MAX_PCT) {
        return SP_HW_ERR_SHT30_RANGE;
    }

    *temperatureC = t;
    *humidityPct = rh;
    return SP_HW_OK;
}
