#ifndef GPS_NMEA_H
#define GPS_NMEA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(__has_include)
# if __has_include("gps_config.h")
#  include "gps_config.h"
# else
#  include "gps_config.example.h"
# endif
#else
# include "gps_config.example.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Pure C NMEA 0183 line assembler and RMC parser (no SDK/RTOS dependency).
 * It accepts $GPRMC and $GNRMC, verifies the XOR checksum, status A/V,
 * coordinate syntax/hemisphere/range and never uses locale-dependent atof().
 */

typedef enum {
    GPS_NMEA_EVENT_NONE = 0,           /* Byte consumed; no completed sentence. */
    GPS_NMEA_EVENT_RMC,                /* Legal, checksum-valid RMC A or V. */
    GPS_NMEA_EVENT_CHECKSUM_ERROR,     /* Checksum syntax present, value wrong. */
    GPS_NMEA_EVENT_OVERLONG,           /* Completed line exceeded max length. */
    GPS_NMEA_EVENT_BAD_FORMAT,         /* Truncated/malformed sentence wrapper. */
    GPS_NMEA_EVENT_BAD_FIELD           /* Legal checksum, invalid/missing RMC field. */
} GpsNmeaEvent;

typedef struct {
    bool fix_valid;                    /* true: RMC status A, false: status V. */
    double latitude;                   /* Decimal degrees, only valid for A. */
    double longitude;                  /* Decimal degrees, only valid for A. */
    char utc_time[16];                 /* Raw RMC field 1, empty if absent. */
    char utc_date[8];                  /* Raw RMC field 9, empty if absent. */
} GpsRmcSentence;

typedef struct {
    uint32_t bytes_received;           /* Every byte passed to feed_byte(). */
    uint32_t sentences_completed;      /* Non-overlong lines terminated by LF. */
    uint32_t rmc_valid;                /* Legal RMC A sentences. */
    uint32_t rmc_no_fix;               /* Legal RMC V sentences. */
    uint32_t checksum_fail;            /* Checksum value mismatch. */
    uint32_t overlong_drop;            /* Lines exceeding max sentence length. */
    uint32_t bad_format;               /* Missing/truncated *HH or malformed. */
    uint32_t bad_field;                /* Missing/invalid fields or coordinates. */
    uint32_t ignored_sentences;        /* Checksum-valid non-GP/GN RMC. */
    uint32_t resync_drop;              /* New '$' before previous line ended. */
} GpsNmeaStats;

typedef struct {
    char sentence[GPS_NMEA_MAX_SENTENCE_LEN + 1U];
    uint16_t length;
    bool in_sentence;
    bool discard_until_newline;
    GpsNmeaStats stats;
} GpsNmeaParser;

typedef void (*GpsNmeaEventCallback)(void *user, GpsNmeaEvent event,
                                     const GpsRmcSentence *sentence);

void gps_nmea_init(GpsNmeaParser *parser);

/*
 * Feed one byte of the UART stream. Returns RMC only for a complete, checksum
 * valid GP/GN RMC sentence with valid A/V semantics. Malformed sentences
 * return a reject event and never synthesize an RMC V sentence.
 */
GpsNmeaEvent gps_nmea_feed_byte(GpsNmeaParser *parser, uint8_t byte,
                                GpsRmcSentence *out_sentence);

/*
 * Feed a bounded chunk (for example bytes drained from gps_uart_read()).
 * Calls callback for each non-NONE event; rmc is non-NULL only for RMC.
 */
void gps_nmea_feed_bytes(GpsNmeaParser *parser, const uint8_t *data,
                         size_t length, GpsNmeaEventCallback callback,
                         void *user);

const GpsNmeaStats *gps_nmea_get_stats(const GpsNmeaParser *parser);
const char *gps_nmea_event_name(GpsNmeaEvent event);

#ifdef __cplusplus
}
#endif

#endif /* GPS_NMEA_H */
