/*
 * Host unit tests for SmartPet stage 2 section 5 protocol layer:
 * framer, timestamp, builders, command validation, duplicate ACK cache.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "smartpet_protocol.h"

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond) do { \
    g_checks++; \
    if (!(cond)) { \
        g_failures++; \
        printf("FAIL line %d: %s\n", __LINE__, #cond); \
    } \
} while (0)

static const cJSON *obj_get(const cJSON *object, const char *key)
{
    return cJSON_IsObject(object) ? cJSON_GetObjectItemCaseSensitive(object, key) : NULL;
}

static int text_is(const cJSON *object, const char *key, const char *expected)
{
    const cJSON *item = obj_get(object, key);
    return cJSON_IsString(item) && strcmp(item->valuestring, expected) == 0;
}

static int bool_is(const cJSON *object, const char *key, int expected)
{
    const cJSON *item = obj_get(object, key);
    return cJSON_IsBool(item) && ((cJSON_IsTrue(item) ? 1 : 0) == (expected ? 1 : 0));
}

static int number_near(const cJSON *object, const char *key, double expected)
{
    const cJSON *item = obj_get(object, key);
    double diff;

    if (!cJSON_IsNumber(item)) {
        return 0;
    }
    diff = item->valuedouble - expected;
    if (diff < 0.0) {
        diff = -diff;
    }
    return diff <= 0.0001;
}

static SpProtocolStateSnapshot default_state(void)
{
    SpProtocolStateSnapshot state;

    state.mode = SP_MODE_AUTO;
    state.lightOn = 0;
    state.motorOn = 0;
    state.thresholds.tempLowC = 10.0f;
    state.thresholds.tempHighC = 30.0f;
    state.thresholds.tempHysteresisC = 1.0f;
    state.thresholds.humidityLowPct = 25.0f;
    state.thresholds.humidityHighPct = 70.0f;
    state.thresholds.humidityHysteresisPct = 5.0f;
    state.thresholds.lightOnBelowLux = 150.0f;
    state.thresholds.lightOffAboveLux = 300.0f;
    return state;
}

static const char *const kTimestamp = "2026-12-24T12:00:00.000Z";

static void test_timestamp(void)
{
    char out[25];
    double nonLeap = (double)(20u * 365u + 5u) * 86400000.0; /* 1990-01-01 */

    sp_protocol_format_timestamp(0u, out, sizeof(out));
    CHECK(strcmp(out, "1970-01-01T00:00:00.000Z") == 0);
    CHECK(sp_protocol_validate_timestamp(out) == 1);

    sp_protocol_format_timestamp(1001u, out, sizeof(out));
    CHECK(strcmp(out, "1970-01-01T00:00:01.001Z") == 0);
    CHECK(sp_protocol_validate_timestamp(out) == 1);

    sp_protocol_format_timestamp(3661001u, out, sizeof(out));
    CHECK(strcmp(out, "1970-01-01T01:01:01.001Z") == 0);

    sp_protocol_format_timestamp(86400000u, out, sizeof(out));
    CHECK(strcmp(out, "1970-01-02T00:00:00.000Z") == 0);

    sp_protocol_format_timestamp((uint64_t)nonLeap, out, sizeof(out));
    CHECK(strcmp(out, "1990-01-01T00:00:00.000Z") == 0);
    CHECK(sp_protocol_validate_timestamp(out) == 1);

    sp_protocol_format_timestamp((uint64_t)10957u * 86400000u, out, sizeof(out));
    CHECK(strcmp(out, "2000-01-01T00:00:00.000Z") == 0);

    CHECK(sp_protocol_validate_timestamp("2026-12-24T12:34:56Z") == 1);
    CHECK(sp_protocol_validate_timestamp("2026-12-24T12:34:56.789Z") == 1);
    CHECK(sp_protocol_validate_timestamp("2026-12-24T12:34:56.123456789+08:00") == 1);
    CHECK(sp_protocol_validate_timestamp("2024-02-29T23:59:59-05:30") == 1);
    CHECK(sp_protocol_validate_timestamp("2026-02-29T00:00:00Z") == 0);
    CHECK(sp_protocol_validate_timestamp("2026-13-01T00:00:00Z") == 0);
    CHECK(sp_protocol_validate_timestamp("2026-04-31T00:00:00Z") == 0);
    CHECK(sp_protocol_validate_timestamp("2026-12-24T24:00:00Z") == 0);
    CHECK(sp_protocol_validate_timestamp("2026-12-24T12:00:00") == 0);
    CHECK(sp_protocol_validate_timestamp("2026-12-24T12:00:00.Z") == 0);
    CHECK(sp_protocol_validate_timestamp("2026-12-24T12:00:00+24:00") == 0);
    CHECK(sp_protocol_validate_timestamp("2026-12-24 12:00:00Z") == 0);
    CHECK(sp_protocol_validate_timestamp("") == 0);
    CHECK(sp_protocol_validate_timestamp(NULL) == 0);
}

static void test_framer(void)
{
    SpProtocolFramer framer;
    const char *partial = "{\"x\":1}";
    const char *longChunk = "  {\"y\":2}  \r\n\n\n{\"z\":3}\n";
    const char *second = "{\"z\":3}";
    size_t i;
    int errors = 0;
    int frames = 0;

    sp_protocol_framer_reset(&framer);
    for (i = 0; i < strlen(partial); i++) {
        CHECK(sp_protocol_framer_put(&framer, partial[i]) == 0);
    }
    CHECK(sp_protocol_framer_put(&framer, '\r') == 0);
    CHECK(sp_protocol_framer_put(&framer, '\n') == 1);
    CHECK(framer.len == 7u);
    CHECK(strcmp(framer.line, "{\"x\":1}") == 0);

    for (i = 0; i < strlen(longChunk); i++) {
        int result = sp_protocol_framer_put(&framer, longChunk[i]);
        if (result == 1) {
            frames++;
            if (frames == 1) {
                CHECK(strcmp(framer.line, "{\"y\":2}") == 0);
            } else if (frames == 2) {
                CHECK(strcmp(framer.line, second) == 0);
            }
        }
    }
    CHECK(frames == 2);
    CHECK(framer.len == strlen(second));

    sp_protocol_framer_reset(&framer);
    for (i = 0; i < SP_PROTOCOL_MAX_FRAME_BYTES; i++) {
        CHECK(sp_protocol_framer_put(&framer, 'a') == 0);
    }
    CHECK(sp_protocol_framer_put(&framer, 'b') < 0);
    CHECK(sp_protocol_framer_put(&framer, 'c') == 0);
    CHECK(sp_protocol_framer_put(&framer, '\n') == 0);
    {
        const char *tail = "{\"ok\":true}\n";
        frames = 0;
        errors = 0;
        for (i = 0; i < strlen(tail); i++) {
            int result = sp_protocol_framer_put(&framer, tail[i]);
            if (result == 1) {
                frames++;
                CHECK(strcmp(framer.line, "{\"ok\":true}") == 0);
            } else if (result < 0) {
                errors++;
            }
        }
        CHECK(errors == 0);
        CHECK(frames == 1);
    }

    sp_protocol_framer_reset(&framer);
    for (i = 0; i < SP_PROTOCOL_MAX_FRAME_BYTES; i++) {
        CHECK(sp_protocol_framer_put(&framer, 'a') == 0);
    }
    CHECK(sp_protocol_framer_put(&framer, '\n') == 1);
    CHECK(framer.len == SP_PROTOCOL_MAX_FRAME_BYTES);
}

static void test_builders(void)
{
    SpProtocolStateSnapshot state = default_state();
    SpProtocolHelloInfo hello;
    SpProtocolEventInfo event;
    char frame[2048];
    char small[16];
    int len;
    cJSON *root;
    const cJSON *payload;
    const cJSON *stateObj;
    const cJSON *thresholds;
    const cJSON *feeder;
    const cJSON *capabilities;
    cJSON *parsed;

    hello.deviceName = "SmartPet BearPi";
    hello.model = "BearPi-HM Nano 2 + E53_IA1";
    hello.firmwareVersion = "0.5.0-stage2";
    hello.heartbeatIntervalMs = 2000;

    len = sp_protocol_build_hello("bearpi-hm-nano2-001", 1u, kTimestamp, &hello, &state,
                                  frame, sizeof(frame));
    CHECK(len > 2);
    CHECK(frame[len - 1] == '\n');
    CHECK(frame[len] == '\0');
    root = cJSON_ParseWithLength(frame, (size_t)len + 1u);
    CHECK(root != NULL);
    CHECK(text_is(root, "protocol", "smartpet/1.0"));
    CHECK(text_is(root, "device_id", "bearpi-hm-nano2-001"));
    CHECK(text_is(root, "msg_type", "hello"));
    CHECK(number_near(root, "seq", 1.0));
    CHECK(text_is(root, "timestamp", kTimestamp));
    CHECK(text_is(root, "source", "hardware"));
    payload = obj_get(root, "payload");
    CHECK(text_is(payload, "device_name", "SmartPet BearPi"));
    CHECK(text_is(payload, "role", "environment_hub"));
    CHECK(text_is(payload, "model", "BearPi-HM Nano 2 + E53_IA1"));
    CHECK(text_is(payload, "firmware_version", "0.5.0-stage2"));
    CHECK(number_near(payload, "heartbeat_interval_ms", 2000.0));
    capabilities = obj_get(payload, "capabilities");
    CHECK(cJSON_IsArray(capabilities));
    CHECK(cJSON_GetArraySize(capabilities) == 6);
    stateObj = obj_get(payload, "state");
    CHECK(text_is(stateObj, "mode", "auto"));
    CHECK(bool_is(stateObj, "light_on", 0));
    CHECK(bool_is(stateObj, "motor_on", 0));
    thresholds = obj_get(stateObj, "thresholds");
    CHECK(number_near(thresholds, "temp_low_c", 10.0));
    CHECK(number_near(thresholds, "temp_high_c", 30.0));
    CHECK(number_near(thresholds, "temp_hysteresis_c", 1.0));
    CHECK(number_near(thresholds, "humidity_low_pct", 25.0));
    CHECK(number_near(thresholds, "humidity_high_pct", 70.0));
    CHECK(number_near(thresholds, "humidity_hysteresis_pct", 5.0));
    CHECK(number_near(thresholds, "light_on_below_lux", 150.0));
    CHECK(number_near(thresholds, "light_off_above_lux", 300.0));
    feeder = obj_get(stateObj, "feeder");
    CHECK(bool_is(feeder, "present", 0));
    CHECK(number_near(feeder, "capacity_g", 0.0));
    CHECK(number_near(feeder, "stock_g", 0.0));
    cJSON_Delete(root);

    CHECK(sp_protocol_build_hello("bearpi-hm-nano2-001", 1u, "bad-time", &hello, &state,
                                  frame, sizeof(frame)) < 0);
    CHECK(sp_protocol_build_hello("", 1u, kTimestamp, &hello, &state, frame, sizeof(frame)) < 0);
    CHECK(sp_protocol_build_hello("id", 0u, kTimestamp, &hello, &state, frame, sizeof(frame)) < 0);
    hello.heartbeatIntervalMs = 10;
    CHECK(sp_protocol_build_hello("id", 1u, kTimestamp, &hello, &state, frame, sizeof(frame)) < 0);
    hello.heartbeatIntervalMs = 2000;
    CHECK(sp_protocol_build_telemetry("id", 1u, kTimestamp, 20.0, 50.0, 100.0,
                                      small, sizeof(small)) < 0);

    len = sp_protocol_build_telemetry("id", 2u, kTimestamp, 23.46, 55.56, 321.7,
                                      frame, sizeof(frame));
    CHECK(len > 0);
    root = cJSON_ParseWithLength(frame, (size_t)len + 1u);
    CHECK(text_is(root, "msg_type", "telemetry"));
    payload = obj_get(root, "payload");
    CHECK(number_near(payload, "temperature_c", 23.5));
    CHECK(number_near(payload, "humidity_pct", 55.6));
    CHECK(number_near(payload, "light_lux", 322.0));
    cJSON_Delete(root);

    CHECK(sp_protocol_build_telemetry("id", 2u, kTimestamp, 999.0, 50.0, 100.0,
                                      frame, sizeof(frame)) < 0);
    CHECK(sp_protocol_build_telemetry("id", 2u, kTimestamp, 20.0, -0.1, 100.0,
                                      frame, sizeof(frame)) < 0);
    CHECK(sp_protocol_build_telemetry("id", 2u, kTimestamp, 20.0, 50.0, 200000.1,
                                      frame, sizeof(frame)) < 0);
    {
        double nanValue = strtod("nan", NULL);
        CHECK(sp_protocol_build_telemetry("id", 2u, kTimestamp, nanValue, 50.0, 100.0,
                                          frame, sizeof(frame)) < 0);
    }

    len = sp_protocol_build_heartbeat("id", 3u, kTimestamp, 123456u, frame, sizeof(frame));
    CHECK(len > 0);
    root = cJSON_ParseWithLength(frame, (size_t)len + 1u);
    CHECK(text_is(root, "msg_type", "heartbeat"));
    payload = obj_get(root, "payload");
    CHECK(number_near(payload, "uptime_ms", 123456.0));
    cJSON_Delete(root);

    state.mode = SP_MODE_MANUAL;
    state.lightOn = 1;
    len = sp_protocol_build_status("id", 4u, kTimestamp, "CMD_SET_LIGHT",
                                   (const char *const[]){ "light_on" }, 1u, &state,
                                   frame, sizeof(frame));
    CHECK(len > 0);
    root = cJSON_ParseWithLength(frame, (size_t)len + 1u);
    CHECK(text_is(root, "msg_type", "status"));
    payload = obj_get(root, "payload");
    CHECK(text_is(payload, "reason_code", "CMD_SET_LIGHT"));
    CHECK(cJSON_GetArraySize(obj_get(payload, "changed")) == 1);
    CHECK(strcmp(cJSON_GetArrayItem(obj_get(payload, "changed"), 0)->valuestring, "light_on") == 0);
    stateObj = obj_get(payload, "state");
    CHECK(text_is(stateObj, "mode", "manual"));
    CHECK(bool_is(stateObj, "light_on", 1));
    cJSON_Delete(root);

    memset(&event, 0, sizeof(event));
    event.event = "button_long_press";
    event.hasActive = 1;
    event.active = 1;
    event.hasMode = 1;
    event.mode = SP_MODE_MANUAL;
    event.hasOutputs = 1;
    event.lightOn = 1;
    event.motorOn = 0;
    event.message = "GPIO3 long press";
    len = sp_protocol_build_event("id", 5u, kTimestamp, &event, frame, sizeof(frame));
    CHECK(len > 0);
    root = cJSON_ParseWithLength(frame, (size_t)len + 1u);
    CHECK(text_is(root, "msg_type", "event"));
    payload = obj_get(root, "payload");
    CHECK(text_is(payload, "event", "button_long_press"));
    CHECK(bool_is(payload, "active", 1));
    CHECK(text_is(payload, "mode", "manual"));
    CHECK(bool_is(payload, "light_on", 1));
    CHECK(bool_is(payload, "motor_on", 0));
    CHECK(text_is(payload, "message", "GPIO3 long press"));
    cJSON_Delete(root);

    memset(&event, 0, sizeof(event));
    event.event = "sensor_anomaly";
    event.hasActive = 1;
    event.active = 0;
    event.sensor = "sht30";
    event.message = "Sensors recovered";
    len = sp_protocol_build_event("id", 6u, kTimestamp, &event, frame, sizeof(frame));
    CHECK(len > 0);
    root = cJSON_ParseWithLength(frame, (size_t)len + 1u);
    payload = obj_get(root, "payload");
    CHECK(text_is(payload, "sensor", "sht30"));
    CHECK(bool_is(payload, "active", 0));
    cJSON_Delete(root);
    event.event = "";
    CHECK(sp_protocol_build_event("id", 6u, kTimestamp, &event, frame, sizeof(frame)) < 0);

    state = default_state();
    state.mode = SP_MODE_MANUAL;
    state.lightOn = 1;
    len = sp_protocol_build_ack("id", 7u, kTimestamp, "req-1", "set_light", 1,
                                "completed", "", "", &state, frame, sizeof(frame));
    CHECK(len > 0);
    root = cJSON_ParseWithLength(frame, (size_t)len + 1u);
    CHECK(text_is(root, "msg_type", "ack"));
    CHECK(text_is(root, "request_id", "req-1"));
    payload = obj_get(root, "payload");
    CHECK(text_is(payload, "command", "set_light"));
    CHECK(bool_is(payload, "success", 1));
    CHECK(text_is(payload, "status", "completed"));
    CHECK(text_is(payload, "error_code", ""));
    parsed = cJSON_GetObjectItemCaseSensitive(payload, "result");
    CHECK(bool_is(parsed, "light_on", 1));
    stateObj = obj_get(payload, "state");
    CHECK(bool_is(stateObj, "light_on", 1));
    cJSON_Delete(root);

    state = default_state();
    state.mode = SP_MODE_MANUAL;
    len = sp_protocol_build_ack("id", 8u, kTimestamp, "req-2", "set_mode", 1,
                                "completed", "", "", &state, frame, sizeof(frame));
    CHECK(len > 0);
    root = cJSON_ParseWithLength(frame, (size_t)len + 1u);
    payload = obj_get(root, "payload");
    parsed = cJSON_GetObjectItemCaseSensitive(payload, "result");
    CHECK(text_is(parsed, "mode", "manual"));
    cJSON_Delete(root);

    len = sp_protocol_build_ack("id", 9u, kTimestamp, "req-3", "set_thresholds", 1,
                                "completed", "", "", &state, frame, sizeof(frame));
    CHECK(len > 0);
    root = cJSON_ParseWithLength(frame, (size_t)len + 1u);
    payload = obj_get(root, "payload");
    parsed = cJSON_GetObjectItemCaseSensitive(payload, "result");
    thresholds = obj_get(parsed, "thresholds");
    CHECK(number_near(thresholds, "light_off_above_lux", 300.0));
    cJSON_Delete(root);

    len = sp_protocol_build_ack("id", 10u, kTimestamp, "req-4", "feed", 0, "rejected",
                                "NO_FEEDER", "Hardware has no feeder", &state,
                                frame, sizeof(frame));
    CHECK(len > 0);
    root = cJSON_ParseWithLength(frame, (size_t)len + 1u);
    payload = obj_get(root, "payload");
    CHECK(bool_is(payload, "success", 0));
    CHECK(text_is(payload, "status", "rejected"));
    CHECK(text_is(payload, "error_code", "NO_FEEDER"));
    CHECK(text_is(payload, "error_message", "Hardware has no feeder"));
    parsed = cJSON_GetObjectItemCaseSensitive(payload, "result");
    CHECK(cJSON_IsObject(parsed));
    CHECK(cJSON_GetArraySize(parsed) == 0);
    cJSON_Delete(root);

    CHECK(sp_protocol_build_ack("id", 11u, kTimestamp, "req", "feed", 1, "failed",
                                "", "", &state, frame, sizeof(frame)) < 0);
    CHECK(sp_protocol_build_ack("id", 11u, kTimestamp, "req", "feed", 0, "rejected",
                                "", "err", &state, frame, sizeof(frame)) < 0);
    CHECK(sp_protocol_build_ack("id", 11u, kTimestamp, "", "feed", 0, "rejected",
                                "NO_FEEDER", "err", &state, frame, sizeof(frame)) < 0);
}

static void test_threshold_validation(void)
{
    SpBusinessThresholds t = default_state().thresholds;

    CHECK(sp_business_validate_thresholds(&t) == 1);
    CHECK(sp_business_validate_thresholds(NULL) == 0);

    t = default_state().thresholds;
    t.tempLowC = 30.0f;
    CHECK(sp_business_validate_thresholds(&t) == 0);
    t.tempLowC = -40.1f;
    CHECK(sp_business_validate_thresholds(&t) == 0);
    t = default_state().thresholds;
    t.tempHighC = 80.1f;
    CHECK(sp_business_validate_thresholds(&t) == 0);
    t = default_state().thresholds;
    t.tempHysteresisC = -0.01f;
    CHECK(sp_business_validate_thresholds(&t) == 0);
    t.tempLowC = 10.0f;
    t.tempHighC = 11.0f;
    t.tempHysteresisC = 1.0f;
    CHECK(sp_business_validate_thresholds(&t) == 0);
    t = default_state().thresholds;
    t.humidityLowPct = 70.0f;
    CHECK(sp_business_validate_thresholds(&t) == 0);
    t = default_state().thresholds;
    t.humidityHighPct = 100.1f;
    CHECK(sp_business_validate_thresholds(&t) == 0);
    t = default_state().thresholds;
    t.humidityHysteresisPct = -0.1f;
    CHECK(sp_business_validate_thresholds(&t) == 0);
    t = default_state().thresholds;
    t.humidityHysteresisPct = 45.0f;
    CHECK(sp_business_validate_thresholds(&t) == 0);
    t = default_state().thresholds;
    t.lightOnBelowLux = -1.0f;
    CHECK(sp_business_validate_thresholds(&t) == 0);
    t = default_state().thresholds;
    t.lightOffAboveLux = 200000.5f;
    CHECK(sp_business_validate_thresholds(&t) == 0);
    t = default_state().thresholds;
    t.lightOnBelowLux = 300.0f;
    CHECK(sp_business_validate_thresholds(&t) == 0);
    t = default_state().thresholds;
    t.lightOffAboveLux = 150.5f;
    CHECK(sp_business_validate_thresholds(&t) == 0);

    t.tempLowC = -40.0f;
    t.tempHighC = 80.0f;
    t.tempHysteresisC = 0.0f;
    t.humidityLowPct = 0.0f;
    t.humidityHighPct = 100.0f;
    t.humidityHysteresisPct = 0.0f;
    t.lightOnBelowLux = 0.0f;
    t.lightOffAboveLux = 1.0f;
    CHECK(sp_business_validate_thresholds(&t) == 1);

    t.tempLowC = (float)strtod("nan", NULL);
    CHECK(sp_business_validate_thresholds(&t) == 0);
}

static int build_command_frame(char *out, size_t cap, const char *deviceId,
                               const char *requestId, const char *command,
                               const char *paramsJson, const char *msgType,
                               const char *timestamp)
{
    int n = snprintf(out, cap,
                     "{\"protocol\":\"smartpet/1.0\",\"device_id\":\"%s\","
                     "\"msg_type\":\"%s\",\"request_id\":\"%s\",\"timestamp\":\"%s\","
                     "\"payload\":{\"command\":\"%s\",\"params\":%s}}",
                     deviceId, msgType, requestId, timestamp, command, paramsJson);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

static SpProtocolParseResult parse_params(const char *paramsJson, SpProtocolCommand *cmd)
{
    char frame[1024];
    int n = build_command_frame(frame, sizeof(frame), "dev-1", "req-1", "set_light",
                                paramsJson, "command", kTimestamp);
    if (n < 0) {
        return SP_PROTOCOL_PARSE_INVALID_JSON;
    }
    return sp_protocol_parse_command(frame, (size_t)n, "dev-1", cmd);
}

static void test_command_parsing(void)
{
    char frame[1024];
    char longId[160];
    SpProtocolCommand cmd;
    int n;

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-42", "set_mode",
                            "{\"mode\":\"manual\"}", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.type == SP_PROTOCOL_CMD_SET_MODE);
    CHECK(strcmp(cmd.requestId, "req-42") == 0);
    CHECK(strcmp(cmd.command, "set_mode") == 0);
    CHECK(cmd.paramsValid == 1);
    CHECK(cmd.mode == SP_MODE_MANUAL);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-43", "set_mode",
                            "{\"mode\":\"auto\"}", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.mode == SP_MODE_AUTO);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-44", "set_light",
                            "{\"on\":true}", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.type == SP_PROTOCOL_CMD_SET_LIGHT);
    CHECK(cmd.paramsValid == 1 && cmd.on == 1);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-45", "set_motor",
                            "{\"on\":false}", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.type == SP_PROTOCOL_CMD_SET_MOTOR);
    CHECK(cmd.paramsValid == 1 && cmd.on == 0);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-46", "set_thresholds",
                            "{\"thresholds\":{\"temp_low_c\":12,\"temp_high_c\":31,"
                            "\"temp_hysteresis_c\":1.5,\"humidity_low_pct\":20,"
                            "\"humidity_high_pct\":75,\"humidity_hysteresis_pct\":6,"
                            "\"light_on_below_lux\":120,\"light_off_above_lux\":260}}",
                            "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.type == SP_PROTOCOL_CMD_SET_THRESHOLDS);
    CHECK(cmd.paramsValid == 1);
    CHECK(cmd.thresholds.tempLowC == 12.0f);
    CHECK(cmd.thresholds.tempHighC == 31.0f);
    CHECK(cmd.thresholds.tempHysteresisC == 1.5f);
    CHECK(cmd.thresholds.humidityLowPct == 20.0f);
    CHECK(cmd.thresholds.humidityHighPct == 75.0f);
    CHECK(cmd.thresholds.humidityHysteresisPct == 6.0f);
    CHECK(cmd.thresholds.lightOnBelowLux == 120.0f);
    CHECK(cmd.thresholds.lightOffAboveLux == 260.0f);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-47", "feed",
                            "{\"weight_g\":120.5}", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.type == SP_PROTOCOL_CMD_FEED && cmd.paramsValid == 1);
    CHECK(cmd.amountG > 120.4 && cmd.amountG < 120.6);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-48", "refill",
                            "{\"amount_g\":5000}", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.type == SP_PROTOCOL_CMD_REFILL && cmd.paramsValid == 1);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-49", "custom_cmd",
                            "{}", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.type == SP_PROTOCOL_CMD_UNKNOWN && cmd.paramsValid == 1);

    /* Invalid params stay parseable so the caller can ACK rejected. */
    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-50", "set_mode",
                            "{\"mode\":\"eco\"}", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.paramsValid == 0 && cmd.paramError[0] != '\0');

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-51", "set_light",
                            "{\"on\":\"yes\"}", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.paramsValid == 0);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-52", "set_motor",
                            "{}", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.paramsValid == 0);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-53", "set_thresholds",
                            "{\"thresholds\":{\"temp_low_c\":35,\"temp_high_c\":30,"
                            "\"temp_hysteresis_c\":1,\"humidity_low_pct\":25,"
                            "\"humidity_high_pct\":70,\"humidity_hysteresis_pct\":5,"
                            "\"light_on_below_lux\":150,\"light_off_above_lux\":300}}",
                            "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.paramsValid == 0);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-54", "set_thresholds",
                            "{\"thresholds\":{\"temp_low_c\":10}}", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.paramsValid == 0);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-55", "feed",
                            "{\"weight_g\":0}", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.paramsValid == 0);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-56", "refill",
                            "{\"amount_g\":5000.1}", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.paramsValid == 0);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-57", "set_light",
                            "[]", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.paramsValid == 0);

    /* Envelope errors. */
    CHECK(sp_protocol_parse_command("{bad", 4u, "dev-1", &cmd) == SP_PROTOCOL_PARSE_INVALID_JSON);
    CHECK(sp_protocol_parse_command("[1,2]", 5u, "dev-1", &cmd) == SP_PROTOCOL_PARSE_NOT_OBJECT);
    CHECK(parse_params("{\"on\":true}", &cmd) == SP_PROTOCOL_PARSE_OK);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-60", "set_light",
                            "{\"on\":true}", "telemetry", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd)
          == SP_PROTOCOL_PARSE_UNSUPPORTED_MESSAGE);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-61", "set_light",
                            "{\"on\":true}", "command", "2026-12-24T12:00:00");
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd)
          == SP_PROTOCOL_PARSE_INVALID_FIELD);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-62", "set_light",
                            "{\"on\":true}", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "other-dev", &cmd)
          == SP_PROTOCOL_PARSE_DEVICE_MISMATCH);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "", "set_light",
                            "{\"on\":true}", "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd)
          == SP_PROTOCOL_PARSE_MISSING_FIELD);

    memset(longId, 'd', sizeof(longId));
    longId[129] = '\0';
    n = build_command_frame(frame, sizeof(frame), longId, "req-63", "set_light",
                            "{\"on\":true}", "command", kTimestamp);
    if (n > 0) {
        CHECK(sp_protocol_parse_command(frame, (size_t)n, longId, &cmd)
              == SP_PROTOCOL_PARSE_INVALID_FIELD);
    }

    n = snprintf(frame, sizeof(frame),
                 "{\"protocol\":\"smartpet/2.0\",\"device_id\":\"dev-1\","
                 "\"msg_type\":\"command\",\"request_id\":\"r\",\"timestamp\":\"%s\","
                 "\"payload\":{\"command\":\"set_light\",\"params\":{\"on\":true}}}",
                 kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd)
          == SP_PROTOCOL_PARSE_UNSUPPORTED_PROTOCOL);

    n = snprintf(frame, sizeof(frame),
                 "{\"protocol\":\"smartpet/1.0\",\"msg_type\":\"command\","
                 "\"request_id\":\"r\",\"timestamp\":\"%s\","
                 "\"payload\":{\"command\":\"set_light\",\"params\":{\"on\":true}}}",
                 kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd)
          == SP_PROTOCOL_PARSE_MISSING_FIELD);

    n = snprintf(frame, sizeof(frame),
                 "{\"protocol\":\"smartpet/1.0\",\"device_id\":\"dev-1\","
                 "\"msg_type\":\"command\",\"request_id\":\"r\",\"timestamp\":\"%s\","
                 "\"payload\":{\"params\":{\"on\":true}}}",
                 kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd)
          == SP_PROTOCOL_PARSE_INVALID_PAYLOAD);

    /* Strict trailing-garbage and embedded-NUL rejection. */
    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-70", "set_light",
                            "{\"on\":true}", "command", kTimestamp);
    CHECK(n > 0 && n + 2 < (int)sizeof(frame));
    frame[n] = 'x';
    frame[n + 1] = '\0';
    CHECK(sp_protocol_parse_command(frame, (size_t)n + 1u, "dev-1", &cmd)
          == SP_PROTOCOL_PARSE_INVALID_JSON);

    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-71", "set_light",
                            "{\"on\":true}", "command", kTimestamp);
    CHECK(n > 0 && n + 3 < (int)sizeof(frame));
    frame[n] = '\0';
    frame[n + 1] = 'x';
    frame[n + 2] = '\0';
    CHECK(sp_protocol_parse_command(frame, (size_t)n + 2u, "dev-1", &cmd)
          == SP_PROTOCOL_PARSE_INVALID_JSON);

    /* Overlong command name is rejected as invalid payload instead of truncation. */
    {
        char longCommand[SP_PROTOCOL_MAX_ID_CHARS + 2];
        memset(longCommand, 'c', SP_PROTOCOL_MAX_ID_CHARS + 1u);
        longCommand[SP_PROTOCOL_MAX_ID_CHARS + 1u] = '\0';
        n = build_command_frame(frame, sizeof(frame), "dev-1", "req-72", longCommand,
                                "{}", "command", kTimestamp);
        CHECK(n > 0);
        CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd)
              == SP_PROTOCOL_PARSE_INVALID_PAYLOAD);
    }

    /* Double-range validation must not be masked by later float conversion. */
    n = build_command_frame(frame, sizeof(frame), "dev-1", "req-73", "set_thresholds",
                            "{\"thresholds\":{\"temp_low_c\":10,\"temp_high_c\":80.0000001,"
                            "\"temp_hysteresis_c\":1,\"humidity_low_pct\":25,"
                            "\"humidity_high_pct\":70,\"humidity_hysteresis_pct\":5,"
                            "\"light_on_below_lux\":150,\"light_off_above_lux\":300}}",
                            "command", kTimestamp);
    CHECK(n > 0);
    CHECK(sp_protocol_parse_command(frame, (size_t)n, "dev-1", &cmd) == SP_PROTOCOL_PARSE_OK);
    CHECK(cmd.paramsValid == 0);
}

static void test_ack_cache_and_refresh(void)
{
    SpProtocolAckCache cache;
    SpProtocolStateSnapshot state = default_state();
    const char *frame;
    size_t frameLen = 0;
    char ack[1024];
    char refreshed[1024];
    int ackLen;
    int i;
    char req[16];
    char stored[1024];
    cJSON *root;

    sp_protocol_ack_cache_init(&cache);
    CHECK(sp_protocol_ack_cache_get(&cache, "none", &frameLen) == NULL);

    state.mode = SP_MODE_MANUAL;
    state.lightOn = 1;
    ackLen = sp_protocol_build_ack("dev-1", 5u, kTimestamp, "req-1", "set_light", 1,
                                   "completed", "", "", &state, ack, sizeof(ack));
    CHECK(ackLen > 0);
    CHECK(sp_protocol_ack_cache_put(&cache, "req-1", ack, (size_t)ackLen) == 0);
    frame = sp_protocol_ack_cache_get(&cache, "req-1", &frameLen);
    CHECK(frame != NULL);
    CHECK(frameLen == (size_t)ackLen);
    CHECK(frame != NULL && memcmp(frame, ack, frameLen) == 0);

    for (i = 2; i <= 8; i++) {
        int len;

        snprintf(req, sizeof(req), "req-%d", i);
        len = sp_protocol_build_ack("dev-1", (uint32_t)i, kTimestamp, req, "set_mode", 1,
                                    "completed", "", "", &state, stored, sizeof(stored));
        CHECK(len > 0);
        CHECK(sp_protocol_ack_cache_put(&cache, req, stored, (size_t)len) == 0);
    }
    CHECK(sp_protocol_ack_cache_get(&cache, "req-1", NULL) != NULL);
    snprintf(req, sizeof(req), "req-9");
    {
        int len = sp_protocol_build_ack("dev-1", 9u, kTimestamp, req, "set_mode", 1,
                                        "completed", "", "", &state, stored, sizeof(stored));
        CHECK(len > 0);
        CHECK(sp_protocol_ack_cache_put(&cache, req, stored, (size_t)len) == 0);
    }
    CHECK(sp_protocol_ack_cache_get(&cache, "req-1", NULL) == NULL);
    CHECK(sp_protocol_ack_cache_get(&cache, "req-2", NULL) != NULL);
    CHECK(sp_protocol_ack_cache_get(&cache, "req-9", NULL) != NULL);

    CHECK(sp_protocol_ack_cache_put(&cache, "", ack, (size_t)ackLen) < 0);
    CHECK(sp_protocol_ack_cache_put(&cache, "req-x", NULL, 10u) < 0);
    CHECK(sp_protocol_ack_cache_put(&cache, "req-x", ack, 0u) < 0);
    CHECK(sp_protocol_ack_cache_put(&cache, "req-x", ack, SP_PROTOCOL_ACK_CACHE_FRAME) < 0);

    /* Duplicate replay preserves payload/request but uses a new seq/timestamp. */
    ackLen = sp_protocol_build_ack("dev-1", 5u, "2026-12-24T12:00:00.000Z", "req-dup",
                                   "set_light", 1, "completed", "", "", &state,
                                   ack, sizeof(ack));
    CHECK(ackLen > 0);
    {
        int refreshedLen = sp_protocol_refresh_cached_ack(
            ack, (size_t)ackLen, "dev-1", 9u, "2026-12-24T12:00:05.000Z",
            refreshed, sizeof(refreshed));
        CHECK(refreshedLen > 0);
        root = cJSON_ParseWithLength(refreshed, (size_t)refreshedLen + 1u);
        CHECK(root != NULL);
        CHECK(number_near(root, "seq", 9.0));
        CHECK(text_is(root, "timestamp", "2026-12-24T12:00:05.000Z"));
        CHECK(text_is(root, "request_id", "req-dup"));
        CHECK(text_is(root, "msg_type", "ack"));
        {
            const cJSON *payload = obj_get(root, "payload");
            const cJSON *result = obj_get(payload, "result");
            CHECK(bool_is(payload, "success", 1));
            CHECK(text_is(payload, "command", "set_light"));
            CHECK(bool_is(result, "light_on", 1));
        }
        cJSON_Delete(root);
    }
    CHECK(sp_protocol_refresh_cached_ack(ack, (size_t)ackLen, "dev-1", 9u, "bad",
                                         refreshed, sizeof(refreshed)) < 0);
    CHECK(strcmp(sp_protocol_parse_result_name(SP_PROTOCOL_PARSE_OK), "OK") == 0);
    CHECK(strlen(sp_protocol_parse_result_name(SP_PROTOCOL_PARSE_DEVICE_MISMATCH)) > 0);
    CHECK(strlen(sp_protocol_parse_result_name(SP_PROTOCOL_PARSE_INVALID_JSON)) > 0);
    CHECK(strlen(sp_protocol_parse_result_name(SP_PROTOCOL_PARSE_NOT_OBJECT)) > 0);
    CHECK(strlen(sp_protocol_parse_result_name(SP_PROTOCOL_PARSE_UNSUPPORTED_PROTOCOL)) > 0);
    CHECK(strlen(sp_protocol_parse_result_name(SP_PROTOCOL_PARSE_MISSING_FIELD)) > 0);
    CHECK(strlen(sp_protocol_parse_result_name(SP_PROTOCOL_PARSE_INVALID_FIELD)) > 0);
    CHECK(strlen(sp_protocol_parse_result_name(SP_PROTOCOL_PARSE_UNSUPPORTED_MESSAGE)) > 0);
    CHECK(strlen(sp_protocol_parse_result_name(SP_PROTOCOL_PARSE_INVALID_PAYLOAD)) > 0);
}

static void test_worst_case_fits_firmware_tx_buffer(void)
{
    char deviceId[SP_PROTOCOL_MAX_ID_CHARS + 1];
    char requestId[SP_PROTOCOL_MAX_ID_CHARS + 1];
    char command[40];
    char message[96];
    char name[129];
    char out[SP_PROTOCOL_ACK_CACHE_FRAME];
    SpProtocolStateSnapshot state = default_state();
    SpProtocolHelloInfo hello;
    int len;

    memset(deviceId, 'd', SP_PROTOCOL_MAX_ID_CHARS);
    deviceId[SP_PROTOCOL_MAX_ID_CHARS] = '\0';
    memset(requestId, 'r', SP_PROTOCOL_MAX_ID_CHARS);
    requestId[SP_PROTOCOL_MAX_ID_CHARS] = '\0';
    memset(command, 'c', sizeof(command) - 1u);
    command[sizeof(command) - 1u] = '\0';
    memset(message, 'm', sizeof(message) - 1u);
    message[sizeof(message) - 1u] = '\0';
    memset(name, 'n', sizeof(name) - 1u);
    name[sizeof(name) - 1u] = '\0';

    state.mode = SP_MODE_MANUAL;
    state.thresholds.tempLowC = 12.345f;
    state.thresholds.tempHighC = 78.901f;
    state.thresholds.tempHysteresisC = 1.234f;
    state.thresholds.humidityLowPct = 22.222f;
    state.thresholds.humidityHighPct = 77.777f;
    state.thresholds.humidityHysteresisPct = 5.555f;
    state.thresholds.lightOnBelowLux = 123.456f;
    state.thresholds.lightOffAboveLux = 1999.999f;

    len = sp_protocol_build_ack(deviceId, 1u, kTimestamp, requestId, command, 0,
                                "rejected", "INVALID_PARAMS", message, &state,
                                out, sizeof(out));
    CHECK(len > 0);
    CHECK(len < SP_PROTOCOL_ACK_CACHE_FRAME);
    CHECK(out[len - 1] == '\n');

    len = sp_protocol_build_ack(deviceId, 1u, kTimestamp, requestId, "set_thresholds", 1,
                                "completed", "", "", &state, out, sizeof(out));
    CHECK(len > 0);
    CHECK(len < SP_PROTOCOL_ACK_CACHE_FRAME);

    hello.deviceName = name;
    hello.model = name;
    hello.firmwareVersion = name;
    hello.heartbeatIntervalMs = 3600000;
    state.mode = SP_MODE_AUTO;
    len = sp_protocol_build_hello(deviceId, 1u, kTimestamp, &hello, &state, out, sizeof(out));
    CHECK(len > 0);
    CHECK(len < SP_PROTOCOL_ACK_CACHE_FRAME);
}

int main(void)
{
    test_timestamp();
    test_framer();
    test_builders();
    test_threshold_validation();
    test_command_parsing();
    test_ack_cache_and_refresh();
    test_worst_case_fits_firmware_tx_buffer();

    printf("checks=%d failures=%d\n", g_checks, g_failures);
    if (g_failures == 0) {
        printf("RESULT: PASS\n");
        return 0;
    }
    printf("RESULT: FAIL\n");
    return 1;
}
