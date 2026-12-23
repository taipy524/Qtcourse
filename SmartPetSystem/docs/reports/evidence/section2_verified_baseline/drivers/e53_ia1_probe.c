/*
 * BearPi-HM Nano 2 + E53_IA1 minimal hardware probe.
 * Stage 2 section 2: sensors, light, motor only. No networking.
 */

#include <stdio.h>
#include <stdint.h>
#include <unistd.h>

#include "iot_errno.h"
#include "iot_gpio.h"
#include "iot_gpio_ex.h"
#include "iot_i2c.h"
#include "iot_i2c_ex.h"
#include "smartpet_hw_check.h"

#define SP_I2C_IDX                 1
#define SP_I2C_BAUDRATE            400000
#define SP_I2C1_SDA_GPIO           16
#define SP_I2C1_SCL_GPIO           15
#define SP_I2C1_FUNC               2

#define SP_LIGHT_GPIO              9
#define SP_MOTOR_GPIO              11

#define SP_SHT30_ADDR              0x44
#define SP_BH1750_ADDR             0x23
#define SP_BH1750_READ_DELAY_US    180000

/* Protocol sanity ranges: invalid readings must not be treated as normal data. */
#define SP_TEMP_MIN_C              (-40.0f)
#define SP_TEMP_MAX_C              (80.0f)
#define SP_HUM_MIN_PCT             (0.0f)
#define SP_HUM_MAX_PCT             (100.0f)
#define SP_LUX_MIN                 (0.0f)
#define SP_LUX_MAX                 (200000.0f)

static int g_gpio_ready = 0;
static int g_i2c_ready = 0;
static int g_sht30_ready = 0;
static int g_bh1750_ready = 0;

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

static SpHwStatus gpio_output_set(unsigned int gpio, int on)
{
    unsigned int ret;

    if (!g_gpio_ready) {
        return SP_HW_ERR_GPIO;
    }
    ret = IoTGpioSetOutputVal(gpio, on ? IOT_GPIO_VALUE1 : IOT_GPIO_VALUE0);
    if (ret != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    return SP_HW_OK;
}

SpHwStatus sp_hw_init(void)
{
    unsigned int ret;

    if (!g_gpio_ready) {
        IoTGpioInit(SP_LIGHT_GPIO);
        IoTGpioSetFunc(SP_LIGHT_GPIO, IOT_GPIO_FUNC_GPIO_9_GPIO);
        IoTGpioSetDir(SP_LIGHT_GPIO, IOT_GPIO_DIR_OUT);
        IoTGpioSetOutputVal(SP_LIGHT_GPIO, IOT_GPIO_VALUE0);

        IoTGpioInit(SP_MOTOR_GPIO);
        IoTGpioSetFunc(SP_MOTOR_GPIO, IOT_GPIO_FUNC_GPIO_11_GPIO);
        IoTGpioSetDir(SP_MOTOR_GPIO, IOT_GPIO_DIR_OUT);
        IoTGpioSetOutputVal(SP_MOTOR_GPIO, IOT_GPIO_VALUE0);
        g_gpio_ready = 1;
    }

    if (!g_i2c_ready) {
        IoTGpioInit(SP_I2C1_SDA_GPIO);
        IoTGpioSetFunc(SP_I2C1_SDA_GPIO, SP_I2C1_FUNC);
        IoTGpioInit(SP_I2C1_SCL_GPIO);
        IoTGpioSetFunc(SP_I2C1_SCL_GPIO, SP_I2C1_FUNC);
        ret = IoTI2cInit(SP_I2C_IDX, SP_I2C_BAUDRATE);
        if (ret != IOT_SUCCESS) {
            return SP_HW_ERR_I2C_INIT;
        }
        g_i2c_ready = 1;
    }
    return SP_HW_OK;
}

SpHwStatus sp_sht30_read(float *temperatureC, float *humidityPct)
{
    unsigned int ret;
    uint8_t cmd[2] = { 0xE0, 0x00 };
    uint8_t buf[6] = { 0 };
    IotI2cData i2c_data;
    uint8_t crc_data[2];
    uint16_t raw_t;
    uint16_t raw_rh;
    float t;
    float rh;

    if (temperatureC == NULL || humidityPct == NULL) {
        return SP_HW_ERR_SHT30_COMM;
    }
    if (!g_i2c_ready) {
        return SP_HW_ERR_I2C_INIT;
    }

    if (!g_sht30_ready) {
        uint8_t init_cmd[2] = { 0x22, 0x36 };
        ret = IoTI2cWrite(SP_I2C_IDX, SP_SHT30_ADDR, init_cmd, sizeof(init_cmd));
        if (ret != IOT_SUCCESS) {
            return SP_HW_ERR_SHT30_COMM;
        }
        /* Wait for the first periodic measurement to complete before fetching. */
        usleep(20000);
        g_sht30_ready = 1;
    }

    i2c_data.sendBuf = cmd;
    i2c_data.sendLen = sizeof(cmd);
    i2c_data.receiveBuf = buf;
    i2c_data.receiveLen = sizeof(buf);
    ret = IoTI2cWriteread(SP_I2C_IDX, SP_SHT30_ADDR, &i2c_data);
    if (ret != IOT_SUCCESS) {
        return SP_HW_ERR_SHT30_COMM;
    }

    crc_data[0] = buf[0];
    crc_data[1] = buf[1];
    if (sht3x_crc(crc_data, 2) != buf[2]) {
        return SP_HW_ERR_SHT30_CRC;
    }
    crc_data[0] = buf[3];
    crc_data[1] = buf[4];
    if (sht3x_crc(crc_data, 2) != buf[5]) {
        return SP_HW_ERR_SHT30_CRC;
    }

    raw_t = (uint16_t)(((uint16_t)buf[0] << 8) | buf[1]);
    raw_t &= (uint16_t)~0x0003;
    t = -45.0f + 175.0f * (float)raw_t / 65535.0f;

    raw_rh = (uint16_t)(((uint16_t)buf[3] << 8) | buf[4]);
    raw_rh &= (uint16_t)~0x0003;
    rh = 100.0f * (float)raw_rh / 65535.0f;

    if (t < SP_TEMP_MIN_C || t > SP_TEMP_MAX_C || rh < SP_HUM_MIN_PCT || rh > SP_HUM_MAX_PCT) {
        return SP_HW_ERR_SHT30_RANGE;
    }

    *temperatureC = t;
    *humidityPct = rh;
    return SP_HW_OK;
}

SpHwStatus sp_bh1750_read(float *lightLux)
{
    unsigned int ret;
    uint8_t cmd;
    uint8_t buf[2] = { 0 };
    uint16_t raw;
    float lux;

    if (lightLux == NULL) {
        return SP_HW_ERR_BH1750_COMM;
    }
    if (!g_i2c_ready) {
        return SP_HW_ERR_I2C_INIT;
    }

    if (!g_bh1750_ready) {
        cmd = 0x01; /* power on */
        ret = IoTI2cWrite(SP_I2C_IDX, SP_BH1750_ADDR, &cmd, 1);
        if (ret != IOT_SUCCESS) {
            return SP_HW_ERR_BH1750_COMM;
        }
        g_bh1750_ready = 1;
    }

    cmd = 0x10; /* H-resolution mode, start measurement */
    ret = IoTI2cWrite(SP_I2C_IDX, SP_BH1750_ADDR, &cmd, 1);
    if (ret != IOT_SUCCESS) {
        return SP_HW_ERR_BH1750_COMM;
    }
    usleep(SP_BH1750_READ_DELAY_US);

    ret = IoTI2cRead(SP_I2C_IDX, SP_BH1750_ADDR, buf, sizeof(buf));
    if (ret != IOT_SUCCESS) {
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

SpHwStatus sp_light_set(int on)
{
    SpHwStatus status = gpio_output_set(SP_LIGHT_GPIO, on);
    IotGpioValue readback = IOT_GPIO_VALUE0;

    if (status != SP_HW_OK) {
        return status;
    }
    if (IoTGpioGetOutputVal(SP_LIGHT_GPIO, &readback) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if ((readback == IOT_GPIO_VALUE1) != (on != 0)) {
        return SP_HW_ERR_GPIO;
    }
    return SP_HW_OK;
}

SpHwStatus sp_motor_set(int on)
{
    SpHwStatus status = gpio_output_set(SP_MOTOR_GPIO, on);
    IotGpioValue readback = IOT_GPIO_VALUE0;

    if (status != SP_HW_OK) {
        return status;
    }
    if (IoTGpioGetOutputVal(SP_MOTOR_GPIO, &readback) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if ((readback == IOT_GPIO_VALUE1) != (on != 0)) {
        return SP_HW_ERR_GPIO;
    }
    return SP_HW_OK;
}

SpHwStatus sp_actuator_get(int *lightOn, int *motorOn)
{
    IotGpioValue light = IOT_GPIO_VALUE0;
    IotGpioValue motor = IOT_GPIO_VALUE0;

    if (lightOn == NULL || motorOn == NULL || !g_gpio_ready) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioGetOutputVal(SP_LIGHT_GPIO, &light) != IOT_SUCCESS ||
        IoTGpioGetOutputVal(SP_MOTOR_GPIO, &motor) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    *lightOn = (light == IOT_GPIO_VALUE1);
    *motorOn = (motor == IOT_GPIO_VALUE1);
    return SP_HW_OK;
}

const char *sp_hw_status_name(SpHwStatus status)
{
    switch (status) {
        case SP_HW_OK: return "OK";
        case SP_HW_ERR_I2C_INIT: return "I2C_INIT";
        case SP_HW_ERR_GPIO: return "GPIO";
        case SP_HW_ERR_SHT30_COMM: return "SHT30_COMM";
        case SP_HW_ERR_SHT30_CRC: return "SHT30_CRC";
        case SP_HW_ERR_SHT30_RANGE: return "SHT30_RANGE";
        case SP_HW_ERR_BH1750_COMM: return "BH1750_COMM";
        case SP_HW_ERR_BH1750_RANGE: return "BH1750_RANGE";
        default: return "UNKNOWN";
    }
}
