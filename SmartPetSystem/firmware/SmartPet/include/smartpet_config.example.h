/*
 * SmartPet stage 2 network configuration template.
 *
 * Copy this file to smartpet_config.h (same include directory), then edit the
 * copy with the real Wi-Fi/AP and Qt server endpoint. smartpet_config.h is
 * intentionally excluded by scripts/sync_bearpi_firmware.ps1 so local
 * credentials do not overwrite the board/VM configuration.
 *
 * This example is also compiled as the fallback when smartpet_config.h does
 * not exist. Its empty SSID makes the firmware log a clear configuration
 * error and stay offline instead of connecting to an unknown AP.
 */
#ifndef SMARTPET_CONFIG_EXAMPLE_H
#define SMARTPET_CONFIG_EXAMPLE_H

#ifndef SMARTPET_WIFI_SSID
#define SMARTPET_WIFI_SSID ""
#endif

#ifndef SMARTPET_WIFI_PASSWORD
#define SMARTPET_WIFI_PASSWORD ""
#endif

/* IPv4 address of the PC running the Qt SmartPet TCP server. */
#ifndef SMARTPET_SERVER_HOST
#define SMARTPET_SERVER_HOST "192.168.88.1"
#endif

#ifndef SMARTPET_SERVER_PORT
#define SMARTPET_SERVER_PORT 45678
#endif

#ifndef SMARTPET_DEVICE_ID
#define SMARTPET_DEVICE_ID "bearpi-hm-nano2-001"
#endif

#ifndef SMARTPET_DEVICE_NAME
#define SMARTPET_DEVICE_NAME "SmartPet BearPi"
#endif

#ifndef SMARTPET_FIRMWARE_VERSION
#define SMARTPET_FIRMWARE_VERSION "0.5.0-stage2"
#endif

#ifndef SMARTPET_TELEMETRY_INTERVAL_MS
#define SMARTPET_TELEMETRY_INTERVAL_MS 1000
#endif

#ifndef SMARTPET_HEARTBEAT_INTERVAL_MS
#define SMARTPET_HEARTBEAT_INTERVAL_MS 2000
#endif

#ifndef SMARTPET_WIFI_TIMEOUT_MS
#define SMARTPET_WIFI_TIMEOUT_MS 15000
#endif

#ifndef SMARTPET_RECONNECT_MIN_MS
#define SMARTPET_RECONNECT_MIN_MS 500
#endif

#ifndef SMARTPET_RECONNECT_MAX_MS
#define SMARTPET_RECONNECT_MAX_MS 5000
#endif

#endif /* SMARTPET_CONFIG_EXAMPLE_H */
