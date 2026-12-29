/*
 * Independent GPS outbound protocol builders (cJSON + newline framing).
 * Only hello/heartbeat/gps messages are produced in step B; command/ACK
 * handling and Qt/common protocol changes are outside this step.
 */

#include "gps_protocol.h"

#include <stddef.h>
#include <string.h>

#include "cJSON.h"

#define GPS_PROTOCOL_MAX_TEXT_CHARS 128U

static int gps_is_leap_year(unsigned int year)
{
    return (year % 4U == 0U) && ((year % 100U != 0U) || (year % 400U == 0U));
}

static unsigned int gps_days_in_year(unsigned int year)
{
    return gps_is_leap_year(year) ? 366U : 365U;
}

static unsigned int gps_days_in_month(unsigned int year, unsigned int month)
{
    static const unsigned int days[12] = {
        31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U
    };
    unsigned int result;

    if (month < 1U || month > 12U) {
        return 0U;
    }
    result = days[month - 1U];
    if (month == 2U && gps_is_leap_year(year)) {
        result = 29U;
    }
    return result;
}

static void gps_put_digits(char *dst, unsigned int value, int width)
{
    int i;

    for (i = width - 1; i >= 0; i--) {
        dst[i] = (char)('0' + (value % 10U));
        value /= 10U;
    }
}

void gps_protocol_format_utc_timestamp(uint64_t unixUtcMs, char *out, size_t outCap)
{
    uint64_t totalSeconds;
    unsigned int millis;
    unsigned int days;
    unsigned int secondsOfDay;
    unsigned int hour;
    unsigned int minute;
    unsigned int second;
    unsigned int year;
    unsigned int month;
    unsigned int day;
    unsigned int dim;

    if (out == NULL || outCap < 25U) {
        return;
    }

    totalSeconds = unixUtcMs / 1000ULL;
    millis = (unsigned int)(unixUtcMs % 1000ULL);
    days = (unsigned int)(totalSeconds / 86400ULL);
    secondsOfDay = (unsigned int)(totalSeconds % 86400ULL);
    hour = secondsOfDay / 3600U;
    minute = (secondsOfDay % 3600U) / 60U;
    second = secondsOfDay % 60U;

    year = 1970U;
    while (year < 9999U && days >= gps_days_in_year(year)) {
        days -= gps_days_in_year(year);
        year++;
    }
    month = 1U;
    for (;;) {
        dim = gps_days_in_month(year, month);
        if (month >= 12U || days < dim) {
            break;
        }
        days -= dim;
        month++;
    }
    day = days + 1U;

    gps_put_digits(out + 0, year, 4);
    out[4] = '-';
    gps_put_digits(out + 5, month, 2);
    out[7] = '-';
    gps_put_digits(out + 8, day, 2);
    out[10] = 'T';
    gps_put_digits(out + 11, hour, 2);
    out[13] = ':';
    gps_put_digits(out + 14, minute, 2);
    out[16] = ':';
    gps_put_digits(out + 17, second, 2);
    out[19] = '.';
    gps_put_digits(out + 20, millis, 3);
    out[23] = 'Z';
    out[24] = '\0';
}

static int gps_parse_fixed_digits(const char *text, size_t count,
                                  unsigned int *outValue)
{
    unsigned int value = 0U;
    size_t i;

    if (text == NULL || outValue == NULL) {
        return 0;
    }
    for (i = 0U; i < count; i++) {
        if (text[i] < '0' || text[i] > '9') {
            return 0;
        }
        value = value * 10U + (unsigned int)(text[i] - '0');
    }
    *outValue = value;
    return 1;
}

static int64_t gps_days_from_civil(int year, unsigned int month,
                                   unsigned int day)
{
    int y = year - ((month <= 2U) ? 1 : 0);
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned int yoe = (unsigned int)(y - era * 400);
    int m = (int)month;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + (int)day - 1;
    unsigned int doe = yoe * 365U + yoe / 4U - yoe / 100U + (unsigned int)doy;

    return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

bool gps_protocol_parse_rmc_utc(const char *utcDate, const char *utcTime,
                                uint64_t *unixUtcMs)
{
    unsigned int day;
    unsigned int month;
    unsigned int yy;
    unsigned int year;
    unsigned int hour;
    unsigned int minute;
    unsigned int second;
    unsigned int millis = 0U;
    size_t timeLen;
    int64_t days;

    if (utcDate == NULL || utcTime == NULL || unixUtcMs == NULL) {
        return false;
    }
    if (strlen(utcDate) != 6U) {
        return false;
    }
    if (!gps_parse_fixed_digits(utcDate, 2U, &day) ||
        !gps_parse_fixed_digits(utcDate + 2U, 2U, &month) ||
        !gps_parse_fixed_digits(utcDate + 4U, 2U, &yy)) {
        return false;
    }
    year = 2000U + yy;
    if (month < 1U || month > 12U || day < 1U ||
        day > gps_days_in_month(year, month)) {
        return false;
    }

    timeLen = strlen(utcTime);
    if (timeLen < 6U) {
        return false;
    }
    if (!gps_parse_fixed_digits(utcTime, 2U, &hour) ||
        !gps_parse_fixed_digits(utcTime + 2U, 2U, &minute) ||
        !gps_parse_fixed_digits(utcTime + 4U, 2U, &second)) {
        return false;
    }
    if (hour > 23U || minute > 59U || second > 59U) {
        return false;
    }
    if (timeLen > 6U) {
        size_t fracDigits;
        size_t i;

        if (utcTime[6] != '.') {
            return false;
        }
        fracDigits = timeLen - 7U;
        if (fracDigits == 0U || fracDigits > 3U) {
            return false;
        }
        for (i = 0U; i < 3U; i++) {
            unsigned int digit = 0U;
            if (i < fracDigits) {
                if (utcTime[7U + i] < '0' || utcTime[7U + i] > '9') {
                    return false;
                }
                digit = (unsigned int)(utcTime[7U + i] - '0');
            }
            millis = millis * 10U + digit;
        }
    }

    days = gps_days_from_civil((int)year, month, day);
    if (days < 0) {
        return false;
    }
    *unixUtcMs = (uint64_t)days * 86400000ULL +
                 (uint64_t)hour * 3600000ULL +
                 (uint64_t)minute * 60000ULL +
                 (uint64_t)second * 1000ULL +
                 (uint64_t)millis;
    return true;
}

static int gps_text_ok(const char *text)
{
    size_t n;

    if (text == NULL) {
        return 0;
    }
    n = strlen(text);
    return n > 0U && n <= GPS_PROTOCOL_MAX_TEXT_CHARS;
}

static int gps_timestamp_shape_ok(const char *timestamp)
{
    size_t i;

    if (timestamp == NULL || strlen(timestamp) != 24U) {
        return 0;
    }
    for (i = 0U; i < 24U; i++) {
        int is_separator_pos = (i == 4U || i == 7U || i == 10U || i == 13U ||
                                i == 16U || i == 19U || i == 23U);

        if (!is_separator_pos && (timestamp[i] < '0' || timestamp[i] > '9')) {
            return 0;
        }
    }
    return timestamp[4] == '-' && timestamp[7] == '-' && timestamp[10] == 'T' &&
           timestamp[13] == ':' && timestamp[16] == ':' && timestamp[19] == '.' &&
           timestamp[23] == 'Z';
}

static int gps_add_string(cJSON *object, const char *name, const char *value)
{
    return object != NULL && value != NULL &&
           cJSON_AddStringToObject(object, name, value) != NULL;
}

static int gps_add_bool(cJSON *object, const char *name, int value)
{
    return object != NULL &&
           cJSON_AddBoolToObject(object, name, value ? 1 : 0) != NULL;
}

static int gps_add_number(cJSON *object, const char *name, double value)
{
    return object != NULL &&
           cJSON_AddNumberToObject(object, name, value) != NULL;
}

static cJSON *gps_create_root(const char *deviceId, const char *msgType,
                              uint32_t seq, const char *timestamp)
{
    cJSON *root;
    int timeSynced = (timestamp != NULL);

    if (!gps_text_ok(deviceId) || msgType == NULL || seq == 0U) {
        return NULL;
    }
    if (timeSynced && !gps_timestamp_shape_ok(timestamp)) {
        return NULL;
    }
    root = cJSON_CreateObject();
    if (root == NULL) {
        return NULL;
    }
    if (!gps_add_string(root, "protocol", GPS_PROTOCOL_VERSION) ||
        !gps_add_string(root, "device_id", deviceId) ||
        !gps_add_string(root, "msg_type", msgType) ||
        !gps_add_number(root, "seq", (double)seq)) {
        cJSON_Delete(root);
        return NULL;
    }
    if (timeSynced) {
        if (!gps_add_string(root, "timestamp", timestamp) ||
            !gps_add_bool(root, "time_synced", 1)) {
            cJSON_Delete(root);
            return NULL;
        }
    } else {
        /* Explicit pre-UTC envelope; never fabricate a date/time string. */
        if (cJSON_AddNullToObject(root, "timestamp") == NULL ||
            !gps_add_bool(root, "time_synced", 0)) {
            cJSON_Delete(root);
            return NULL;
        }
    }
    if (!gps_add_string(root, "source", GPS_PROTOCOL_SOURCE)) {
        cJSON_Delete(root);
        return NULL;
    }
    return root;
}

static int gps_finish_frame(cJSON *root, char *out, size_t outCap)
{
    char *text;
    size_t len;

    if (root == NULL || out == NULL || outCap < 2U) {
        cJSON_Delete(root);
        return -1;
    }
    text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (text == NULL) {
        return -1;
    }
    len = strlen(text);
    if (len + 2U > outCap) {
        cJSON_free(text);
        return -1;
    }
    memcpy(out, text, len);
    out[len] = '\n';
    out[len + 1U] = '\0';
    cJSON_free(text);
    return (int)(len + 1U);
}

static cJSON *gps_build_default_state(void)
{
    cJSON *state = cJSON_CreateObject();
    cJSON *thresholds = NULL;
    cJSON *feeder = NULL;

    if (state == NULL) {
        return NULL;
    }
    if (!gps_add_string(state, "mode", "manual") ||
        !gps_add_bool(state, "light_on", 0) ||
        !gps_add_bool(state, "motor_on", 0)) {
        cJSON_Delete(state);
        return NULL;
    }

    thresholds = cJSON_CreateObject();
    if (thresholds == NULL ||
        !gps_add_number(thresholds, "temp_low_c", 10.0) ||
        !gps_add_number(thresholds, "temp_high_c", 30.0) ||
        !gps_add_number(thresholds, "temp_hysteresis_c", 1.0) ||
        !gps_add_number(thresholds, "humidity_low_pct", 25.0) ||
        !gps_add_number(thresholds, "humidity_high_pct", 70.0) ||
        !gps_add_number(thresholds, "humidity_hysteresis_pct", 5.0) ||
        !gps_add_number(thresholds, "light_on_below_lux", 150.0) ||
        !gps_add_number(thresholds, "light_off_above_lux", 300.0)) {
        cJSON_Delete(thresholds);
        cJSON_Delete(state);
        return NULL;
    }
    if (!cJSON_AddItemToObject(state, "thresholds", thresholds)) {
        cJSON_Delete(thresholds);
        cJSON_Delete(state);
        return NULL;
    }
    thresholds = NULL;

    feeder = cJSON_CreateObject();
    if (feeder == NULL ||
        !gps_add_bool(feeder, "present", 0) ||
        !gps_add_number(feeder, "capacity_g", 0.0) ||
        !gps_add_number(feeder, "stock_g", 0.0)) {
        cJSON_Delete(feeder);
        cJSON_Delete(state);
        return NULL;
    }
    if (!cJSON_AddItemToObject(state, "feeder", feeder)) {
        cJSON_Delete(feeder);
        cJSON_Delete(state);
        return NULL;
    }
    return state;
}

int gps_protocol_build_hello(const GpsProtocolHelloInfo *info, uint32_t seq,
                             const char *timestamp, char *out, size_t outCap)
{
    static const char *const capabilities[] = { "heartbeat", "gps" };
    cJSON *root = NULL;
    cJSON *payload = NULL;
    cJSON *caps = NULL;
    cJSON *state = NULL;
    size_t i;

    if (info == NULL || !gps_text_ok(info->deviceId) ||
        !gps_text_ok(info->deviceName) || !gps_text_ok(info->model) ||
        !gps_text_ok(info->firmwareVersion) ||
        info->heartbeatIntervalMs < 50 || info->heartbeatIntervalMs > 3600000) {
        return -1;
    }
    root = gps_create_root(info->deviceId, "hello", seq, timestamp);
    if (root == NULL) {
        return -1;
    }
    payload = cJSON_CreateObject();
    caps = cJSON_CreateArray();
    state = gps_build_default_state();
    if (payload == NULL || caps == NULL || state == NULL) {
        cJSON_Delete(payload);
        cJSON_Delete(caps);
        cJSON_Delete(state);
        cJSON_Delete(root);
        return -1;
    }
    for (i = 0U; i < sizeof(capabilities) / sizeof(capabilities[0]); i++) {
        cJSON *entry = cJSON_CreateString(capabilities[i]);

        if (entry == NULL || !cJSON_AddItemToArray(caps, entry)) {
            if (entry != NULL) {
                cJSON_Delete(entry);
            }
            cJSON_Delete(payload);
            cJSON_Delete(caps);
            cJSON_Delete(state);
            cJSON_Delete(root);
            return -1;
        }
    }

    if (!gps_add_string(payload, "device_name", info->deviceName) ||
        !gps_add_string(payload, "role", "gps_tracker") ||
        !gps_add_string(payload, "model", info->model) ||
        !gps_add_string(payload, "firmware_version", info->firmwareVersion) ||
        !gps_add_number(payload, "heartbeat_interval_ms",
                        (double)info->heartbeatIntervalMs)) {
        cJSON_Delete(payload);
        cJSON_Delete(caps);
        cJSON_Delete(state);
        cJSON_Delete(root);
        return -1;
    }
    if (!cJSON_AddItemToObject(payload, "capabilities", caps)) {
        cJSON_Delete(caps);
        cJSON_Delete(payload);
        cJSON_Delete(state);
        cJSON_Delete(root);
        return -1;
    }
    caps = NULL;
    if (!cJSON_AddItemToObject(payload, "state", state)) {
        cJSON_Delete(state);
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    state = NULL;
    if (!cJSON_AddItemToObject(root, "payload", payload)) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    payload = NULL;
    return gps_finish_frame(root, out, outCap);
}

int gps_protocol_build_heartbeat(const char *deviceId, uint32_t seq,
                                 const char *timestamp, uint64_t uptimeMs,
                                 char *out, size_t outCap)
{
    cJSON *root = gps_create_root(deviceId, "heartbeat", seq, timestamp);
    cJSON *payload = NULL;

    if (root == NULL) {
        return -1;
    }
    payload = cJSON_CreateObject();
    if (payload == NULL ||
        !gps_add_number(payload, "uptime_ms", (double)uptimeMs)) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    if (!cJSON_AddItemToObject(root, "payload", payload)) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    payload = NULL;
    return gps_finish_frame(root, out, outCap);
}

int gps_protocol_build_gps(const char *deviceId, uint32_t seq,
                           const char *timestamp, bool valid,
                           const char *status, double latitude,
                           double longitude, char *out, size_t outCap)
{
    cJSON *root;
    cJSON *payload;

    if (deviceId == NULL || status == NULL) {
        return -1;
    }
    if (valid) {
        if (timestamp == NULL ||
            strcmp(status, "fixed") != 0 ||
            !(latitude >= -90.0 && latitude <= 90.0) ||
            !(longitude >= -180.0 && longitude <= 180.0)) {
            return -1;
        }
    } else {
        if (strcmp(status, "searching") != 0 &&
            strcmp(status, "no_fix") != 0 &&
            strcmp(status, "unavailable") != 0) {
            return -1;
        }
    }

    root = gps_create_root(deviceId, "gps", seq, timestamp);
    if (root == NULL) {
        return -1;
    }
    payload = cJSON_CreateObject();
    if (payload == NULL || !gps_add_bool(payload, "valid", valid ? 1 : 0) ||
        !gps_add_string(payload, "status", status)) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    if (valid) {
        if (!gps_add_number(payload, "latitude", latitude) ||
            !gps_add_number(payload, "longitude", longitude)) {
            cJSON_Delete(payload);
            cJSON_Delete(root);
            return -1;
        }
    }
    /*
     * For valid=false no latitude/longitude fields are added; invalid/old
     * coordinates are never emitted as current position.
     */
    if (!cJSON_AddItemToObject(root, "payload", payload)) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return -1;
    }
    payload = NULL;
    return gps_finish_frame(root, out, outCap);
}
