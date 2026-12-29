#ifndef SMARTPET_WIFI_H
#define SMARTPET_WIFI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SP_WIFI_OK = 0,
    SP_WIFI_ERR_CONFIG = -1,
    SP_WIFI_ERR_INIT = -2,
    SP_WIFI_ERR_ADD_CONFIG = -3,
    SP_WIFI_ERR_CONNECT = -4,
    SP_WIFI_ERR_TIMEOUT = -5,
    SP_WIFI_ERR_NETIF = -6,
    SP_WIFI_ERR_DHCP = -7,
} SpWifiResult;

/* Register station events, enable Wi-Fi and wait for station active. */
int sp_wifi_init(void);

/*
 * Runtime check kept in this translation unit so an empty fallback SSID in
 * network_service.c cannot make the compiler prune the network connect loop.
 */
int sp_wifi_ssid_is_configured(const char *ssid);

/* Add the configured AP once, associate and wait for DHCP with a timeout. */
int sp_wifi_connect(const char *ssid, const char *psk, uint32_t timeoutMs);

/* Event-callback state used to detect link loss and trigger reconnect. */
int sp_wifi_is_associated(void);

/* 1 only when associated and DHCP bound on wlan0. */
int sp_wifi_is_ready(void);

const char *sp_wifi_result_name(int result);

#ifdef __cplusplus
}
#endif

#endif /* SMARTPET_WIFI_H */
