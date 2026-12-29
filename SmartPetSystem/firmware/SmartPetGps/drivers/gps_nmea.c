/*
 * Pure C NMEA line assembler and RMC parser for the GPS tracking extension.
 * No SDK, RTOS, locale or dynamic allocation dependency.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "gps_nmea.h"

#define GPS_NMEA_MAX_FIELDS 16U
#define GPS_NMEA_MAX_COORD_TEXT_LEN 32U
#define GPS_NMEA_MAX_FRAC_DIGITS 12U

static int gps_nmea_hex_nibble(char c)
{
    if (c >= '0' && c <= '9') {
        return (int)(c - '0');
    }
    if (c >= 'A' && c <= 'F') {
        return (int)(c - 'A') + 10;
    }
    if (c >= 'a' && c <= 'f') {
        return (int)(c - 'a') + 10;
    }
    return -1;
}

static bool gps_nmea_copy_field(const char *src, char *dst, size_t capacity)
{
    size_t length;

    if (src == NULL || dst == NULL || capacity == 0U) {
        return false;
    }

    length = strlen(src);
    if (length >= capacity) {
        return false;
    }

    memcpy(dst, src, length + 1U);
    return true;
}

/*
 * Parse ddmm.mmmm / dddmm.mmmm with an explicit N/S/E/W hemisphere.
 * Manual decimal parsing avoids locale-dependent atof()/strtod().
 */
static bool gps_nmea_parse_coordinate(const char *text,
                                      const char *hemisphere,
                                      bool is_latitude, double *out_value)
{
    size_t degree_digits;
    size_t prefix_digits;
    size_t length;
    size_t i;
    size_t fractional_digits;
    unsigned int degrees = 0U;
    unsigned int minutes = 0U;
    double fraction = 0.0;
    double scale = 0.1;
    double value;
    double limit;
    char ns_ew;

    if (text == NULL || hemisphere == NULL || out_value == NULL) {
        return false;
    }

    length = strlen(text);
    if (length == 0U || length > GPS_NMEA_MAX_COORD_TEXT_LEN) {
        return false;
    }

    if (hemisphere[0] == '\0' || hemisphere[1] != '\0') {
        return false;
    }
    ns_ew = hemisphere[0];
    if (is_latitude) {
        if (ns_ew != 'N' && ns_ew != 'S') {
            return false;
        }
    } else {
        if (ns_ew != 'E' && ns_ew != 'W') {
            return false;
        }
    }

    degree_digits = is_latitude ? 2U : 3U;
    prefix_digits = degree_digits + 2U; /* degrees followed by two minute digits */
    if (length < prefix_digits) {
        return false;
    }

    for (i = 0U; i < degree_digits; i++) {
        char c = text[i];
        if (c < '0' || c > '9') {
            return false;
        }
        degrees = degrees * 10U + (unsigned int)(c - '0');
    }
    for (i = degree_digits; i < prefix_digits; i++) {
        char c = text[i];
        if (c < '0' || c > '9') {
            return false;
        }
        minutes = minutes * 10U + (unsigned int)(c - '0');
    }
    if (minutes >= 60U) {
        return false;
    }

    if (length > prefix_digits) {
        if (text[prefix_digits] != '.') {
            return false;
        }
        fractional_digits = length - prefix_digits - 1U;
        if (fractional_digits == 0U || fractional_digits > GPS_NMEA_MAX_FRAC_DIGITS) {
            return false;
        }
        for (i = 0U; i < fractional_digits; i++) {
            char c = text[prefix_digits + 1U + i];
            if (c < '0' || c > '9') {
                return false;
            }
            fraction += (double)(c - '0') * scale;
            scale *= 0.1;
        }
    }

    value = (double)degrees + ((double)minutes + fraction) / 60.0;
    limit = is_latitude ? 90.0 : 180.0;
    if (!(value >= 0.0 && value <= limit)) {
        return false;
    }

    if ((is_latitude && ns_ew == 'S') || (!is_latitude && ns_ew == 'W')) {
        value = -value;
    }
    if (value == 0.0) {
        value = 0.0; /* Normalize negative zero. */
    }

    *out_value = value;
    return true;
}

static bool gps_nmea_is_rmc_talker(const char *field0)
{
    return (strcmp(field0, "GPRMC") == 0 || strcmp(field0, "GNRMC") == 0);
}

static size_t gps_nmea_split_fields(char *payload, char *fields[],
                                    size_t max_fields)
{
    size_t count = 1U;
    char *p;

    fields[0] = payload;
    for (p = payload; *p != '\0'; p++) {
        if (*p == ',') {
            *p = '\0';
            if (count < max_fields) {
                fields[count] = p + 1;
            }
            count++;
        }
    }
    return count;
}

static GpsNmeaEvent gps_nmea_process_line(GpsNmeaParser *parser,
                                          GpsRmcSentence *out_sentence)
{
    size_t length = (size_t)parser->length;
    int high;
    int low;
    uint8_t expected;
    uint8_t actual = 0U;
    size_t i;
    char *payload;
    char *fields[GPS_NMEA_MAX_FIELDS];
    size_t field_count;
    GpsRmcSentence result;
    bool lat_empty;
    bool ns_empty;
    bool lon_empty;
    bool ew_empty;

    parser->stats.sentences_completed++;

    /* Minimum legal wrapper: $<talker/type>*HH, but still validate full RMC. */
    if (length < 7U || parser->sentence[0] != '$' ||
        parser->sentence[length - 3U] != '*') {
        parser->stats.bad_format++;
        return GPS_NMEA_EVENT_BAD_FORMAT;
    }

    high = gps_nmea_hex_nibble(parser->sentence[length - 2U]);
    low = gps_nmea_hex_nibble(parser->sentence[length - 1U]);
    if (high < 0 || low < 0) {
        parser->stats.bad_format++;
        return GPS_NMEA_EVENT_BAD_FORMAT;
    }
    expected = (uint8_t)((high << 4) | low);

    /* XOR all characters strictly between '$' and '*'. */
    for (i = 1U; i < length - 3U; i++) {
        actual ^= (uint8_t)parser->sentence[i];
    }
    if (actual != expected) {
        parser->stats.checksum_fail++;
        return GPS_NMEA_EVENT_CHECKSUM_ERROR;
    }

    parser->sentence[length - 3U] = '\0';
    payload = &parser->sentence[1];
    field_count = gps_nmea_split_fields(payload, fields, GPS_NMEA_MAX_FIELDS);
    if (field_count < 1U || fields[0] == NULL || fields[0][0] == '\0') {
        parser->stats.bad_format++;
        return GPS_NMEA_EVENT_BAD_FORMAT;
    }

    if (!gps_nmea_is_rmc_talker(fields[0])) {
        parser->stats.ignored_sentences++;
        return GPS_NMEA_EVENT_NONE;
    }

    /* At least fields 0..7 (time, status, lat, N/S, lon, E/W, speed) present. */
    if (field_count < 8U) {
        parser->stats.bad_field++;
        return GPS_NMEA_EVENT_BAD_FIELD;
    }

    memset(&result, 0, sizeof(result));
    if (!gps_nmea_copy_field(fields[1], result.utc_time,
                             sizeof(result.utc_time))) {
        parser->stats.bad_field++;
        return GPS_NMEA_EVENT_BAD_FIELD;
    }
    if (field_count > 9U && fields[9][0] != '\0') {
        if (!gps_nmea_copy_field(fields[9], result.utc_date,
                                 sizeof(result.utc_date))) {
            parser->stats.bad_field++;
            return GPS_NMEA_EVENT_BAD_FIELD;
        }
    }

    if (strcmp(fields[2], "A") == 0) {
        result.fix_valid = true;
    } else if (strcmp(fields[2], "V") == 0) {
        result.fix_valid = false;
    } else {
        parser->stats.bad_field++;
        return GPS_NMEA_EVENT_BAD_FIELD;
    }

    lat_empty = (fields[3][0] == '\0');
    ns_empty = (fields[4][0] == '\0');
    lon_empty = (fields[5][0] == '\0');
    ew_empty = (fields[6][0] == '\0');

    if (result.fix_valid) {
        if (!gps_nmea_parse_coordinate(fields[3], fields[4], true,
                                       &result.latitude) ||
            !gps_nmea_parse_coordinate(fields[5], fields[6], false,
                                       &result.longitude)) {
            parser->stats.bad_field++;
            return GPS_NMEA_EVENT_BAD_FIELD;
        }
    } else {
        /*
         * A legal no-fix RMC commonly has empty coordinate fields. If any
         * coordinate/hemisphere is present, all four must be syntactically
         * valid; a malformed V sentence must not become a legal NO_FIX event.
         */
        if (lat_empty || ns_empty || lon_empty || ew_empty) {
            if (!(lat_empty && ns_empty && lon_empty && ew_empty)) {
                parser->stats.bad_field++;
                return GPS_NMEA_EVENT_BAD_FIELD;
            }
        } else {
            double lat;
            double lon;

            if (!gps_nmea_parse_coordinate(fields[3], fields[4], true, &lat) ||
                !gps_nmea_parse_coordinate(fields[5], fields[6], false, &lon)) {
                parser->stats.bad_field++;
                return GPS_NMEA_EVENT_BAD_FIELD;
            }
        }
    }

    if (out_sentence != NULL) {
        *out_sentence = result;
    }
    if (result.fix_valid) {
        parser->stats.rmc_valid++;
    } else {
        parser->stats.rmc_no_fix++;
    }
    return GPS_NMEA_EVENT_RMC;
}

void gps_nmea_init(GpsNmeaParser *parser)
{
    if (parser == NULL) {
        return;
    }
    memset(parser, 0, sizeof(*parser));
}

GpsNmeaEvent gps_nmea_feed_byte(GpsNmeaParser *parser, uint8_t byte,
                                GpsRmcSentence *out_sentence)
{
    if (parser == NULL) {
        return GPS_NMEA_EVENT_NONE;
    }

    parser->stats.bytes_received++;

    /* CR is discarded; LF terminates a sentence. */
    if (byte == (uint8_t)'\r') {
        return GPS_NMEA_EVENT_NONE;
    }

    if (parser->discard_until_newline) {
        if (byte == (uint8_t)'\n') {
            parser->discard_until_newline = false;
            parser->in_sentence = false;
            parser->length = 0U;
            return GPS_NMEA_EVENT_OVERLONG;
        }
        return GPS_NMEA_EVENT_NONE;
    }

    if (byte == (uint8_t)'\n') {
        GpsNmeaEvent event;
        uint16_t length = parser->length;

        parser->in_sentence = false;
        if (length == 0U) {
            return GPS_NMEA_EVENT_NONE;
        }
        parser->sentence[length] = '\0';
        event = gps_nmea_process_line(parser, out_sentence);
        parser->length = 0U;
        return event;
    }

    if (byte == (uint8_t)'$') {
        if (parser->in_sentence) {
            /* Previous sentence never reached LF; drop it and resynchronize. */
            parser->stats.resync_drop++;
        }
        parser->in_sentence = true;
        parser->length = 1U;
        parser->sentence[0] = '$';
        return GPS_NMEA_EVENT_NONE;
    }

    if (!parser->in_sentence) {
        /* Ignore garbage outside a sentence until the next '$'. */
        return GPS_NMEA_EVENT_NONE;
    }

    if (parser->length >= (uint16_t)GPS_NMEA_MAX_SENTENCE_LEN) {
        parser->stats.overlong_drop++;
        parser->discard_until_newline = true;
        parser->in_sentence = false;
        parser->length = 0U;
        return GPS_NMEA_EVENT_NONE;
    }

    parser->sentence[parser->length++] = (char)byte;
    return GPS_NMEA_EVENT_NONE;
}

void gps_nmea_feed_bytes(GpsNmeaParser *parser, const uint8_t *data,
                         size_t length, GpsNmeaEventCallback callback,
                         void *user)
{
    size_t i;

    if (parser == NULL || data == NULL || length == 0U) {
        return;
    }

    for (i = 0U; i < length; i++) {
        GpsRmcSentence sentence;
        GpsNmeaEvent event = gps_nmea_feed_byte(parser, data[i], &sentence);

        if (event != GPS_NMEA_EVENT_NONE && callback != NULL) {
            callback(user, event,
                     event == GPS_NMEA_EVENT_RMC ? &sentence : NULL);
        }
    }
}

const GpsNmeaStats *gps_nmea_get_stats(const GpsNmeaParser *parser)
{
    if (parser == NULL) {
        return NULL;
    }
    return &parser->stats;
}

const char *gps_nmea_event_name(GpsNmeaEvent event)
{
    switch (event) {
    case GPS_NMEA_EVENT_NONE:
        return "none";
    case GPS_NMEA_EVENT_RMC:
        return "rmc";
    case GPS_NMEA_EVENT_CHECKSUM_ERROR:
        return "checksum_error";
    case GPS_NMEA_EVENT_OVERLONG:
        return "overlong";
    case GPS_NMEA_EVENT_BAD_FORMAT:
        return "bad_format";
    case GPS_NMEA_EVENT_BAD_FIELD:
        return "bad_field";
    default:
        return "unknown";
    }
}
