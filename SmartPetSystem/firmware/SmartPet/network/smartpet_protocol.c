/*
 * SmartPet JSON-newline protocol layer for stage 2 section 5.
 * Pure C + cJSON, no OS/socket dependencies, unit-testable on host.
 */

#include "smartpet_protocol.h"

#include <string.h>

#include "cJSON.h"

#define SP_FIRMWARE_SOURCE "hardware"

/* ---------------- small validation/copy helpers ---------------- */

static int sp_has_non_space(const char *text)
{
    if (text == NULL) {
        return 0;
    }
    while (*text != '\0') {
        if (*text != ' ' && *text != '\t' && *text != '\r' && *text != '\n') {
            return 1;
        }
        text++;
    }
    return 0;
}

static int sp_text_ok(const char *text, size_t maxChars)
{
    size_t n;

    if (text == NULL) {
        return 0;
    }
    n = strlen(text);
    return n > 0 && n <= maxChars;
}

static void sp_copy_text(char *dst, size_t cap, const char *src)
{
    size_t n;

    if (dst == NULL || cap == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    n = strlen(src);
    if (n >= cap) {
        n = cap - 1;
    }
    if (n > 0) {
        memcpy(dst, src, n);
    }
    dst[n] = '\0';
}

static void sp_set_error(char *dst, size_t cap, const char *message)
{
    sp_copy_text(dst, cap, message);
}

static double sp_round_scaled(double value, long scale)
{
    double scaled = value * (double)scale;
    long rounded = (scaled >= 0.0) ? (long)(scaled + 0.5) : (long)(scaled - 0.5);

    return (double)rounded / (double)scale;
}

static int sp_is_leap_year(unsigned year)
{
    return (year % 4u == 0u) && ((year % 100u != 0u) || (year % 400u == 0u));
}

static unsigned sp_days_in_year(unsigned year)
{
    return sp_is_leap_year(year) ? 366u : 365u;
}

static unsigned sp_days_in_month(unsigned year, unsigned month)
{
    static const unsigned days[12] = { 31u, 28u, 31u, 30u, 31u, 30u, 31u, 31u, 30u, 31u, 30u, 31u };
    unsigned result;

    if (month < 1u || month > 12u) {
        return 0u;
    }
    result = days[month - 1u];
    if (month == 2u && sp_is_leap_year(year)) {
        result = 29u;
    }
    return result;
}

static void sp_put_digits(char *dst, unsigned value, int width)
{
    int i;

    for (i = width - 1; i >= 0; i--) {
        dst[i] = (char)('0' + (value % 10u));
        value /= 10u;
    }
}

static int sp_parse_digits(const char *text, int count, int *out)
{
    int i;
    int value = 0;

    for (i = 0; i < count; i++) {
        if (text[i] < '0' || text[i] > '9') {
            return 0;
        }
        value = value * 10 + (text[i] - '0');
    }
    *out = value;
    return 1;
}

/* ---------------- uptime timestamp and validation ---------------- */

void sp_protocol_format_timestamp(uint64_t uptimeMs, char *out, size_t outCap)
{
    uint64_t totalSeconds;
    unsigned millis;
    unsigned days;
    unsigned secondsOfDay;
    unsigned hour;
    unsigned minute;
    unsigned second;
    unsigned year;
    unsigned month;
    unsigned day;
    unsigned dim;

    if (out == NULL || outCap < 25u) {
        return;
    }

    totalSeconds = uptimeMs / 1000u;
    millis = (unsigned)(uptimeMs % 1000u);
    days = (unsigned)(totalSeconds / 86400u);
    secondsOfDay = (unsigned)(totalSeconds % 86400u);
    hour = secondsOfDay / 3600u;
    minute = (secondsOfDay % 3600u) / 60u;
    second = secondsOfDay % 60u;

    year = 1970u;
    while (year < 9999u && days >= sp_days_in_year(year)) {
        days -= sp_days_in_year(year);
        year++;
    }
    month = 1u;
    for (;;) {
        dim = sp_days_in_month(year, month);
        if (month >= 12u || days < dim) {
            break;
        }
        days -= dim;
        month++;
    }
    day = days + 1u;

    sp_put_digits(out + 0, year, 4);
    out[4] = '-';
    sp_put_digits(out + 5, month, 2);
    out[7] = '-';
    sp_put_digits(out + 8, day, 2);
    out[10] = 'T';
    sp_put_digits(out + 11, hour, 2);
    out[13] = ':';
    sp_put_digits(out + 14, minute, 2);
    out[16] = ':';
    sp_put_digits(out + 17, second, 2);
    out[19] = '.';
    sp_put_digits(out + 20, millis, 3);
    out[23] = 'Z';
    out[24] = '\0';
}

int sp_protocol_validate_timestamp(const char *text)
{
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    size_t len;
    size_t pos = 19u;
    size_t zonePos;
    int zoneHour = 0;
    int zoneMinute = 0;

    if (text == NULL) {
        return 0;
    }
    len = strlen(text);
    if (len < 20u || len > 40u) {
        return 0;
    }
    if (!sp_parse_digits(text + 0, 4, &year)
        || text[4] != '-' || !sp_parse_digits(text + 5, 2, &month)
        || text[7] != '-' || !sp_parse_digits(text + 8, 2, &day)
        || text[10] != 'T'
        || !sp_parse_digits(text + 11, 2, &hour)
        || text[13] != ':' || !sp_parse_digits(text + 14, 2, &minute)
        || text[16] != ':' || !sp_parse_digits(text + 17, 2, &second)) {
        return 0;
    }
    if (month < 1 || month > 12 || day < 1 || day > (int)sp_days_in_month((unsigned)year, (unsigned)month)
        || hour > 23 || minute > 59 || second > 59) {
        return 0;
    }

    if (pos < len && text[pos] == '.') {
        size_t fracDigits = 0;

        pos++;
        while (pos < len && text[pos] >= '0' && text[pos] <= '9') {
            fracDigits++;
            pos++;
        }
        if (fracDigits == 0u || fracDigits > 9u) {
            return 0;
        }
    }

    if (pos >= len) {
        return 0;
    }
    if (text[pos] == 'Z') {
        return pos + 1u == len;
    }
    if (text[pos] != '+' && text[pos] != '-') {
        return 0;
    }
    zonePos = pos;
    if (len - zonePos != 6u) {
        return 0;
    }
    if (!sp_parse_digits(text + zonePos + 1, 2, &zoneHour)
        || text[zonePos + 3] != ':'
        || !sp_parse_digits(text + zonePos + 4, 2, &zoneMinute)) {
        return 0;
    }
    return zoneHour <= 23 && zoneMinute <= 59;
}

/* ---------------- framer ---------------- */

void sp_protocol_framer_reset(SpProtocolFramer *framer)
{
    if (framer == NULL) {
        return;
    }
    framer->len = 0;
    framer->discarding = 0;
    framer->ready = 0;
    framer->line[0] = '\0';
}

int sp_protocol_framer_put(SpProtocolFramer *framer, char ch)
{
    if (framer == NULL) {
        return 0;
    }
    if (framer->ready) {
        framer->ready = 0;
        framer->len = 0;
        framer->line[0] = '\0';
    }
    if (framer->discarding) {
        if (ch == '\n') {
            framer->discarding = 0;
            framer->len = 0;
            framer->line[0] = '\0';
        }
        return 0;
    }
    if (ch == '\n') {
        size_t trimmed;

        framer->line[framer->len] = '\0';
        trimmed = framer->len;
        while (trimmed > 0u) {
            char tail = framer->line[trimmed - 1u];
            if (tail != '\r' && tail != ' ' && tail != '\t') {
                break;
            }
            trimmed--;
        }
        framer->line[trimmed] = '\0';
        framer->len = trimmed;
        if (trimmed == 0u) {
            return 0;
        }
        framer->ready = 1;
        return 1;
    }
    if (framer->len == 0u && (ch == ' ' || ch == '\t' || ch == '\r')) {
        return 0;
    }
    if (framer->len >= SP_PROTOCOL_MAX_FRAME_BYTES) {
        framer->discarding = 1;
        framer->len = 0;
        framer->line[0] = '\0';
        return -1;
    }
    framer->line[framer->len] = ch;
    framer->len++;
    framer->line[framer->len] = '\0';
    return 0;
}

/* ---------------- JSON helpers and outbound builders ---------------- */

static const char *sp_protocol_mode_name(SpBusinessMode mode)
{
    return (mode == SP_MODE_MANUAL) ? "manual" : "auto";
}

static int sp_add_string(cJSON *object, const char *name, const char *value)
{
    return object != NULL && value != NULL
        && cJSON_AddStringToObject(object, name, value) != NULL;
}

static int sp_add_bool(cJSON *object, const char *name, int value)
{
    return object != NULL
        && cJSON_AddBoolToObject(object, name, value ? 1 : 0) != NULL;
}

static int sp_add_number(cJSON *object, const char *name, double value)
{
    return object != NULL
        && cJSON_AddNumberToObject(object, name, value) != NULL;
}

static cJSON *sp_create_root(const char *deviceId, const char *msgType, uint32_t seq,
                             const char *timestamp)
{
    cJSON *root;

    if (!sp_text_ok(deviceId, SP_PROTOCOL_MAX_ID_CHARS) || seq == 0u
        || !sp_protocol_validate_timestamp(timestamp) || msgType == NULL) {
        return NULL;
    }
    root = cJSON_CreateObject();
    if (root == NULL) {
        return NULL;
    }
    if (!sp_add_string(root, "protocol", SP_PROTOCOL_VERSION)
        || !sp_add_string(root, "device_id", deviceId)
        || !sp_add_string(root, "msg_type", msgType)
        || !sp_add_number(root, "seq", (double)seq)
        || !sp_add_string(root, "timestamp", timestamp)
        || !sp_add_string(root, "source", SP_FIRMWARE_SOURCE)) {
        cJSON_Delete(root);
        return NULL;
    }
    return root;
}

static int sp_finish_frame(cJSON *root, char *out, size_t outCap)
{
    char *text;
    size_t len;

    if (root == NULL || out == NULL || outCap < 2u) {
        cJSON_Delete(root);
        return -1;
    }
    text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (text == NULL) {
        return -1;
    }
    len = strlen(text);
    if (len + 2u > outCap) {
        cJSON_free(text);
        return -1;
    }
    memcpy(out, text, len);
    out[len] = '\n';
    out[len + 1u] = '\0';
    cJSON_free(text);
    return (int)(len + 1u);
}

static cJSON *sp_build_thresholds_object(const SpBusinessThresholds *thresholds)
{
    cJSON *object;

    if (thresholds == NULL || !sp_business_validate_thresholds(thresholds)) {
        return NULL;
    }
    object = cJSON_CreateObject();
    if (object == NULL) {
        return NULL;
    }
    if (!sp_add_number(object, "temp_low_c", sp_round_scaled((double)thresholds->tempLowC, 1000))
        || !sp_add_number(object, "temp_high_c", sp_round_scaled((double)thresholds->tempHighC, 1000))
        || !sp_add_number(object, "temp_hysteresis_c", sp_round_scaled((double)thresholds->tempHysteresisC, 1000))
        || !sp_add_number(object, "humidity_low_pct", sp_round_scaled((double)thresholds->humidityLowPct, 1000))
        || !sp_add_number(object, "humidity_high_pct", sp_round_scaled((double)thresholds->humidityHighPct, 1000))
        || !sp_add_number(object, "humidity_hysteresis_pct", sp_round_scaled((double)thresholds->humidityHysteresisPct, 1000))
        || !sp_add_number(object, "light_on_below_lux", sp_round_scaled((double)thresholds->lightOnBelowLux, 1000))
        || !sp_add_number(object, "light_off_above_lux", sp_round_scaled((double)thresholds->lightOffAboveLux, 1000))) {
        cJSON_Delete(object);
        return NULL;
    }
    return object;
}

static cJSON *sp_build_state_object(const SpProtocolStateSnapshot *state)
{
    cJSON *object = NULL;
    cJSON *thresholds = NULL;
    cJSON *feeder = NULL;

    if (state == NULL) {
        return NULL;
    }
    thresholds = sp_build_thresholds_object(&state->thresholds);
    if (thresholds == NULL) {
        return NULL;
    }
    object = cJSON_CreateObject();
    if (object == NULL) {
        cJSON_Delete(thresholds);
        return NULL;
    }
    if (!sp_add_string(object, "mode", sp_protocol_mode_name(state->mode))
        || !sp_add_bool(object, "light_on", state->lightOn)
        || !sp_add_bool(object, "motor_on", state->motorOn)) {
        cJSON_Delete(thresholds);
        cJSON_Delete(object);
        return NULL;
    }
    if (!cJSON_AddItemToObject(object, "thresholds", thresholds)) {
        cJSON_Delete(thresholds);
        cJSON_Delete(object);
        return NULL;
    }
    feeder = cJSON_CreateObject();
    if (feeder == NULL || !sp_add_bool(feeder, "present", 0)
        || !sp_add_number(feeder, "capacity_g", 0.0)
        || !sp_add_number(feeder, "stock_g", 0.0)) {
        cJSON_Delete(feeder);
        cJSON_Delete(object);
        return NULL;
    }
    if (!cJSON_AddItemToObject(object, "feeder", feeder)) {
        cJSON_Delete(feeder);
        cJSON_Delete(object);
        return NULL;
    }
    return object;
}

static cJSON *sp_build_string_array(const char *const *items, size_t count)
{
    cJSON *array = cJSON_CreateArray();
    size_t i;

    if (array == NULL) {
        return NULL;
    }
    for (i = 0; i < count; i++) {
        cJSON *entry = cJSON_CreateString(items[i]);
        if (entry == NULL || !cJSON_AddItemToArray(array, entry)) {
            if (entry != NULL) {
                cJSON_Delete(entry);
            }
            cJSON_Delete(array);
            return NULL;
        }
    }
    return array;
}

int sp_protocol_build_hello(const char *deviceId, uint32_t seq, const char *timestamp,
                            const SpProtocolHelloInfo *info, const SpProtocolStateSnapshot *state,
                            char *out, size_t outCap)
{
    static const char *const capabilities[] = {
        "telemetry", "heartbeat", "light", "motor", "mode", "thresholds"
    };
    cJSON *root = NULL;
    cJSON *payload = NULL;
    cJSON *stateObject = NULL;
    cJSON *caps = NULL;

    if (info == NULL || !sp_text_ok(info->deviceName, 128u)
        || !sp_text_ok(info->model, 128u) || !sp_text_ok(info->firmwareVersion, 128u)
        || info->heartbeatIntervalMs < 50 || info->heartbeatIntervalMs > 3600000) {
        return -1;
    }
    root = sp_create_root(deviceId, "hello", seq, timestamp);
    if (root == NULL) {
        return -1;
    }
    payload = cJSON_CreateObject();
    stateObject = sp_build_state_object(state);
    caps = sp_build_string_array(capabilities, sizeof(capabilities) / sizeof(capabilities[0]));
    if (payload == NULL || stateObject == NULL || caps == NULL) {
        cJSON_Delete(payload);
        cJSON_Delete(stateObject);
        cJSON_Delete(caps);
        cJSON_Delete(root);
        return -1;
    }
    if (!sp_add_string(payload, "device_name", info->deviceName)
        || !sp_add_string(payload, "role", "environment_hub")
        || !sp_add_string(payload, "model", info->model)
        || !sp_add_string(payload, "firmware_version", info->firmwareVersion)
        || !sp_add_number(payload, "heartbeat_interval_ms", (double)info->heartbeatIntervalMs)) {
        cJSON_Delete(payload);
        cJSON_Delete(stateObject);
        cJSON_Delete(caps);
        cJSON_Delete(root);
        return -1;
    }
    if (!cJSON_AddItemToObject(payload, "capabilities", caps)) {
        cJSON_Delete(caps);
        cJSON_Delete(payload);
        cJSON_Delete(stateObject);
        cJSON_Delete(root);
        return -1;
    }
    caps = NULL;
    if (!cJSON_AddItemToObject(payload, "state", stateObject)) {
        cJSON_Delete(stateObject);
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    stateObject = NULL;
    if (!cJSON_AddItemToObject(root, "payload", payload)) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    payload = NULL;
    return sp_finish_frame(root, out, outCap);
}

int sp_protocol_build_heartbeat(const char *deviceId, uint32_t seq, const char *timestamp,
                                uint64_t uptimeMs, char *out, size_t outCap)
{
    cJSON *root = sp_create_root(deviceId, "heartbeat", seq, timestamp);
    cJSON *payload = NULL;

    if (root == NULL) {
        return -1;
    }
    payload = cJSON_CreateObject();
    if (payload == NULL || !sp_add_number(payload, "uptime_ms", (double)uptimeMs)) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    if (!cJSON_AddItemToObject(root, "payload", payload)) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    return sp_finish_frame(root, out, outCap);
}

int sp_protocol_build_telemetry(const char *deviceId, uint32_t seq, const char *timestamp,
                                double temperatureC, double humidityPct, double lightLux,
                                char *out, size_t outCap)
{
    cJSON *root;
    cJSON *payload;

    if (!(temperatureC >= -40.0 && temperatureC <= 80.0)
        || !(humidityPct >= 0.0 && humidityPct <= 100.0)
        || !(lightLux >= 0.0 && lightLux <= 200000.0)) {
        return -1;
    }
    root = sp_create_root(deviceId, "telemetry", seq, timestamp);
    if (root == NULL) {
        return -1;
    }
    payload = cJSON_CreateObject();
    if (payload == NULL
        || !sp_add_number(payload, "temperature_c", sp_round_scaled(temperatureC, 10))
        || !sp_add_number(payload, "humidity_pct", sp_round_scaled(humidityPct, 10))
        || !sp_add_number(payload, "light_lux", sp_round_scaled(lightLux, 1))) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    if (!cJSON_AddItemToObject(root, "payload", payload)) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    return sp_finish_frame(root, out, outCap);
}

static cJSON *sp_build_ack_result(int success, const char *command,
                                  const SpProtocolStateSnapshot *state)
{
    cJSON *result = cJSON_CreateObject();

    if (result == NULL) {
        return NULL;
    }
    if (!success || command == NULL || state == NULL) {
        return result;
    }
    if (strcmp(command, "set_mode") == 0) {
        if (!sp_add_string(result, "mode", sp_protocol_mode_name(state->mode))) {
            cJSON_Delete(result);
            return NULL;
        }
    } else if (strcmp(command, "set_light") == 0) {
        if (!sp_add_bool(result, "light_on", state->lightOn)) {
            cJSON_Delete(result);
            return NULL;
        }
    } else if (strcmp(command, "set_motor") == 0) {
        if (!sp_add_bool(result, "motor_on", state->motorOn)) {
            cJSON_Delete(result);
            return NULL;
        }
    } else if (strcmp(command, "set_thresholds") == 0) {
        cJSON *thresholds = sp_build_thresholds_object(&state->thresholds);
        if (thresholds == NULL || !cJSON_AddItemToObject(result, "thresholds", thresholds)) {
            cJSON_Delete(thresholds);
            cJSON_Delete(result);
            return NULL;
        }
    }
    return result;
}

int sp_protocol_build_ack(const char *deviceId, uint32_t seq, const char *timestamp,
                          const char *requestId, const char *command, int success,
                          const char *status, const char *errorCode, const char *errorMessage,
                          const SpProtocolStateSnapshot *state, char *out, size_t outCap)
{
    cJSON *root = NULL;
    cJSON *payload = NULL;
    cJSON *stateObject = NULL;
    cJSON *result = NULL;

    if (!sp_text_ok(requestId, SP_PROTOCOL_MAX_ID_CHARS) || !sp_text_ok(command, 128u)
        || status == NULL || state == NULL) {
        return -1;
    }
    if (success) {
        if (strcmp(status, "completed") != 0) {
            return -1;
        }
    } else {
        if ((strcmp(status, "failed") != 0 && strcmp(status, "rejected") != 0)
            || errorCode == NULL || errorCode[0] == '\0') {
            return -1;
        }
    }

    root = sp_create_root(deviceId, "ack", seq, timestamp);
    if (root == NULL) {
        return -1;
    }
    if (!sp_add_string(root, "request_id", requestId)) {
        cJSON_Delete(root);
        return -1;
    }
    payload = cJSON_CreateObject();
    stateObject = sp_build_state_object(state);
    result = sp_build_ack_result(success, command, state);
    if (payload == NULL || stateObject == NULL || result == NULL) {
        cJSON_Delete(payload);
        cJSON_Delete(stateObject);
        cJSON_Delete(result);
        cJSON_Delete(root);
        return -1;
    }
    if (!sp_add_string(payload, "command", command)
        || !sp_add_bool(payload, "success", success)
        || !sp_add_string(payload, "status", status)
        || !sp_add_string(payload, "error_code", errorCode != NULL ? errorCode : "")
        || !sp_add_string(payload, "error_message", errorMessage != NULL ? errorMessage : "")) {
        cJSON_Delete(payload);
        cJSON_Delete(stateObject);
        cJSON_Delete(result);
        cJSON_Delete(root);
        return -1;
    }
    if (!cJSON_AddItemToObject(payload, "result", result)) {
        cJSON_Delete(result);
        cJSON_Delete(payload);
        cJSON_Delete(stateObject);
        cJSON_Delete(root);
        return -1;
    }
    result = NULL;
    if (!cJSON_AddItemToObject(payload, "state", stateObject)) {
        cJSON_Delete(stateObject);
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    stateObject = NULL;
    if (!cJSON_AddItemToObject(root, "payload", payload)) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    return sp_finish_frame(root, out, outCap);
}

int sp_protocol_build_status(const char *deviceId, uint32_t seq, const char *timestamp,
                             const char *reasonCode, const char *const *changed, size_t changedCount,
                             const SpProtocolStateSnapshot *state, char *out, size_t outCap)
{
    cJSON *root = NULL;
    cJSON *payload = NULL;
    cJSON *stateObject = NULL;
    cJSON *changedArray = NULL;

    if (!sp_text_ok(reasonCode, 128u) || state == NULL
        || (changed == NULL && changedCount > 0u)) {
        return -1;
    }
    root = sp_create_root(deviceId, "status", seq, timestamp);
    if (root == NULL) {
        return -1;
    }
    payload = cJSON_CreateObject();
    stateObject = sp_build_state_object(state);
    changedArray = sp_build_string_array(changed, changedCount);
    if (payload == NULL || stateObject == NULL || changedArray == NULL) {
        cJSON_Delete(payload);
        cJSON_Delete(stateObject);
        cJSON_Delete(changedArray);
        cJSON_Delete(root);
        return -1;
    }
    if (!sp_add_string(payload, "reason_code", reasonCode)) {
        cJSON_Delete(payload);
        cJSON_Delete(stateObject);
        cJSON_Delete(changedArray);
        cJSON_Delete(root);
        return -1;
    }
    if (!cJSON_AddItemToObject(payload, "changed", changedArray)) {
        cJSON_Delete(changedArray);
        cJSON_Delete(payload);
        cJSON_Delete(stateObject);
        cJSON_Delete(root);
        return -1;
    }
    changedArray = NULL;
    if (!cJSON_AddItemToObject(payload, "state", stateObject)) {
        cJSON_Delete(stateObject);
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    stateObject = NULL;
    if (!cJSON_AddItemToObject(root, "payload", payload)) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    return sp_finish_frame(root, out, outCap);
}

int sp_protocol_build_event(const char *deviceId, uint32_t seq, const char *timestamp,
                            const SpProtocolEventInfo *event, char *out, size_t outCap)
{
    cJSON *root;
    cJSON *payload;

    if (event == NULL || !sp_text_ok(event->event, 64u)) {
        return -1;
    }
    if ((event->hasMode && event->mode != SP_MODE_AUTO && event->mode != SP_MODE_MANUAL)
        || (event->message != NULL && strlen(event->message) > 512u)
        || (event->sensor != NULL && strlen(event->sensor) > 32u)) {
        return -1;
    }
    root = sp_create_root(deviceId, "event", seq, timestamp);
    if (root == NULL) {
        return -1;
    }
    payload = cJSON_CreateObject();
    if (payload == NULL || !sp_add_string(payload, "event", event->event)) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    if ((event->hasActive && !sp_add_bool(payload, "active", event->active))
        || (event->hasMode && !sp_add_string(payload, "mode", sp_protocol_mode_name(event->mode)))
        || (event->hasOutputs && (!sp_add_bool(payload, "light_on", event->lightOn)
                                  || !sp_add_bool(payload, "motor_on", event->motorOn)))
        || (event->message != NULL && !sp_add_string(payload, "message", event->message))
        || (event->sensor != NULL && !sp_add_string(payload, "sensor", event->sensor))) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    if (!cJSON_AddItemToObject(root, "payload", payload)) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    return sp_finish_frame(root, out, outCap);
}

/* ---------------- Qt->device command parser ---------------- */

static int sp_read_json_number(const cJSON *object, const char *key, double *out)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    double value;

    if (!cJSON_IsNumber(item)) {
        return 0;
    }
    value = item->valuedouble;
    if (!(value >= -1000000000.0 && value <= 1000000000.0)) {
        return 0;
    }
    *out = value;
    return 1;
}

static int sp_parse_thresholds_object(const cJSON *object, SpBusinessThresholds *out,
                                      char *error, size_t errorCap)
{
    double tempLow = 0.0;
    double tempHigh = 0.0;
    double tempHyst = 0.0;
    double humLow = 0.0;
    double humHigh = 0.0;
    double humHyst = 0.0;
    double lightOn = 0.0;
    double lightOff = 0.0;
    SpBusinessThresholds value;

    if (!cJSON_IsObject(object)) {
        sp_set_error(error, errorCap, "set_thresholds requires params.thresholds object");
        return 0;
    }
    if (!sp_read_json_number(object, "temp_low_c", &tempLow)
        || !sp_read_json_number(object, "temp_high_c", &tempHigh)
        || !sp_read_json_number(object, "temp_hysteresis_c", &tempHyst)
        || !sp_read_json_number(object, "humidity_low_pct", &humLow)
        || !sp_read_json_number(object, "humidity_high_pct", &humHigh)
        || !sp_read_json_number(object, "humidity_hysteresis_pct", &humHyst)
        || !sp_read_json_number(object, "light_on_below_lux", &lightOn)
        || !sp_read_json_number(object, "light_off_above_lux", &lightOff)) {
        sp_set_error(error, errorCap, "thresholds must contain all 8 finite numeric fields");
        return 0;
    }
    /* Validate in double first so float rounding cannot mask out-of-range input. */
    if (tempLow < -40.0 || tempHigh > 80.0 || tempLow >= tempHigh
        || tempHyst < 0.0 || tempHyst >= tempHigh - tempLow
        || humLow < 0.0 || humHigh > 100.0 || humLow >= humHigh
        || humHyst < 0.0 || humHyst >= humHigh - humLow
        || lightOn < 0.0 || lightOff > 200000.0 || lightOn >= lightOff
        || (lightOff - lightOn) < 1.0) {
        sp_set_error(error, errorCap, "threshold ranges/order/hysteresis are invalid");
        return 0;
    }
    value.tempLowC = (float)tempLow;
    value.tempHighC = (float)tempHigh;
    value.tempHysteresisC = (float)tempHyst;
    value.humidityLowPct = (float)humLow;
    value.humidityHighPct = (float)humHigh;
    value.humidityHysteresisPct = (float)humHyst;
    value.lightOnBelowLux = (float)lightOn;
    value.lightOffAboveLux = (float)lightOff;
    if (!sp_business_validate_thresholds(&value)) {
        sp_set_error(error, errorCap, "threshold ranges/order/hysteresis are invalid");
        return 0;
    }
    *out = value;
    return 1;
}

SpProtocolParseResult sp_protocol_parse_command(const char *frame, size_t frameLen,
                                                const char *expectedDeviceId,
                                                SpProtocolCommand *out)
{
    cJSON *root = NULL;
    const char *parseEnd = NULL;
    const cJSON *protocol = NULL;
    const cJSON *deviceId = NULL;
    const cJSON *msgType = NULL;
    const cJSON *timestamp = NULL;
    const cJSON *payload = NULL;
    const cJSON *requestId = NULL;
    const cJSON *command = NULL;
    const cJSON *params = NULL;
    SpProtocolParseResult result = SP_PROTOCOL_PARSE_OK;

    if (out == NULL) {
        return SP_PROTOCOL_PARSE_INVALID_PAYLOAD;
    }
    memset(out, 0, sizeof(*out));
    if (frame == NULL || frameLen == 0u) {
        return SP_PROTOCOL_PARSE_INVALID_JSON;
    }
    root = cJSON_ParseWithLengthOpts(frame, frameLen + 1u, &parseEnd, 1);
    if (root == NULL || parseEnd != frame + frameLen) {
        cJSON_Delete(root);
        return SP_PROTOCOL_PARSE_INVALID_JSON;
    }
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return SP_PROTOCOL_PARSE_NOT_OBJECT;
    }

    protocol = cJSON_GetObjectItemCaseSensitive(root, "protocol");
    if (!cJSON_IsString(protocol) || strcmp(protocol->valuestring, SP_PROTOCOL_VERSION) != 0) {
        result = SP_PROTOCOL_PARSE_UNSUPPORTED_PROTOCOL;
        goto done;
    }
    deviceId = cJSON_GetObjectItemCaseSensitive(root, "device_id");
    if (!cJSON_IsString(deviceId) || !sp_has_non_space(deviceId->valuestring)) {
        result = SP_PROTOCOL_PARSE_MISSING_FIELD;
        goto done;
    }
    if (strlen(deviceId->valuestring) > SP_PROTOCOL_MAX_ID_CHARS) {
        result = SP_PROTOCOL_PARSE_INVALID_FIELD;
        goto done;
    }
    msgType = cJSON_GetObjectItemCaseSensitive(root, "msg_type");
    if (!cJSON_IsString(msgType) || msgType->valuestring[0] == '\0') {
        result = SP_PROTOCOL_PARSE_MISSING_FIELD;
        goto done;
    }
    if (strcmp(msgType->valuestring, "command") != 0) {
        result = SP_PROTOCOL_PARSE_UNSUPPORTED_MESSAGE;
        goto done;
    }
    timestamp = cJSON_GetObjectItemCaseSensitive(root, "timestamp");
    if (!cJSON_IsString(timestamp) || !sp_protocol_validate_timestamp(timestamp->valuestring)) {
        result = SP_PROTOCOL_PARSE_INVALID_FIELD;
        goto done;
    }
    payload = cJSON_GetObjectItemCaseSensitive(root, "payload");
    if (!cJSON_IsObject(payload)) {
        result = SP_PROTOCOL_PARSE_MISSING_FIELD;
        goto done;
    }
    requestId = cJSON_GetObjectItemCaseSensitive(root, "request_id");
    if (!cJSON_IsString(requestId) || requestId->valuestring[0] == '\0') {
        result = SP_PROTOCOL_PARSE_MISSING_FIELD;
        goto done;
    }
    if (strlen(requestId->valuestring) > SP_PROTOCOL_MAX_ID_CHARS) {
        result = SP_PROTOCOL_PARSE_INVALID_FIELD;
        goto done;
    }
    if (expectedDeviceId == NULL || strcmp(deviceId->valuestring, expectedDeviceId) != 0) {
        result = SP_PROTOCOL_PARSE_DEVICE_MISMATCH;
        goto done;
    }

    sp_copy_text(out->requestId, sizeof(out->requestId), requestId->valuestring);
    command = cJSON_GetObjectItemCaseSensitive(payload, "command");
    if (!cJSON_IsString(command) || command->valuestring[0] == '\0'
        || strlen(command->valuestring) > SP_PROTOCOL_MAX_ID_CHARS) {
        result = SP_PROTOCOL_PARSE_INVALID_PAYLOAD;
        goto done;
    }
    sp_copy_text(out->command, sizeof(out->command), command->valuestring);

    if (strcmp(out->command, "set_mode") == 0) {
        out->type = SP_PROTOCOL_CMD_SET_MODE;
    } else if (strcmp(out->command, "set_light") == 0) {
        out->type = SP_PROTOCOL_CMD_SET_LIGHT;
    } else if (strcmp(out->command, "set_motor") == 0) {
        out->type = SP_PROTOCOL_CMD_SET_MOTOR;
    } else if (strcmp(out->command, "set_thresholds") == 0) {
        out->type = SP_PROTOCOL_CMD_SET_THRESHOLDS;
    } else if (strcmp(out->command, "feed") == 0) {
        out->type = SP_PROTOCOL_CMD_FEED;
    } else if (strcmp(out->command, "refill") == 0) {
        out->type = SP_PROTOCOL_CMD_REFILL;
    } else {
        out->type = SP_PROTOCOL_CMD_UNKNOWN;
    }

    params = cJSON_GetObjectItemCaseSensitive(payload, "params");
    if (!cJSON_IsObject(params)) {
        out->paramsValid = 0;
        sp_set_error(out->paramError, sizeof(out->paramError), "payload.params must be an object");
        goto done;
    }
    out->paramsValid = 1;

    switch (out->type) {
    case SP_PROTOCOL_CMD_SET_MODE: {
        const cJSON *mode = cJSON_GetObjectItemCaseSensitive(params, "mode");
        if (!cJSON_IsString(mode)
            || (strcmp(mode->valuestring, "auto") != 0
                && strcmp(mode->valuestring, "manual") != 0)) {
            out->paramsValid = 0;
            sp_set_error(out->paramError, sizeof(out->paramError), "set_mode requires mode=auto|manual");
        } else {
            out->mode = (strcmp(mode->valuestring, "manual") == 0) ? SP_MODE_MANUAL : SP_MODE_AUTO;
        }
        break;
    }
    case SP_PROTOCOL_CMD_SET_LIGHT:
    case SP_PROTOCOL_CMD_SET_MOTOR: {
        const cJSON *on = cJSON_GetObjectItemCaseSensitive(params, "on");
        if (!cJSON_IsBool(on)) {
            out->paramsValid = 0;
            sp_set_error(out->paramError, sizeof(out->paramError), "command requires boolean params.on");
        } else {
            out->on = cJSON_IsTrue(on) ? 1 : 0;
        }
        break;
    }
    case SP_PROTOCOL_CMD_SET_THRESHOLDS: {
        const cJSON *thresholds = cJSON_GetObjectItemCaseSensitive(params, "thresholds");
        if (!sp_parse_thresholds_object(thresholds, &out->thresholds,
                                        out->paramError, sizeof(out->paramError))) {
            out->paramsValid = 0;
        }
        break;
    }
    case SP_PROTOCOL_CMD_FEED: {
        double weight = 0.0;
        if (!sp_read_json_number(params, "weight_g", &weight) || weight <= 0.0 || weight > 5000.0) {
            out->paramsValid = 0;
            sp_set_error(out->paramError, sizeof(out->paramError), "feed.weight_g must be in (0, 5000]");
        } else {
            out->amountG = weight;
        }
        break;
    }
    case SP_PROTOCOL_CMD_REFILL: {
        double amount = 0.0;
        if (!sp_read_json_number(params, "amount_g", &amount) || amount <= 0.0 || amount > 5000.0) {
            out->paramsValid = 0;
            sp_set_error(out->paramError, sizeof(out->paramError), "refill.amount_g must be in (0, 5000]");
        } else {
            out->amountG = amount;
        }
        break;
    }
    case SP_PROTOCOL_CMD_UNKNOWN:
    default:
        break;
    }

done:
    cJSON_Delete(root);
    return result;
}

const char *sp_protocol_parse_result_name(SpProtocolParseResult result)
{
    switch (result) {
    case SP_PROTOCOL_PARSE_OK: return "OK";
    case SP_PROTOCOL_PARSE_DEVICE_MISMATCH: return "DEVICE_MISMATCH";
    case SP_PROTOCOL_PARSE_INVALID_JSON: return "INVALID_JSON";
    case SP_PROTOCOL_PARSE_NOT_OBJECT: return "NOT_OBJECT";
    case SP_PROTOCOL_PARSE_UNSUPPORTED_PROTOCOL: return "UNSUPPORTED_PROTOCOL";
    case SP_PROTOCOL_PARSE_MISSING_FIELD: return "MISSING_FIELD";
    case SP_PROTOCOL_PARSE_INVALID_FIELD: return "INVALID_FIELD";
    case SP_PROTOCOL_PARSE_UNSUPPORTED_MESSAGE: return "UNSUPPORTED_MESSAGE";
    case SP_PROTOCOL_PARSE_INVALID_PAYLOAD: return "INVALID_PAYLOAD";
    default: return "UNKNOWN";
    }
}

/* ---------------- duplicate request_id ACK cache ---------------- */

void sp_protocol_ack_cache_init(SpProtocolAckCache *cache)
{
    if (cache != NULL) {
        memset(cache, 0, sizeof(*cache));
    }
}

const char *sp_protocol_ack_cache_get(const SpProtocolAckCache *cache, const char *requestId,
                                      size_t *frameLen)
{
    int i;

    if (cache == NULL || requestId == NULL) {
        return NULL;
    }
    for (i = 0; i < SP_PROTOCOL_ACK_CACHE_SLOTS; i++) {
        const SpProtocolAckCacheEntry *entry = &cache->entries[i];
        if (entry->used && strcmp(entry->requestId, requestId) == 0) {
            if (frameLen != NULL) {
                *frameLen = entry->frameLen;
            }
            return entry->frame;
        }
    }
    return NULL;
}

int sp_protocol_ack_cache_put(SpProtocolAckCache *cache, const char *requestId,
                              const char *frame, size_t frameLen)
{
    int i;
    int slot = -1;
    SpProtocolAckCacheEntry *entry;

    if (cache == NULL || !sp_text_ok(requestId, SP_PROTOCOL_MAX_ID_CHARS)
        || frame == NULL || frameLen == 0u || frameLen >= SP_PROTOCOL_ACK_CACHE_FRAME) {
        return -1;
    }
    for (i = 0; i < SP_PROTOCOL_ACK_CACHE_SLOTS; i++) {
        if (cache->entries[i].used
            && strcmp(cache->entries[i].requestId, requestId) == 0) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        slot = cache->nextSlot % SP_PROTOCOL_ACK_CACHE_SLOTS;
        cache->nextSlot = (slot + 1) % SP_PROTOCOL_ACK_CACHE_SLOTS;
    }
    entry = &cache->entries[slot];
    memset(entry, 0, sizeof(*entry));
    sp_copy_text(entry->requestId, sizeof(entry->requestId), requestId);
    memcpy(entry->frame, frame, frameLen);
    entry->frame[frameLen] = '\0';
    entry->frameLen = frameLen;
    entry->used = 1;
    return 0;
}

int sp_protocol_refresh_cached_ack(const char *cachedFrame, size_t cachedLen,
                                   const char *deviceId, uint32_t seq, const char *timestamp,
                                   char *out, size_t outCap)
{
    cJSON *root;
    cJSON *seqItem;
    cJSON *timestampItem;

    if (cachedFrame == NULL || cachedLen == 0u || seq == 0u
        || !sp_text_ok(deviceId, SP_PROTOCOL_MAX_ID_CHARS)
        || !sp_protocol_validate_timestamp(timestamp)) {
        return -1;
    }
    root = cJSON_ParseWithLength(cachedFrame, cachedLen + 1u);
    if (root == NULL || !cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return -1;
    }
    seqItem = cJSON_GetObjectItemCaseSensitive(root, "seq");
    timestampItem = cJSON_GetObjectItemCaseSensitive(root, "timestamp");
    if (!cJSON_IsNumber(seqItem) || !cJSON_IsString(timestampItem)) {
        cJSON_Delete(root);
        return -1;
    }
    cJSON_SetNumberValue(seqItem, (double)seq);
    if (cJSON_SetValuestring(timestampItem, timestamp) == NULL
        && strcmp(cJSON_GetStringValue(timestampItem), timestamp) != 0) {
        cJSON_Delete(root);
        return -1;
    }
    return sp_finish_frame(root, out, outCap);
}
