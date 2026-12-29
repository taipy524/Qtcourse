/*
 * Independent GPS firmware network service (stage 2 step B network reporting).
 *
 * Wi-Fi station + TCP client + hello/heartbeat/gps JSON-newline messages.
 * This task only reads the mutex-protected GPS snapshot; it never calls UART,
 * NMEA or GPIO APIs, so Wi-Fi/TCP failures cannot block SpGpsTask.
 */

#include "gps_network_service.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cmsis_os2.h"
#include "gps_protocol.h"
#include "gps_service.h"
#include "smartpet_tcp.h"
#include "smartpet_wifi.h"

#if defined(__has_include)
# if __has_include("smartpet_gps_config.h")
#  include "smartpet_gps_config.h"
# endif
#endif
#include "smartpet_gps_config.example.h"

#define GPS_NET_RX_CHUNK            256U
#define GPS_NET_RX_DRAIN_MAX        512U
#define GPS_NET_POLL_MS             20U
#define GPS_NET_SEND_TIMEOUT_MS     1500U
#define GPS_NET_TX_FRAME_BYTES      2048U
#define GPS_NET_TCP_PORT_MAX        65535

/* Shared by the network task only; one frame is built and sent at a time. */
static char g_txFrame[GPS_NET_TX_FRAME_BYTES];

/*
 * Reliable UTC state: derived only from validated RMC A UTC date/time in the
 * GPS snapshot, then advanced by the monotonic uptime clock. Before the first
 * reliable UTC is available no frame is sent with a fabricated date.
 */
static bool g_utcReady;
static uint64_t g_utcBaseUnixMs;
static uint64_t g_utcBaseUptimeMs;
static uint64_t g_utcRefUptimeMs;

static uint32_t gps_net_uptime_ms32(void)
{
    uint32_t freq = osKernelGetTickFreq();
    uint32_t ticks = osKernelGetTickCount();

    if (freq == 0U) {
        freq = 100U;
    }
    return (uint32_t)(((uint64_t)ticks * 1000ULL) / (uint64_t)freq);
}

static uint64_t gps_net_uptime_ms64(void)
{
    uint32_t freq = osKernelGetTickFreq();
    uint32_t ticks = osKernelGetTickCount();

    if (freq == 0U) {
        freq = 100U;
    }
    return ((uint64_t)ticks * 1000ULL) / (uint64_t)freq;
}

static void gps_net_sleep_ms(uint32_t ms)
{
    uint32_t freq = osKernelGetTickFreq();
    uint32_t ticks;

    if (freq == 0U) {
        freq = 100U;
    }
    ticks = (uint32_t)(((uint64_t)ms * (uint64_t)freq + 999ULL) / 1000ULL);
    if (ticks == 0U) {
        ticks = 1U;
    }
    (void)osDelay(ticks);
}

static int gps_net_time_reached(uint32_t now, uint32_t due)
{
    return (int32_t)(now - due) >= 0;
}

static uint32_t gps_net_next_seq(uint32_t *seq)
{
    (*seq)++;
    if (*seq == 0U) {
        *seq = 1U;
    }
    return *seq;
}

static int gps_net_heartbeat_interval_ms(void)
{
    int value = SMARTPET_GPS_HEARTBEAT_INTERVAL_MS;

    return (value < 50 || value > 3600000) ? 2000 : value;
}

static uint32_t gps_net_report_interval_ms(void)
{
    int value = SMARTPET_GPS_REPORT_INTERVAL_MS;

    return (value <= 0) ? 1000U : (uint32_t)value;
}

static uint32_t gps_net_wifi_timeout_ms(void)
{
    int value = SMARTPET_GPS_WIFI_TIMEOUT_MS;

    return (value <= 0) ? 15000U : (uint32_t)value;
}

static uint32_t gps_net_reconnect_min_ms(void)
{
    uint32_t value = (uint32_t)SMARTPET_GPS_RECONNECT_MIN_MS;

    return (value < 100U) ? 500U : value;
}

static uint32_t gps_net_reconnect_max_ms(void)
{
    uint32_t value = (uint32_t)SMARTPET_GPS_RECONNECT_MAX_MS;
    uint32_t minimum = gps_net_reconnect_min_ms();

    return (value < minimum) ? minimum : value;
}

static uint32_t gps_net_stable_connection_ms(void)
{
    int value = SMARTPET_GPS_STABLE_CONNECTION_MS;

    return (value < 1000) ? 30000U : (uint32_t)value;
}

static uint32_t gps_net_next_backoff(uint32_t current, uint32_t maxBackoff)
{
    if (current >= maxBackoff || current > maxBackoff / 2U) {
        return maxBackoff;
    }
    return current * 2U;
}

static bool gps_net_format_utc_timestamp(char *out, size_t capacity)
{
    uint64_t nowMs;
    uint64_t elapsedMs;
    uint64_t utcMs;

    if (!g_utcReady || out == NULL || capacity < 25U) {
        return false;
    }
    nowMs = gps_net_uptime_ms64();
    elapsedMs = (nowMs >= g_utcBaseUptimeMs) ? (nowMs - g_utcBaseUptimeMs) : 0ULL;
    utcMs = g_utcBaseUnixMs + elapsedMs;
    gps_protocol_format_utc_timestamp(utcMs, out, capacity);
    return out[0] != '\0';
}

static void gps_net_observe_utc(const GpsServiceSnapshot *snapshot)
{
    uint64_t rmcUtcMs;

    if (snapshot == NULL || !snapshot->fix.has_last_valid) {
        return;
    }
    if (g_utcReady &&
        snapshot->fix.last_valid_uptime_ms == g_utcRefUptimeMs) {
        return;
    }
    if (!gps_protocol_parse_rmc_utc(snapshot->fix.last_valid_utc_date,
                                    snapshot->fix.last_valid_utc_time,
                                    &rmcUtcMs)) {
        return;
    }
    g_utcBaseUnixMs = rmcUtcMs;
    g_utcBaseUptimeMs = snapshot->fix.last_valid_uptime_ms;
    g_utcRefUptimeMs = snapshot->fix.last_valid_uptime_ms;
    g_utcReady = true;
}

static int gps_net_send_hello(int fd, uint32_t *seq)
{
    GpsProtocolHelloInfo info;
    char timestamp[25];
    const char *timestampArg;
    uint32_t messageSeq;
    int len;

    info.deviceId = SMARTPET_GPS_DEVICE_ID;
    info.deviceName = SMARTPET_GPS_DEVICE_NAME;
    info.model = SMARTPET_GPS_MODEL;
    info.firmwareVersion = SMARTPET_GPS_FIRMWARE_VERSION;
    info.heartbeatIntervalMs = gps_net_heartbeat_interval_ms();

    messageSeq = gps_net_next_seq(seq);
    timestampArg = gps_net_format_utc_timestamp(timestamp, sizeof(timestamp)) ? timestamp : NULL;
    len = gps_protocol_build_hello(&info, messageSeq, timestampArg, g_txFrame,
                                   sizeof(g_txFrame));
    if (len < 0) {
        printf("[GPS-NET][ERROR] hello build failed (check config/device id)\r\n");
        return -1;
    }
    if (sp_tcp_send(fd, g_txFrame, (size_t)len, GPS_NET_SEND_TIMEOUT_MS) != 0) {
        printf("[GPS-NET][ERROR] TX hello failed\r\n");
        return -1;
    }
    printf("[GPS-NET] TX hello seq=%lu device_id=%s time_synced=%d\r\n",
           (unsigned long)messageSeq, SMARTPET_GPS_DEVICE_ID,
           timestampArg != NULL ? 1 : 0);
    return 0;
}

static int gps_net_send_heartbeat(int fd, uint32_t *seq)
{
    char timestamp[25];
    const char *timestampArg;
    uint32_t messageSeq;
    uint64_t uptimeMs;
    int len;

    messageSeq = gps_net_next_seq(seq);
    uptimeMs = gps_net_uptime_ms64();
    timestampArg = gps_net_format_utc_timestamp(timestamp, sizeof(timestamp)) ? timestamp : NULL;
    len = gps_protocol_build_heartbeat(SMARTPET_GPS_DEVICE_ID, messageSeq,
                                       timestampArg, uptimeMs, g_txFrame,
                                       sizeof(g_txFrame));
    if (len < 0) {
        printf("[GPS-NET][ERROR] heartbeat build failed\r\n");
        return -1;
    }
    if (sp_tcp_send(fd, g_txFrame, (size_t)len, GPS_NET_SEND_TIMEOUT_MS) != 0) {
        printf("[GPS-NET][ERROR] TX heartbeat failed\r\n");
        return -1;
    }
    printf("[GPS-NET] TX heartbeat seq=%lu uptime_ms=%lu time_synced=%d\r\n",
           (unsigned long)messageSeq, (unsigned long)uptimeMs,
           timestampArg != NULL ? 1 : 0);
    return 0;
}

static void gps_net_fetch_snapshot(GpsServiceSnapshot *snapshot)
{
    memset(snapshot, 0, sizeof(*snapshot));
    if (!gps_service_get_snapshot(snapshot)) {
        snapshot->init_status = GPS_SERVICE_ERR_NOT_READY;
        snapshot->uart_ready = false;
        snapshot->fix.state = GPS_FIX_STATE_UNAVAILABLE;
        snapshot->fix.valid = false;
    }
}

static void gps_net_snapshot_payload(const GpsServiceSnapshot *snapshot,
                                     bool *valid, const char **status,
                                     double *latitude, double *longitude)
{
    *valid = false;
    *status = "unavailable";
    *latitude = 0.0;
    *longitude = 0.0;

    if (snapshot == NULL) {
        return;
    }

    if (snapshot->fix.state == GPS_FIX_STATE_FIXED && snapshot->fix.valid &&
        snapshot->fix.latitude >= -90.0 && snapshot->fix.latitude <= 90.0 &&
        snapshot->fix.longitude >= -180.0 && snapshot->fix.longitude <= 180.0) {
        *valid = true;
        *status = "fixed";
        *latitude = snapshot->fix.latitude;
        *longitude = snapshot->fix.longitude;
        return;
    }

    switch (snapshot->fix.state) {
    case GPS_FIX_STATE_SEARCHING:
        *status = "searching";
        break;
    case GPS_FIX_STATE_NO_FIX:
        *status = "no_fix";
        break;
    case GPS_FIX_STATE_UNAVAILABLE:
        *status = "unavailable";
        break;
    case GPS_FIX_STATE_FIXED:
    default:
        /* Defensive: inconsistent fixed+invalid snapshot never emits coords. */
        *status = "no_fix";
        break;
    }
}

static int gps_net_send_gps(int fd, uint32_t *seq,
                            const GpsServiceSnapshot *snapshot)
{
    bool valid;
    const char *status;
    double latitude;
    double longitude;
    char timestamp[25];
    const char *timestampArg;
    uint32_t messageSeq;
    int len;

    gps_net_snapshot_payload(snapshot, &valid, &status, &latitude, &longitude);
    messageSeq = gps_net_next_seq(seq);
    timestampArg = gps_net_format_utc_timestamp(timestamp, sizeof(timestamp)) ? timestamp : NULL;
    if (valid && timestampArg == NULL) {
        printf("[GPS-NET][ERROR] gps valid=true refused before UTC sync\r\n");
        return -1;
    }
    len = gps_protocol_build_gps(SMARTPET_GPS_DEVICE_ID, messageSeq, timestampArg,
                                 valid, status, latitude, longitude, g_txFrame,
                                 sizeof(g_txFrame));
    if (len < 0) {
        printf("[GPS-NET][ERROR] gps build failed valid=%d status=%s\r\n",
               valid ? 1 : 0, status);
        return -1;
    }
    if (sp_tcp_send(fd, g_txFrame, (size_t)len, GPS_NET_SEND_TIMEOUT_MS) != 0) {
        printf("[GPS-NET][ERROR] TX gps failed\r\n");
        return -1;
    }
    printf("[GPS-NET] TX gps seq=%lu valid=%d status=%s time_synced=%d\r\n",
           (unsigned long)messageSeq, valid ? 1 : 0, status,
           timestampArg != NULL ? 1 : 0);
    return 0;
}

static int gps_net_snapshot_changed(const GpsServiceSnapshot *previous,
                                    const GpsServiceSnapshot *current)
{
    if (previous->init_status != current->init_status ||
        previous->uart_ready != current->uart_ready ||
        previous->fix.state != current->fix.state ||
        previous->fix.valid != current->fix.valid) {
        return 1;
    }
    if (previous->fix.valid &&
        (previous->fix.latitude != current->fix.latitude ||
         previous->fix.longitude != current->fix.longitude)) {
        return 1;
    }
    return 0;
}

static int gps_net_run_session(int fd)
{
    char rxBuffer[GPS_NET_RX_CHUNK];
    uint32_t seq = 0U;
    uint32_t heartbeatMs = (uint32_t)gps_net_heartbeat_interval_ms();
    uint32_t reportMs = gps_net_report_interval_ms();
    uint32_t nextHeartbeat;
    uint32_t nextReport;
    uint32_t now;
    GpsServiceSnapshot current;
    GpsServiceSnapshot previous;
    bool havePrevious = false;
    bool sentSyncedAfterUtc;

    gps_net_fetch_snapshot(&current);
    gps_net_observe_utc(&current);
    sentSyncedAfterUtc = g_utcReady;
    if (!g_utcReady) {
        printf("[GPS-NET] TCP session started before reliable GPS UTC; time_synced=false\r\n");
    }
    if (gps_net_send_hello(fd, &seq) != 0) {
        return -1;
    }

    /* Send the current snapshot immediately after hello (including invalid). */
    if (gps_net_send_gps(fd, &seq, &current) != 0) {
        return -1;
    }
    previous = current;
    havePrevious = true;

    now = gps_net_uptime_ms32();
    nextHeartbeat = now + heartbeatMs;
    nextReport = now + reportMs;

    for (;;) {
        size_t drained = 0U;
        int received;

        /* No command protocol is implemented in step B; drain unexpected RX
         * only to detect peer close/errors without blocking the loop. */
        while (drained < GPS_NET_RX_DRAIN_MAX) {
            received = sp_tcp_recv(fd, rxBuffer, sizeof(rxBuffer));
            if (received > 0) {
                drained += (size_t)received;
                continue;
            }
            if (received < 0) {
                printf("[GPS-NET] TCP peer closed or receive error\r\n");
                return -1;
            }
            break;
        }

        if (!sp_wifi_is_ready()) {
            printf("[GPS-NET] Wi-Fi link/DHCP lost\r\n");
            return -1;
        }

        now = gps_net_uptime_ms32();
        if (gps_net_time_reached(now, nextHeartbeat)) {
            if (gps_net_send_heartbeat(fd, &seq) != 0) {
                return -1;
            }
            nextHeartbeat = now + heartbeatMs;
        }

        gps_net_fetch_snapshot(&current);
        gps_net_observe_utc(&current);
        if (g_utcReady && !sentSyncedAfterUtc) {
            /* First reliable RMC A UTC: immediately switch subsequent frames to real UTC timestamps. */
            printf("[GPS-NET] reliable GPS UTC available; switching to real timestamps\r\n");
            if (gps_net_send_gps(fd, &seq, &current) != 0) {
                return -1;
            }
            sentSyncedAfterUtc = true;
            previous = current;
            havePrevious = true;
            nextReport = now + reportMs;
        } else if (gps_net_time_reached(now, nextReport) ||
                   !havePrevious ||
                   gps_net_snapshot_changed(&previous, &current)) {
            if (gps_net_send_gps(fd, &seq, &current) != 0) {
                return -1;
            }
            previous = current;
            havePrevious = true;
            nextReport = now + reportMs;
        }

        gps_net_sleep_ms(GPS_NET_POLL_MS);
    }
}

void gps_network_service_task(void)
{
    uint32_t minBackoff = gps_net_reconnect_min_ms();
    uint32_t maxBackoff = gps_net_reconnect_max_ms();
    uint32_t stableMs = gps_net_stable_connection_ms();
    uint32_t backoff = minBackoff;
    uint32_t wifiTimeoutMs = gps_net_wifi_timeout_ms();
    int port = SMARTPET_GPS_SERVER_PORT;

    printf("[GPS-NET] task started device_id=%s server=%s:%d heartbeat=%dms report=%lums stable=%lums\r\n",
           SMARTPET_GPS_DEVICE_ID, SMARTPET_GPS_SERVER_HOST, port,
           gps_net_heartbeat_interval_ms(),
           (unsigned long)gps_net_report_interval_ms(),
           (unsigned long)stableMs);

    if (!sp_wifi_ssid_is_configured(SMARTPET_GPS_WIFI_SSID)) {
        printf("[GPS-NET][ERROR] Wi-Fi SSID not configured; create "
               "smartpet_gps_config.h from smartpet_gps_config.example.h "
               "and rebuild; network stays offline, GPS task continues\r\n");
        return;
    }
    if (SMARTPET_GPS_SERVER_HOST[0] == '\0' || port <= 0 ||
        port > GPS_NET_TCP_PORT_MAX) {
        printf("[GPS-NET][ERROR] invalid server host/port configuration; "
               "network stays offline, GPS task continues\r\n");
        return;
    }

    for (;;) {
        int wifiResult;
        int fd;
        uint32_t sessionStartMs;
        uint32_t sessionDurationMs;

        if (!sp_wifi_is_ready()) {
            wifiResult = sp_wifi_connect(SMARTPET_GPS_WIFI_SSID,
                                         SMARTPET_GPS_WIFI_PASSWORD,
                                         wifiTimeoutMs);
            if (wifiResult != SP_WIFI_OK) {
                printf("[GPS-NET][ERROR] Wi-Fi connect failed: %s, retry in %lums\r\n",
                       sp_wifi_result_name(wifiResult),
                       (unsigned long)backoff);
                gps_net_sleep_ms(backoff);
                backoff = gps_net_next_backoff(backoff, maxBackoff);
                continue;
            }
            printf("[GPS-NET] Wi-Fi associated and DHCP bound\r\n");
        }

        /* Connect before first GPS RMC A UTC; session sends explicit time_synced=false
         * envelopes until reliable UTC becomes available, never fabricating a timestamp. */
        fd = sp_tcp_connect(SMARTPET_GPS_SERVER_HOST, (uint16_t)port);
        if (fd < 0) {
            printf("[GPS-NET][ERROR] TCP connect %s:%d failed, retry in %lums\r\n",
                   SMARTPET_GPS_SERVER_HOST, port, (unsigned long)backoff);
            gps_net_sleep_ms(backoff);
            backoff = gps_net_next_backoff(backoff, maxBackoff);
            continue;
        }

        printf("[GPS-NET] TCP client connected to %s:%d\r\n",
               SMARTPET_GPS_SERVER_HOST, port);
        sessionStartMs = gps_net_uptime_ms32();
        (void)gps_net_run_session(fd);
        sessionDurationMs = gps_net_uptime_ms32() - sessionStartMs;
        sp_tcp_close(fd);
        if (sessionDurationMs >= stableMs) {
            backoff = minBackoff;
            printf("[GPS-NET] stable session ended after %lums; reconnect in %lums\r\n",
                   (unsigned long)sessionDurationMs,
                   (unsigned long)backoff);
        } else {
            printf("[GPS-NET] session ended after %lums (unstable); reconnect in %lums\r\n",
                   (unsigned long)sessionDurationMs,
                   (unsigned long)backoff);
        }
        gps_net_sleep_ms(backoff);
        if (sessionDurationMs < stableMs) {
            backoff = gps_net_next_backoff(backoff, maxBackoff);
        }
    }
}
