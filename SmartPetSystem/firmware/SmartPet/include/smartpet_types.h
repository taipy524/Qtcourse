#ifndef SMARTPET_TYPES_H
#define SMARTPET_TYPES_H

#include <stdint.h>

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
    SP_HW_ERR_I2C_COMM = 8,
    SP_HW_ERR_INIT_SYNC = 9,
} SpHwStatus;

typedef enum {
    SP_BUTTON_NONE = 0,
    SP_BUTTON_SHORT = 1,
    SP_BUTTON_LONG = 2,
} SpButtonEvent;

typedef struct {
    float temperatureC;
    float humidityPct;
    float lightLux;
} SpEnvironmentSample;

typedef struct {
    int initialized;
    SpHwStatus initStatus;
    int sampleValid;
    float temperatureC;
    float humidityPct;
    float lightLux;
    uint32_t sampleSeq;
    uint32_t lastSampleMs;
    SpHwStatus sht30Status;
    SpHwStatus bh1750Status;
    int lightOn;
    int motorOn;
    SpHwStatus lightStatus;
    SpHwStatus motorStatus;
    SpHwStatus buttonStatus;
} SpDeviceState;

const char *sp_hw_status_name(SpHwStatus status);

#ifdef __cplusplus
}
#endif

#endif /* SMARTPET_TYPES_H */
