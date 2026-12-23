#ifndef SMARTPET_MOTOR_DRIVER_H
#define SMARTPET_MOTOR_DRIVER_H

#include "smartpet_types.h"

#ifdef __cplusplus
extern "C" {
#endif

SpHwStatus sp_motor_init(void);
SpHwStatus sp_motor_set(int on);
SpHwStatus sp_motor_get(int *on);

#ifdef __cplusplus
}
#endif

#endif /* SMARTPET_MOTOR_DRIVER_H */
