/*
 * Shared I2C1 bus adaptation for E53_IA1 sensors.
 * All sensor drivers share this single initialization path.
 */

#include "i2c_bus.h"

#include <stddef.h>

#include "iot_errno.h"
#include "iot_gpio.h"
#include "iot_gpio_ex.h"
#include "iot_i2c.h"
#include "iot_i2c_ex.h"

#define SP_I2C_IDX      1
#define SP_I2C_BAUDRATE 400000
#define SP_I2C1_SDA     16
#define SP_I2C1_SCL     15
#define SP_I2C1_FUNC    2

static int g_ready = 0;

SpHwStatus sp_i2c_bus_init(void)
{
    unsigned int ret;

    if (g_ready) {
        return SP_HW_OK;
    }

    if (IoTGpioInit(SP_I2C1_SDA) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioSetFunc(SP_I2C1_SDA, SP_I2C1_FUNC) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioInit(SP_I2C1_SCL) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }
    if (IoTGpioSetFunc(SP_I2C1_SCL, SP_I2C1_FUNC) != IOT_SUCCESS) {
        return SP_HW_ERR_GPIO;
    }

    ret = IoTI2cInit(SP_I2C_IDX, SP_I2C_BAUDRATE);
    if (ret != IOT_SUCCESS) {
        return SP_HW_ERR_I2C_INIT;
    }
    g_ready = 1;
    return SP_HW_OK;
}

int sp_i2c_bus_ready(void)
{
    return g_ready;
}

SpHwStatus sp_i2c_write(uint16_t deviceAddr, const uint8_t *data, unsigned int dataLen)
{
    if (!g_ready || data == NULL || dataLen == 0) {
        return SP_HW_ERR_I2C_COMM;
    }
    if (IoTI2cWrite(SP_I2C_IDX, deviceAddr, data, dataLen) != IOT_SUCCESS) {
        return SP_HW_ERR_I2C_COMM;
    }
    return SP_HW_OK;
}

SpHwStatus sp_i2c_read(uint16_t deviceAddr, uint8_t *data, unsigned int dataLen)
{
    if (!g_ready || data == NULL || dataLen == 0) {
        return SP_HW_ERR_I2C_COMM;
    }
    if (IoTI2cRead(SP_I2C_IDX, deviceAddr, data, dataLen) != IOT_SUCCESS) {
        return SP_HW_ERR_I2C_COMM;
    }
    return SP_HW_OK;
}

SpHwStatus sp_i2c_write_read(uint16_t deviceAddr, const uint8_t *tx, unsigned int txLen,
                             uint8_t *rx, unsigned int rxLen)
{
    IotI2cData i2cData;

    if (!g_ready || tx == NULL || rx == NULL || txLen == 0 || rxLen == 0) {
        return SP_HW_ERR_I2C_COMM;
    }
    i2cData.sendBuf = (unsigned char *)tx;
    i2cData.sendLen = txLen;
    i2cData.receiveBuf = rx;
    i2cData.receiveLen = rxLen;
    if (IoTI2cWriteread(SP_I2C_IDX, deviceAddr, &i2cData) != IOT_SUCCESS) {
        return SP_HW_ERR_I2C_COMM;
    }
    return SP_HW_OK;
}
