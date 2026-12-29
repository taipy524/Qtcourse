#ifndef GPS_FIX_STATE_H
#define GPS_FIX_STATE_H

#include <stdbool.h>
#include <stdint.h>

#include "gps_nmea.h"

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
 * Pure C GPS fix state machine. Time is supplied by the caller as a monotonic
 * millisecond value (for example an RTOS tick converted to ms); this module
 * does not read SDK time or fabricate UTC epochs.
 *
 * State rules:
 *   UNAVAILABLE : UART/init failure; ignores RMC and timeout.
 *   SEARCHING   : UART ready, no fix yet; stays SEARCHING without data.
 *   FIXED       : latest legal RMC status A with valid-range coordinates,
 *                 including the geographically valid (0,0) position.
 *   NO_FIX      : legal RMC V, or FIXED timed out without a new valid RMC A.
 *
 * Rejected NMEA sentences (checksum/format/field/length errors) must never be
 * passed to gps_fix_handle_rmc(); their counters live in GpsNmeaParser. They
 * therefore cannot overwrite the last valid position or change the state.
 */

typedef enum {
    GPS_FIX_STATE_UNAVAILABLE = 0,
    GPS_FIX_STATE_SEARCHING,
    GPS_FIX_STATE_NO_FIX,
    GPS_FIX_STATE_FIXED
} GpsFixState;

typedef struct {
    GpsFixState state;
    bool valid;                       /* true only when state == FIXED. */
    double latitude;                  /* Current fix; 0.0 when !valid. */
    double longitude;                 /* Current fix; 0.0 when !valid. */
    bool has_last_valid;              /* Last valid fix retained for history. */
    double last_valid_latitude;
    double last_valid_longitude;
    uint64_t last_valid_uptime_ms;    /* Receive time of last accepted A RMC. */
    char last_valid_utc_time[16];     /* Raw RMC time of last accepted A. */
    char last_valid_utc_date[8];      /* Raw RMC date of last accepted A. */
    uint64_t last_rmc_uptime_ms;      /* Last legal RMC A or V receive time. */
    uint64_t last_state_change_uptime_ms;
    uint32_t state_change_count;
    uint32_t timeout_count;           /* FIXED -> NO_FIX timeout transitions. */
} GpsFixSnapshot;

typedef struct {
    GpsFixSnapshot snapshot;
} GpsFixTracker;

const char *gps_fix_state_name(GpsFixState state);

/* Reset to UNAVAILABLE with no current or historical valid coordinate. */
void gps_fix_init(GpsFixTracker *tracker);

/*
 * Notify UART readiness. available=false -> UNAVAILABLE (last valid position
 * is retained for history). available=true -> SEARCHING only from UNAVAILABLE.
 */
void gps_fix_set_available(GpsFixTracker *tracker, bool available,
                           uint64_t now_ms);

/*
 * Apply a parser-approved RMC sentence:
 *   status A with valid coordinates -> FIXED, update current and last valid.
 *   status V                         -> NO_FIX, clear current, keep history.
 * Invalid coordinates or UNAVAILABLE state are ignored without state change.
 */
void gps_fix_handle_rmc(GpsFixTracker *tracker, const GpsRmcSentence *rmc,
                        uint64_t now_ms);

/*
 * Advance timeout logic. Only FIXED can time out, at elapsed >=
 * GPS_FIX_TIMEOUT_MS; transition is FIXED -> NO_FIX and history is preserved.
 */
void gps_fix_tick(GpsFixTracker *tracker, uint64_t now_ms);

const GpsFixSnapshot *gps_fix_get_snapshot(const GpsFixTracker *tracker);

#ifdef __cplusplus
}
#endif

#endif /* GPS_FIX_STATE_H */
