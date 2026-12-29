/*
 * SmartPet network service: Wi-Fi station, TCP client session, JSON framing,
 * hello/heartbeat/telemetry/events and command ACK execution.
 */

#include "network_service.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "business_service.h"
#include "cmsis_os2.h"
#include "smartpet_protocol.h"
#include "smartpet_tcp.h"
#include "smartpet_wifi.h"

#if defined(__has_include)
# if __has_include("smartpet_config.h")
#  include "smartpet_config.h"
# endif
#endif
#include "smartpet_config.example.h"

#define SP_NET_MODEL_NAME             "BearPi-HM Nano 2 + E53_IA1"
#define SP_NET_RX_CHUNK               512
#define SP_NET_POLL_MS                20u
#define SP_NET_SEND_TIMEOUT_MS        1500u
#define SP_NET_TCP_PORT_MAX           65535

static SpProtocolFramer g_framer;
static SpProtocolAckCache g_ackCache;
static char g_txFrame[SP_PROTOCOL_ACK_CACHE_FRAME];

static uint32_t sp_net_now_ms(void)
{
    uint32_t freq = osKernelGetTickFreq();
    uint32_t ticks = osKernelGetTickCount();

    if (freq == 0u) {
        freq = 100u;
    }
    return (uint32_t)(((uint64_t)ticks * 1000u) / (uint64_t)freq);
}

static uint64_t sp_net_uptime_ms(void)
{
    return (uint64_t)sp_net_now_ms();
}

static void sp_net_sleep_ms(uint32_t ms)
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

static int sp_net_time_reached(uint32_t now, uint32_t due)
{
    return (int32_t)(now - due) >= 0;
}

static uint32_t sp_net_next_seq(uint32_t *seq)
{
    (*seq)++;
    if (*seq == 0u) {
        *seq = 1u;
    }
    return *seq;
}

static void sp_net_timestamp_now(char *out)
{
    sp_protocol_format_timestamp(sp_net_uptime_ms(), out, 25u);
    if (out[0] == '\0') {
        /* Defensive fallback; format is deterministic for a 25-byte buffer. */
        memcpy(out, "1970-01-01T00:00:00.000Z", 25u);
    }
}

static int sp_net_heartbeat_interval_ms(void)
{
    int value = SMARTPET_HEARTBEAT_INTERVAL_MS;

    return (value < 50 || value > 3600000) ? 2000 : value;
}

static uint32_t sp_net_telemetry_interval_ms(void)
{
    int value = SMARTPET_TELEMETRY_INTERVAL_MS;

    return (value <= 0) ? 1000u : (uint32_t)value;
}

static uint32_t sp_net_reconnect_min_ms(void)
{
    uint32_t value = (uint32_t)SMARTPET_RECONNECT_MIN_MS;

    return (value < 100u) ? 500u : value;
}

static uint32_t sp_net_reconnect_max_ms(void)
{
    uint32_t value = (uint32_t)SMARTPET_RECONNECT_MAX_MS;
    uint32_t minimum = sp_net_reconnect_min_ms();

    return (value < minimum) ? minimum : value;
}

static void sp_net_to_protocol_snapshot(const SpBusinessSnapshot *source,
                                        SpProtocolStateSnapshot *target)
{
    target->mode = source->mode;
    target->lightOn = source->lightOn;
    target->motorOn = source->motorOn;
    target->thresholds = source->thresholds;
}

static int sp_net_send_tx(int fd, int len, const char *what)
{
    if (len <= 0) {
        printf("[NET][ERROR] TX %s build failed\r\n", what);
        return -1;
    }
    if (sp_tcp_send(fd, g_txFrame, (size_t)len, SP_NET_SEND_TIMEOUT_MS) != 0) {
        printf("[NET][ERROR] TX %s failed\r\n", what);
        return -1;
    }
    return 0;
}

static int sp_net_send_hello(int fd, uint32_t *seq)
{
    SpBusinessSnapshot business;
    SpProtocolStateSnapshot state;
    SpProtocolHelloInfo info;
    char timestamp[25];
    uint32_t messageSeq;
    int len;

    sp_business_service_snapshot(&business);
    sp_net_to_protocol_snapshot(&business, &state);
    info.deviceName = SMARTPET_DEVICE_NAME;
    info.model = SP_NET_MODEL_NAME;
    info.firmwareVersion = SMARTPET_FIRMWARE_VERSION;
    info.heartbeatIntervalMs = sp_net_heartbeat_interval_ms();
    messageSeq = sp_net_next_seq(seq);
    sp_net_timestamp_now(timestamp);
    len = sp_protocol_build_hello(SMARTPET_DEVICE_ID, messageSeq, timestamp, &info, &state,
                                  g_txFrame, sizeof(g_txFrame));
    if (len < 0) {
        printf("[NET][ERROR] hello build failed (check config/device id)\r\n");
        return -1;
    }
    if (sp_net_send_tx(fd, len, "hello") != 0) {
        return -1;
    }
    printf("[NET] TX hello seq=%lu mode=%s light=%s motor=%s\r\n",
           (unsigned long)messageSeq, sp_business_mode_name(business.mode),
           business.lightOn ? "ON" : "OFF", business.motorOn ? "ON" : "OFF");
    return 0;
}

static int sp_net_send_heartbeat(int fd, uint32_t *seq)
{
    char timestamp[25];
    uint32_t messageSeq = sp_net_next_seq(seq);
    uint64_t uptimeMs = sp_net_uptime_ms();
    int len;

    sp_net_timestamp_now(timestamp);
    len = sp_protocol_build_heartbeat(SMARTPET_DEVICE_ID, messageSeq, timestamp, uptimeMs,
                                      g_txFrame, sizeof(g_txFrame));
    if (len < 0) {
        printf("[NET][ERROR] heartbeat build failed\r\n");
        return -1;
    }
    if (sp_net_send_tx(fd, len, "heartbeat") != 0) {
        return -1;
    }
    printf("[NET] TX heartbeat seq=%lu uptime_ms=%lu\r\n",
           (unsigned long)messageSeq, (unsigned long)(uint32_t)uptimeMs);
    return 0;
}

static int sp_net_send_telemetry(int fd, uint32_t *seq, const SpBusinessSnapshot *sample)
{
    char timestamp[25];
    uint32_t messageSeq = sp_net_next_seq(seq);
    int len;

    if (!sample->sampleValid) {
        return 0;
    }
    sp_net_timestamp_now(timestamp);
    len = sp_protocol_build_telemetry(SMARTPET_DEVICE_ID, messageSeq, timestamp,
                                      (double)sample->temperatureC, (double)sample->humidityPct,
                                      (double)sample->lightLux, g_txFrame, sizeof(g_txFrame));
    if (len < 0) {
        printf("[NET][ERROR] telemetry skipped: invalid sensor values\r\n");
        return 0;
    }
    if (sp_net_send_tx(fd, len, "telemetry") != 0) {
        return -1;
    }
    printf("[NET] TX telemetry seq=%lu sample_seq=%lu\r\n",
           (unsigned long)messageSeq, (unsigned long)sample->sampleSeq);
    return 0;
}

static int sp_net_send_status(int fd, uint32_t *seq, const char *reasonCode,
                              const char *const *changed, size_t changedCount,
                              const SpProtocolStateSnapshot *state)
{
    char timestamp[25];
    uint32_t messageSeq = sp_net_next_seq(seq);
    int len;

    sp_net_timestamp_now(timestamp);
    len = sp_protocol_build_status(SMARTPET_DEVICE_ID, messageSeq, timestamp, reasonCode,
                                   changed, changedCount, state, g_txFrame, sizeof(g_txFrame));
    if (len < 0) {
        printf("[NET][ERROR] status build failed reason=%s\r\n", reasonCode);
        return -1;
    }
    if (sp_net_send_tx(fd, len, "status") != 0) {
        return -1;
    }
    printf("[NET] TX status seq=%lu reason=%s\r\n",
           (unsigned long)messageSeq, reasonCode);
    return 0;
}

static int sp_net_send_event(int fd, uint32_t *seq, const SpProtocolEventInfo *event)
{
    char timestamp[25];
    uint32_t messageSeq = sp_net_next_seq(seq);
    int len;

    sp_net_timestamp_now(timestamp);
    len = sp_protocol_build_event(SMARTPET_DEVICE_ID, messageSeq, timestamp, event,
                                  g_txFrame, sizeof(g_txFrame));
    if (len < 0) {
        printf("[NET][ERROR] event build failed event=%s\r\n", event->event);
        return -1;
    }
    if (sp_net_send_tx(fd, len, "event") != 0) {
        return -1;
    }
    printf("[NET] TX event seq=%lu event=%s active=%d\r\n",
           (unsigned long)messageSeq, event->event, event->hasActive ? event->active : -1);
    return 0;
}

static int sp_net_handle_business_event(int fd, uint32_t *seq, const SpBusinessEvent *event,
                                        const SpBusinessSnapshot *business)
{
    SpProtocolStateSnapshot state;
    SpProtocolEventInfo info;

    sp_net_to_protocol_snapshot(business, &state);
    memset(&info, 0, sizeof(info));

    switch (event->type) {
    case SP_BUSINESS_EVENT_KEY_SHORT: {
        const char *changed[] = { "mode" };

        info.event = "button_short_press";
        info.hasActive = 1;
        info.active = 1;
        info.hasMode = 1;
        info.mode = event->mode;
        info.hasOutputs = 1;
        info.lightOn = event->lightOn;
        info.motorOn = event->motorOn;
        info.message = "GPIO3 short press toggles AUTO/MANUAL";
        if (sp_net_send_event(fd, seq, &info) != 0) {
            return -1;
        }
        return sp_net_send_status(fd, seq, "KEY_SHORT_PRESS", changed, 1u, &state);
    }
    case SP_BUSINESS_EVENT_KEY_LONG: {
        const char *changed[2];
        size_t count = 1u;

        info.event = "button_long_press";
        info.hasActive = 1;
        info.active = 1;
        info.hasMode = 1;
        info.mode = event->mode;
        info.hasOutputs = 1;
        info.lightOn = event->lightOn;
        info.motorOn = event->motorOn;
        info.message = "GPIO3 long press enters MANUAL and toggles light";
        if (sp_net_send_event(fd, seq, &info) != 0) {
            return -1;
        }
        changed[0] = "mode";
        if (event->lightRequested && event->lightRequestOk) {
            changed[count++] = "light_on";
        }
        return sp_net_send_status(fd, seq, "KEY_LONG_TOGGLE_LIGHT", changed, count, &state);
    }
    case SP_BUSINESS_EVENT_AUTO_LIGHT_ON: {
        const char *changed[] = { "light_on" };
        return sp_net_send_status(fd, seq, "AUTO_LIGHT_ON_LOW_LUX", changed, 1u, &state);
    }
    case SP_BUSINESS_EVENT_AUTO_LIGHT_OFF: {
        const char *changed[] = { "light_on" };
        return sp_net_send_status(fd, seq, "AUTO_LIGHT_OFF_RECOVERED", changed, 1u, &state);
    }
    case SP_BUSINESS_EVENT_AUTO_MOTOR_ON: {
        const char *changed[] = { "motor_on" };
        return sp_net_send_status(fd, seq, "AUTO_MOTOR_ON_ENV_HIGH", changed, 1u, &state);
    }
    case SP_BUSINESS_EVENT_AUTO_MOTOR_OFF: {
        const char *changed[] = { "motor_on" };
        return sp_net_send_status(fd, seq, "AUTO_MOTOR_OFF_RECOVERED", changed, 1u, &state);
    }
    case SP_BUSINESS_EVENT_SENSOR_FAULT:
    case SP_BUSINESS_EVENT_SENSOR_RECOVERED: {
        int anyFault = (business->sht30Fault || business->bh1750Fault) ? 1 : 0;

        info.event = "sensor_anomaly";
        info.hasActive = 1;
        info.active = anyFault;
        info.sensor = (event->sensor == 0) ? "sht30" : "bh1750";
        if (anyFault) {
            info.message = (event->sensor == 0) ? "SHT30 sensor fault" : "BH1750 sensor fault";
        } else {
            info.message = "Sensors recovered";
        }
        return sp_net_send_event(fd, seq, &info);
    }
    default:
        return 0;
    }
}

static int sp_net_drain_events(int fd, uint32_t *seq)
{
    SpBusinessEvent event;

    while (sp_business_service_pop_event(&event)) {
        SpBusinessSnapshot business;

        sp_business_service_snapshot(&business);
        if (sp_net_handle_business_event(fd, seq, &event, &business) != 0) {
            return -1;
        }
    }
    return 0;
}

static int sp_net_process_command(int fd, uint32_t *seq, const char *frame, size_t frameLen)
{
    SpProtocolCommand command;
    SpProtocolParseResult parsed;
    SpProtocolStateSnapshot state;
    SpBusinessSnapshot business;
    SpBusinessCommandResult commandResult;
    const char *cachedFrame;
    const char *ackStatus = "rejected";
    const char *errorCode = "";
    const char *errorMessage = "";
    const char *reason = NULL;
    const char *changed[2] = { NULL, NULL };
    size_t changedCount = 0u;
    size_t cachedLen = 0u;
    int success = 0;
    int len;
    uint32_t messageSeq;
    char timestamp[25];

    parsed = sp_protocol_parse_command(frame, frameLen, SMARTPET_DEVICE_ID, &command);
    if (parsed != SP_PROTOCOL_PARSE_OK) {
        printf("[NET][RX] frame rejected error=%s\r\n", sp_protocol_parse_result_name(parsed));
        return 0;
    }
    printf("[NET][RX] command request_id=%s command=%s\r\n",
           command.requestId, command.command);

    cachedFrame = sp_protocol_ack_cache_get(&g_ackCache, command.requestId, &cachedLen);
    if (cachedFrame != NULL) {
        messageSeq = sp_net_next_seq(seq);
        sp_net_timestamp_now(timestamp);
        len = sp_protocol_refresh_cached_ack(cachedFrame, cachedLen, SMARTPET_DEVICE_ID,
                                             messageSeq, timestamp, g_txFrame, sizeof(g_txFrame));
        if (len < 0) {
            printf("[NET][ERROR] duplicate ack rebuild failed request_id=%s\r\n", command.requestId);
            return 0;
        }
        if (sp_net_send_tx(fd, len, "duplicate ack") != 0) {
            return -1;
        }
        printf("[NET] duplicate request_id=%s replay ack seq=%lu\r\n",
               command.requestId, (unsigned long)messageSeq);
        return 0;
    }

    if (command.type == SP_PROTOCOL_CMD_UNKNOWN) {
        errorCode = "UNKNOWN_COMMAND";
        errorMessage = "Unknown command";
    } else if (!command.paramsValid) {
        errorCode = "INVALID_PARAMS";
        errorMessage = command.paramError[0] != '\0' ? command.paramError : "Invalid command params";
    } else {
        switch (command.type) {
        case SP_PROTOCOL_CMD_SET_MODE:
            commandResult = sp_business_service_set_mode(command.mode);
            if (commandResult == SP_BUSINESS_CMD_OK) {
                success = 1;
                ackStatus = "completed";
                reason = "CMD_SET_MODE";
                changed[0] = "mode";
                changedCount = 1u;
            } else if (commandResult == SP_BUSINESS_CMD_INVALID_PARAMS) {
                errorCode = "INVALID_PARAMS";
                errorMessage = "mode must be auto or manual";
            } else {
                ackStatus = "failed";
                errorCode = "SERVICE_NOT_READY";
                errorMessage = "Business service unavailable";
            }
            break;
        case SP_PROTOCOL_CMD_SET_LIGHT:
            commandResult = sp_business_service_set_light(command.on);
            if (commandResult == SP_BUSINESS_CMD_OK) {
                success = 1;
                ackStatus = "completed";
                reason = "CMD_SET_LIGHT";
                changed[0] = "light_on";
                changedCount = 1u;
            } else if (commandResult == SP_BUSINESS_CMD_MODE_CONFLICT) {
                errorCode = "MODE_CONFLICT";
                errorMessage = "AUTO mode rejects manual control; switch to MANUAL first";
            } else {
                ackStatus = "failed";
                errorCode = "HARDWARE_ERROR";
                errorMessage = "Light GPIO control failed; state kept unchanged";
            }
            break;
        case SP_PROTOCOL_CMD_SET_MOTOR:
            commandResult = sp_business_service_set_motor(command.on);
            if (commandResult == SP_BUSINESS_CMD_OK) {
                success = 1;
                ackStatus = "completed";
                reason = "CMD_SET_MOTOR";
                changed[0] = "motor_on";
                changedCount = 1u;
            } else if (commandResult == SP_BUSINESS_CMD_MODE_CONFLICT) {
                errorCode = "MODE_CONFLICT";
                errorMessage = "AUTO mode rejects manual control; switch to MANUAL first";
            } else {
                ackStatus = "failed";
                errorCode = "HARDWARE_ERROR";
                errorMessage = "Motor GPIO control failed; state kept unchanged";
            }
            break;
        case SP_PROTOCOL_CMD_SET_THRESHOLDS:
            commandResult = sp_business_service_set_thresholds(&command.thresholds);
            if (commandResult == SP_BUSINESS_CMD_OK) {
                success = 1;
                ackStatus = "completed";
                reason = "CMD_SET_THRESHOLDS";
                changed[0] = "thresholds";
                changedCount = 1u;
            } else if (commandResult == SP_BUSINESS_CMD_INVALID_PARAMS) {
                errorCode = "INVALID_PARAMS";
                errorMessage = "Invalid thresholds";
            } else {
                ackStatus = "failed";
                errorCode = "SERVICE_NOT_READY";
                errorMessage = "Business service unavailable";
            }
            break;
        case SP_PROTOCOL_CMD_FEED:
        case SP_PROTOCOL_CMD_REFILL:
            errorCode = "NO_FEEDER";
            errorMessage = "Hardware has no feeder";
            break;
        default:
            errorCode = "UNKNOWN_COMMAND";
            errorMessage = "Unknown command";
            break;
        }
    }

    sp_business_service_snapshot(&business);
    sp_net_to_protocol_snapshot(&business, &state);
    messageSeq = sp_net_next_seq(seq);
    sp_net_timestamp_now(timestamp);
    len = sp_protocol_build_ack(SMARTPET_DEVICE_ID, messageSeq, timestamp, command.requestId,
                                command.command, success, ackStatus,
                                success ? "" : errorCode, success ? "" : errorMessage,
                                &state, g_txFrame, sizeof(g_txFrame));
    if (len < 0) {
        printf("[NET][ERROR] ack build failed request_id=%s\r\n", command.requestId);
        return 0;
    }
    if (sp_protocol_ack_cache_put(&g_ackCache, command.requestId, g_txFrame, (size_t)len) != 0) {
        printf("[NET][ERROR] ack cache put failed request_id=%s\r\n", command.requestId);
    }
    if (sp_net_send_tx(fd, len, "ack") != 0) {
        return -1;
    }
    printf("[NET] TX ack seq=%lu request_id=%s command=%s success=%d status=%s error_code=%s\r\n",
           (unsigned long)messageSeq, command.requestId, command.command, success,
           ackStatus, success ? "" : errorCode);

    if (success && reason != NULL) {
        if (sp_net_send_status(fd, seq, reason, changed, changedCount, &state) != 0) {
            return -1;
        }
    }
    return 0;
}

static int sp_net_run_session(int fd)
{
    char rxBuffer[SP_NET_RX_CHUNK];
    uint32_t seq = 0u;
    uint32_t nextHeartbeat;
    uint32_t nextTelemetry;
    uint32_t lastSentSampleSeq = 0u;
    uint32_t heartbeatMs = (uint32_t)sp_net_heartbeat_interval_ms();
    uint32_t telemetryMs = sp_net_telemetry_interval_ms();
    int haveSentSample = 0;
    uint32_t now;

    sp_protocol_framer_reset(&g_framer);
    sp_protocol_ack_cache_init(&g_ackCache);
    sp_business_service_clear_events();

    if (sp_net_send_hello(fd, &seq) != 0) {
        return -1;
    }
    now = sp_net_now_ms();
    nextHeartbeat = now + heartbeatMs;
    nextTelemetry = now;

    for (;;) {
        int received;

        while ((received = sp_tcp_recv(fd, rxBuffer, sizeof(rxBuffer))) > 0) {
            int i;

            for (i = 0; i < received; i++) {
                int frameResult = sp_protocol_framer_put(&g_framer, rxBuffer[i]);
                if (frameResult == 1) {
                    if (sp_net_process_command(fd, &seq, g_framer.line, g_framer.len) != 0) {
                        return -1;
                    }
                } else if (frameResult < 0) {
                    printf("[NET][ERROR] frame exceeds %d bytes, discarded until newline\r\n",
                           SP_PROTOCOL_MAX_FRAME_BYTES);
                }
            }
        }
        if (received < 0) {
            printf("[NET] TCP peer closed or receive error\r\n");
            return -1;
        }
        if (!sp_wifi_is_associated()) {
            printf("[NET] Wi-Fi association lost\r\n");
            return -1;
        }

        if (sp_net_drain_events(fd, &seq) != 0) {
            return -1;
        }

        now = sp_net_now_ms();
        if (sp_net_time_reached(now, nextHeartbeat)) {
            if (sp_net_send_heartbeat(fd, &seq) != 0) {
                return -1;
            }
            nextHeartbeat = now + heartbeatMs;
        }

        if (sp_net_time_reached(now, nextTelemetry)) {
            SpBusinessSnapshot sample;

            sp_business_service_snapshot(&sample);
            if (sample.sampleValid && sample.sampleSeq != 0u
                && (!haveSentSample || sample.sampleSeq != lastSentSampleSeq)) {
                if (sp_net_send_telemetry(fd, &seq, &sample) != 0) {
                    return -1;
                }
                haveSentSample = 1;
                lastSentSampleSeq = sample.sampleSeq;
                nextTelemetry = now + telemetryMs;
            } else {
                /* Poll for the next valid sample without spinning hard. */
                nextTelemetry = now + 100u;
            }
        }
        sp_net_sleep_ms(SP_NET_POLL_MS);
    }
}

void sp_network_service_task(void)
{
    uint32_t minBackoff = sp_net_reconnect_min_ms();
    uint32_t maxBackoff = sp_net_reconnect_max_ms();
    uint32_t backoff = minBackoff;
    int port = SMARTPET_SERVER_PORT;

    printf("[NET] stage2 section5 network task started, waiting for self-test\r\n");
    while (!sp_business_service_is_ready()) {
        sp_net_sleep_ms(100u);
    }

    printf("[NET] config device_id=%s ssid=%s server=%s:%d heartbeat=%dms telemetry=%lums\r\n",
           SMARTPET_DEVICE_ID, SMARTPET_WIFI_SSID, SMARTPET_SERVER_HOST, port,
           sp_net_heartbeat_interval_ms(),
           (unsigned long)sp_net_telemetry_interval_ms());

    if (!sp_wifi_ssid_is_configured(SMARTPET_WIFI_SSID)) {
        printf("[NET][ERROR] Wi-Fi SSID not configured; create smartpet_config.h "
               "from smartpet_config.example.h and rebuild\r\n");
        return;
    }
    if (SMARTPET_SERVER_HOST[0] == '\0' || port <= 0 || port > SP_NET_TCP_PORT_MAX) {
        printf("[NET][ERROR] invalid server host/port configuration\r\n");
        return;
    }

    for (;;) {
        int wifiResult;
        int fd;

        if (!sp_wifi_is_ready()) {
            wifiResult = sp_wifi_connect(SMARTPET_WIFI_SSID, SMARTPET_WIFI_PASSWORD,
                                         (uint32_t)SMARTPET_WIFI_TIMEOUT_MS);
            if (wifiResult != SP_WIFI_OK) {
                printf("[NET][ERROR] Wi-Fi connect failed: %s, retry in %lums\r\n",
                       sp_wifi_result_name(wifiResult), (unsigned long)backoff);
                sp_net_sleep_ms(backoff);
                backoff *= 2u;
                if (backoff > maxBackoff) {
                    backoff = maxBackoff;
                }
                continue;
            }
            printf("[NET] Wi-Fi associated and DHCP bound\r\n");
        }

        fd = sp_tcp_connect(SMARTPET_SERVER_HOST, (uint16_t)port);
        if (fd < 0) {
            printf("[NET][ERROR] TCP connect %s:%d failed, retry in %lums\r\n",
                   SMARTPET_SERVER_HOST, port, (unsigned long)backoff);
            sp_net_sleep_ms(backoff);
            backoff *= 2u;
            if (backoff > maxBackoff) {
                backoff = maxBackoff;
            }
            continue;
        }

        printf("[NET] TCP client connected to %s:%d\r\n", SMARTPET_SERVER_HOST, port);
        backoff = minBackoff;
        (void)sp_net_run_session(fd);
        sp_tcp_close(fd);
        printf("[NET] session ended; reconnect in %lums\r\n", (unsigned long)backoff);
        sp_net_sleep_ms(backoff);
    }
}
