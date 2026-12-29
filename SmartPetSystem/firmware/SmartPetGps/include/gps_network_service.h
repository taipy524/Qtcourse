#ifndef GPS_NETWORK_SERVICE_H
#define GPS_NETWORK_SERVICE_H

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Independent GPS firmware network task: Wi-Fi station + TCP client to the
 * Qt server, sending hello/heartbeat/gps messages. It reads only
 * gps_service_get_snapshot() and never touches UART/NMEA/GPIO directly.
 */
void gps_network_service_task(void);

#ifdef __cplusplus
}
#endif

#endif /* GPS_NETWORK_SERVICE_H */
