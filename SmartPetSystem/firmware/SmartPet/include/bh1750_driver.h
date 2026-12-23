#ifndef SMARTPET_BH1750_DRIVER_H
#define SMARTPET_BH1750_DRIVER_H

#include "smartpet_types.h"

#ifdef __cplusplus
extern "C" {
#endif

SpHwStatus sp_bh1750_init(void);
SpHwStatus sp_bh1750_read(float *lightLux);

#ifdef __cplusplus
}
#endif

#endif /* SMARTPET_BH1750_DRIVER_H */
