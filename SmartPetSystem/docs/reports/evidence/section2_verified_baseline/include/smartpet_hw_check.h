#ifndef SMARTPET_HW_CHECK_H
#define SMARTPET_HW_CHECK_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SP_HW_OK = 0,
    SP_HW_ERR_I2C_INIT = 1,
    SP_HW_ERR_GPIO = 2,
    SP_HW_ERR_SHT30_COMM = 3,
    SP_HW_ERR_SHT30_CRC = 4,
    SP_HW_ERR_SHT30_RANGE = 5,
    SP_HW_ERR_BH1750_COMM = 6,
    SP_HW_ERR_BH1750_RANGE = 7,
} SpHwStatus;

typedef enum {
    SP_BUTTON_NONE = 0,
    SP_BUTTON_SHORT = 1,
    SP_BUTTON_LONG = 2,
} SpButtonEvent;

SpHwStatus sp_hw_init(void);
SpHwStatus sp_button_init(void);
SpHwStatus sp_sht30_read(float *temperatureC, float *humidityPct);
SpHwStatus sp_bh1750_read(float *lightLux);
SpHwStatus sp_light_set(int on);
SpHwStatus sp_motor_set(int on);
SpHwStatus sp_actuator_get(int *lightOn, int *motorOn);
SpButtonEvent sp_button_poll(void);
const char *sp_hw_status_name(SpHwStatus status);

#ifdef __cplusplus
}
#endif

#endif /* SMARTPET_HW_CHECK_H */
