#ifndef SMARTPET_LIGHT_DRIVER_H
#define SMARTPET_LIGHT_DRIVER_H

#include "smartpet_types.h"

#ifdef __cplusplus
extern "C" {
#endif

SpHwStatus sp_light_init(void);
SpHwStatus sp_light_set(int on);
SpHwStatus sp_light_get(int *on);

#ifdef __cplusplus
}
#endif

#endif /* SMARTPET_LIGHT_DRIVER_H */
