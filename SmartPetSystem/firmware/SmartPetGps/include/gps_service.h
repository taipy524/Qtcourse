#ifndef GPS_SERVICE_H
#define GPS_SERVICE_H

#include <stdbool.h>
#include <stdint.h>

#include "gps_fix_state.h"
#include "gps_nmea.h"
#include "gps_uart.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Independent GPS firmware service.
 *
 * Owns GPIO10/13 (GPS RST/EN) and the step-A UART2/NMEA/fix-state modules.
 * It intentionally does not touch GPIO11/PWM, I2C, lights, motor, button,
 * environmental drivers or network/protocol code.
 */

typedef enum {
    GPS_SERVICE_OK = 0,
    GPS_SERVICE_ERR_NOT_READY = 1,
    GPS_SERVICE_ERR_SYNC = 2,
    GPS_SERVICE_ERR_GPIO = 3,
    GPS_SERVICE_ERR_UART = 4
} GpsServiceStatus;

typedef struct {
    GpsServiceStatus init_status;
    bool uart_ready;
    uint64_t uptime_ms;
    GpsFixSnapshot fix;
    GpsNmeaStats parser;
    GpsUartStats uart;
} GpsServiceSnapshot;

const char *gps_service_status_name(GpsServiceStatus status);

/*
 * Create the snapshot mutex and initialize internal parser/fix state.
 * Must be called once from task/entry context before gps_service_task().
 */
GpsServiceStatus gps_service_init(void);

/* RTOS task entry: initializes GPS board resources, then runs the GPS loop. */
void gps_service_task(void);

/*
 * Thread-safe snapshot copy for a future network/service task.
 * Returns false when the service mutex is not initialized, the output pointer
 * is NULL, or mutex acquisition/release fails. The caller owns out_snapshot.
 */
bool gps_service_get_snapshot(GpsServiceSnapshot *out_snapshot);

#ifdef __cplusplus
}
#endif

#endif /* GPS_SERVICE_H */
