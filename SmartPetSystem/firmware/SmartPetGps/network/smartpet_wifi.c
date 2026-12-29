/*
 * Wi-Fi station connection for SmartPet firmware.
 * Adds one AP config, bounds association timeout and waits for DHCP.
 */

#include "smartpet_wifi.h"

#include <stddef.h>
#include <string.h>

#include "cmsis_os2.h"
#include "lwip/dhcp.h"
#include "lwip/netif.h"
#include "lwip/netifapi.h"
#include "wifi_device.h"
#include "wifi_device_config.h"
#include "wifi_error_code.h"
#include "wifi_event.h"

#define SP_WLAN_NETIF_NAME "wlan0"

static WifiEvent g_wifiEvent;
static volatile int g_associated = 0;
static volatile int g_registered = 0;
static volatile int g_enabled = 0;
static int g_netId = WIFI_CONFIG_INVALID;
static struct netif *g_netif = NULL;

static uint32_t sp_wifi_now_ms(void)
{
    uint32_t freq = osKernelGetTickFreq();
    uint32_t ticks = osKernelGetTickCount();

    if (freq == 0u) {
        freq = 100u;
    }
    return (uint32_t)(((uint64_t)ticks * 1000u) / (uint64_t)freq);
}

static void sp_wifi_sleep_ms(uint32_t ms)
{
    uint32_t freq = osKernelGetTickFreq();
    uint32_t ticks;

    if (freq == 0u) {
        freq = 100u;
    }
    ticks = (uint32_t)(((uint64_t)ms * (uint64_t)freq + 999u) / 1000u);
    if (ticks == 0u) {
        ticks = 1u;
    }
    (void)osDelay(ticks);
}

static void sp_wifi_on_connection_changed(int state, WifiLinkedInfo *info)
{
    if (info == NULL) {
        return;
    }
    g_associated = (state == WIFI_STATE_AVAILABLE) ? 1 : 0;
}

int sp_wifi_init(void)
{
    WifiErrorCode err;

    if (!g_registered) {
        memset(&g_wifiEvent, 0, sizeof(g_wifiEvent));
        g_wifiEvent.OnWifiConnectionChanged = sp_wifi_on_connection_changed;
        err = RegisterWifiEvent(&g_wifiEvent);
        if (err != WIFI_SUCCESS) {
            return SP_WIFI_ERR_INIT;
        }
        g_registered = 1;
    }
    if (IsWifiActive()) {
        g_enabled = 1;
        return SP_WIFI_OK;
    }
    if (!g_enabled) {
        /* Deliver the callback registration before enabling the station. */
        sp_wifi_sleep_ms(100u);
        err = EnableWifi();
        if (err != WIFI_SUCCESS) {
            return SP_WIFI_ERR_INIT;
        }
        g_enabled = 1;
    }
    sp_wifi_sleep_ms(100u);
    if (!IsWifiActive()) {
        return SP_WIFI_ERR_INIT;
    }
    return SP_WIFI_OK;
}

int sp_wifi_ssid_is_configured(const char *ssid)
{
    const char *volatile p = ssid;

    if (p == NULL) {
        return 0;
    }
    return (p[0] != '\0') ? 1 : 0;
}

static int sp_wifi_add_config(const char *ssid, const char *psk)
{
    WifiDeviceConfig config;
    int result = WIFI_CONFIG_INVALID;
    size_t ssidLen;
    size_t pskLen;
    WifiErrorCode err;

    if (g_netId != WIFI_CONFIG_INVALID) {
        return SP_WIFI_OK;
    }
    if (ssid == NULL || psk == NULL) {
        return SP_WIFI_ERR_CONFIG;
    }
    ssidLen = strlen(ssid);
    pskLen = strlen(psk);
    if (ssidLen == 0u || ssidLen >= WIFI_MAX_SSID_LEN || pskLen >= WIFI_MAX_KEY_LEN) {
        return SP_WIFI_ERR_CONFIG;
    }

    memset(&config, 0, sizeof(config));
    memcpy(config.ssid, ssid, ssidLen);
    config.ssid[ssidLen] = '\0';
    if (pskLen > 0u) {
        memcpy(config.preSharedKey, psk, pskLen);
        config.preSharedKey[pskLen] = '\0';
        config.securityType = WIFI_SEC_TYPE_PSK;
        config.wapiPskType = WIFI_PSK_TYPE_ASCII;
    } else {
        config.securityType = WIFI_SEC_TYPE_OPEN;
    }
    config.ipType = DHCP;
    err = AddDeviceConfig(&config, &result);
    if (err != WIFI_SUCCESS || result < 0) {
        return SP_WIFI_ERR_ADD_CONFIG;
    }
    g_netId = result;
    return SP_WIFI_OK;
}

static int sp_wifi_wait_associate(uint32_t timeoutMs)
{
    uint32_t start = sp_wifi_now_ms();

    while (!g_associated) {
        if ((uint32_t)(sp_wifi_now_ms() - start) >= timeoutMs) {
            return SP_WIFI_ERR_TIMEOUT;
        }
        sp_wifi_sleep_ms(100u);
    }
    return SP_WIFI_OK;
}

static int sp_wifi_ensure_dhcp(uint32_t timeoutMs)
{
    uint32_t start;
    err_t err;

    if (g_netif == NULL) {
        g_netif = netifapi_netif_find(SP_WLAN_NETIF_NAME);
        if (g_netif == NULL) {
            return SP_WIFI_ERR_NETIF;
        }
    }
    if (dhcp_is_bound(g_netif) == ERR_OK) {
        return SP_WIFI_OK;
    }
    err = dhcp_start(g_netif);
    if (err != ERR_OK && err != ERR_INPROGRESS) {
        return SP_WIFI_ERR_DHCP;
    }
    start = sp_wifi_now_ms();
    while (dhcp_is_bound(g_netif) != ERR_OK) {
        if ((uint32_t)(sp_wifi_now_ms() - start) >= timeoutMs) {
            return SP_WIFI_ERR_TIMEOUT;
        }
        sp_wifi_sleep_ms(100u);
    }
    return SP_WIFI_OK;
}

int sp_wifi_connect(const char *ssid, const char *psk, uint32_t timeoutMs)
{
    int result;
    WifiErrorCode err;

    if (ssid == NULL || psk == NULL || ssid[0] == '\0') {
        return SP_WIFI_ERR_CONFIG;
    }
    result = sp_wifi_init();
    if (result != SP_WIFI_OK) {
        return result;
    }
    result = sp_wifi_add_config(ssid, psk);
    if (result != SP_WIFI_OK) {
        return result;
    }
    if (!g_associated) {
        g_associated = 0;
        err = ConnectTo(g_netId);
        if (err != WIFI_SUCCESS) {
            return SP_WIFI_ERR_CONNECT;
        }
        result = sp_wifi_wait_associate(timeoutMs);
        if (result != SP_WIFI_OK) {
            (void)Disconnect();
            g_associated = 0;
            return result;
        }
    }
    result = sp_wifi_ensure_dhcp(timeoutMs);
    if (result != SP_WIFI_OK) {
        return result;
    }
    return SP_WIFI_OK;
}

int sp_wifi_is_associated(void)
{
    return g_associated ? 1 : 0;
}

int sp_wifi_is_ready(void)
{
    if (!g_associated) {
        return 0;
    }
    if (g_netif == NULL) {
        g_netif = netifapi_netif_find(SP_WLAN_NETIF_NAME);
        if (g_netif == NULL) {
            return 0;
        }
    }
    return (dhcp_is_bound(g_netif) == ERR_OK) ? 1 : 0;
}

const char *sp_wifi_result_name(int result)
{
    switch (result) {
    case SP_WIFI_OK: return "OK";
    case SP_WIFI_ERR_CONFIG: return "WIFI_CONFIG_INVALID";
    case SP_WIFI_ERR_INIT: return "WIFI_INIT_FAILED";
    case SP_WIFI_ERR_ADD_CONFIG: return "WIFI_ADD_CONFIG_FAILED";
    case SP_WIFI_ERR_CONNECT: return "WIFI_CONNECT_FAILED";
    case SP_WIFI_ERR_TIMEOUT: return "WIFI_TIMEOUT";
    case SP_WIFI_ERR_NETIF: return "WLAN_NETIF_NOT_FOUND";
    case SP_WIFI_ERR_DHCP: return "DHCP_START_FAILED";
    default: return "WIFI_UNKNOWN_ERROR";
    }
}
