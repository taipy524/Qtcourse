#ifndef SMARTPET_BUTTON_DRIVER_H
#define SMARTPET_BUTTON_DRIVER_H

#include "smartpet_types.h"

#ifdef __cplusplus
extern "C" {
#endif

SpHwStatus sp_button_init(void);
SpButtonEvent sp_button_poll(void);

#ifdef __cplusplus
}
#endif

#endif /* SMARTPET_BUTTON_DRIVER_H */
