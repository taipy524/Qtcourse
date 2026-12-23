#ifndef SMARTPET_DEVICE_SERVICE_H
#define SMARTPET_DEVICE_SERVICE_H

#include "smartpet_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Device service: single owner of hardware state and control. */
SpHwStatus sp_device_init(void);
SpHwStatus sp_device_read_sample(SpEnvironmentSample *sample);
SpHwStatus sp_device_set_light(int on);
SpHwStatus sp_device_set_motor(int on);
SpButtonEvent sp_device_button_poll(void);
const SpDeviceState *sp_device_state(void);

#ifdef __cplusplus
}
#endif

#endif /* SMARTPET_DEVICE_SERVICE_H */
