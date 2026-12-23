#ifndef SMARTPET_I2C_BUS_H
#define SMARTPET_I2C_BUS_H

#include <stdint.h>

#include "smartpet_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Shared I2C1 bus (SDA GPIO16 / SCL GPIO15). Init once, all drivers share. */
SpHwStatus sp_i2c_bus_init(void);
int sp_i2c_bus_ready(void);
SpHwStatus sp_i2c_write(uint16_t deviceAddr, const uint8_t *data, unsigned int dataLen);
SpHwStatus sp_i2c_read(uint16_t deviceAddr, uint8_t *data, unsigned int dataLen);
SpHwStatus sp_i2c_write_read(uint16_t deviceAddr, const uint8_t *tx, unsigned int txLen,
                             uint8_t *rx, unsigned int rxLen);

#ifdef __cplusplus
}
#endif

#endif /* SMARTPET_I2C_BUS_H */
