#ifndef SMARTPET_SHT30_DRIVER_H
#define SMARTPET_SHT30_DRIVER_H

#include "smartpet_types.h"

#ifdef __cplusplus
extern "C" {
#endif

SpHwStatus sp_sht30_init(void);
SpHwStatus sp_sht30_read(float *temperatureC, float *humidityPct);

#ifdef __cplusplus
}
#endif

#endif /* SMARTPET_SHT30_DRIVER_H */
