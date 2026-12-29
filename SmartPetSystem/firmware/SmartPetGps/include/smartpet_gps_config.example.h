/*
 * SmartPet GPS firmware configuration template (independent from the
 * environment firmware's smartpet_config.h).
 *
 * Copy this file to smartpet_gps_config.h in the same include directory and
 * fill in the local Wi-Fi/Qt server settings. smartpet_gps_config.h is
 * intentionally excluded by firmware/SmartPetGps/.gitignore and must never
 * contain committed credentials or be written to logs.
 *
 * When smartpet_gps_config.h is absent, these empty/example values are used:
 * compilation succeeds, and SpNetworkTask logs a clear configuration error
 * and stays offline without affecting SpGpsTask.
 */
#ifndef SMARTPET_GPS_CONFIG_EXAMPLE_H
#define SMARTPET_GPS_CONFIG_EXAMPLE_H

#ifndef SMARTPET_GPS_WIFI_SSID
#define SMARTPET_GPS_WIFI_SSID ""
#endif

#ifndef SMARTPET_GPS_WIFI_PASSWORD
#define SMARTPET_GPS_WIFI_PASSWORD ""
#endif

/* IPv4 address of the PC running the Qt SmartPet TCP server. */
#ifndef SMARTPET_GPS_SERVER_HOST
#define SMARTPET_GPS_SERVER_HOST "192.168.43.4"
#endif

#ifndef SMARTPET_GPS_SERVER_PORT
#define SMARTPET_GPS_SERVER_PORT 45678
#endif

#ifndef SMARTPET_GPS_DEVICE_ID
#define SMARTPET_GPS_DEVICE_ID "bearpi-gps-001"
#endif

#ifndef SMARTPET_GPS_DEVICE_NAME
#define SMARTPET_GPS_DEVICE_NAME "SmartPet GPS BearPi"
#endif

#ifndef SMARTPET_GPS_MODEL
#define SMARTPET_GPS_MODEL "BearPi-HM Nano 2 + E53-ST1 (L80-R)"
#endif

#ifndef SMARTPET_GPS_FIRMWARE_VERSION
#define SMARTPET_GPS_FIRMWARE_VERSION "0.1.0-gps"
#endif

#ifndef SMARTPET_GPS_HEARTBEAT_INTERVAL_MS
#define SMARTPET_GPS_HEARTBEAT_INTERVAL_MS 2000
#endif

#ifndef SMARTPET_GPS_REPORT_INTERVAL_MS
#define SMARTPET_GPS_REPORT_INTERVAL_MS 1000
#endif

#ifndef SMARTPET_GPS_WIFI_TIMEOUT_MS
#define SMARTPET_GPS_WIFI_TIMEOUT_MS 15000
#endif

#ifndef SMARTPET_GPS_RECONNECT_MIN_MS
#define SMARTPET_GPS_RECONNECT_MIN_MS 500
#endif

#ifndef SMARTPET_GPS_RECONNECT_MAX_MS
#define SMARTPET_GPS_RECONNECT_MAX_MS 5000
#endif

/* A session lasting at least this long is considered stable for backoff reset. */
#ifndef SMARTPET_GPS_STABLE_CONNECTION_MS
#define SMARTPET_GPS_STABLE_CONNECTION_MS 30000
#endif

#endif /* SMARTPET_GPS_CONFIG_EXAMPLE_H */
