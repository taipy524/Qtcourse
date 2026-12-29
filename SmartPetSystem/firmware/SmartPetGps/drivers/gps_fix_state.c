/*
 * Pure C GPS fix state machine for step A.
 * No SDK, RTOS or dynamic allocation dependency.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "gps_fix_state.h"

static void gps_fix_copy_text(char *dst, size_t capacity, const char *src)
{
    size_t length;

    if (dst == NULL || capacity == 0U) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }

    length = strlen(src);
    if (length >= capacity) {
        length = capacity - 1U;
    }
    if (length > 0U) {
        memcpy(dst, src, length);
    }
    dst[length] = '\0';
}

static void gps_fix_set_state(GpsFixTracker *tracker, GpsFixState state,
                              uint64_t now_ms)
{
    if (tracker->snapshot.state == state) {
        return;
    }
    tracker->snapshot.state = state;
    tracker->snapshot.last_state_change_uptime_ms = now_ms;
    tracker->snapshot.state_change_count++;
}

static void gps_fix_clear_current(GpsFixTracker *tracker)
{
    tracker->snapshot.valid = false;
    tracker->snapshot.latitude = 0.0;
    tracker->snapshot.longitude = 0.0;
}

static bool gps_fix_coordinates_are_valid(double latitude, double longitude)
{
    if (!(latitude >= -90.0 && latitude <= 90.0)) {
        return false;
    }
    if (!(longitude >= -180.0 && longitude <= 180.0)) {
        return false;
    }
    return true;
}

const char *gps_fix_state_name(GpsFixState state)
{
    switch (state) {
    case GPS_FIX_STATE_UNAVAILABLE:
        return "unavailable";
    case GPS_FIX_STATE_SEARCHING:
        return "searching";
    case GPS_FIX_STATE_NO_FIX:
        return "no_fix";
    case GPS_FIX_STATE_FIXED:
        return "fixed";
    default:
        return "unknown";
    }
}

void gps_fix_init(GpsFixTracker *tracker)
{
    if (tracker == NULL) {
        return;
    }

    memset(tracker, 0, sizeof(*tracker));
    tracker->snapshot.state = GPS_FIX_STATE_UNAVAILABLE;
}

void gps_fix_set_available(GpsFixTracker *tracker, bool available,
                           uint64_t now_ms)
{
    if (tracker == NULL) {
        return;
    }

    if (!available) {
        gps_fix_set_state(tracker, GPS_FIX_STATE_UNAVAILABLE, now_ms);
        gps_fix_clear_current(tracker);
        return;
    }

    if (tracker->snapshot.state == GPS_FIX_STATE_UNAVAILABLE) {
        gps_fix_set_state(tracker, GPS_FIX_STATE_SEARCHING, now_ms);
        gps_fix_clear_current(tracker);
    }
}

void gps_fix_handle_rmc(GpsFixTracker *tracker, const GpsRmcSentence *rmc,
                        uint64_t now_ms)
{
    if (tracker == NULL || rmc == NULL) {
        return;
    }
    if (tracker->snapshot.state == GPS_FIX_STATE_UNAVAILABLE) {
        /* RMC cannot make the GPS available; UART/init recovery is explicit. */
        return;
    }

    if (rmc->fix_valid) {
        if (!gps_fix_coordinates_are_valid(rmc->latitude, rmc->longitude)) {
            /* Defensive: malformed valid input must not overwrite history. */
            return;
        }

        gps_fix_set_state(tracker, GPS_FIX_STATE_FIXED, now_ms);
        tracker->snapshot.valid = true;
        tracker->snapshot.latitude = rmc->latitude;
        tracker->snapshot.longitude = rmc->longitude;

        tracker->snapshot.has_last_valid = true;
        tracker->snapshot.last_valid_latitude = rmc->latitude;
        tracker->snapshot.last_valid_longitude = rmc->longitude;
        tracker->snapshot.last_valid_uptime_ms = now_ms;
        gps_fix_copy_text(tracker->snapshot.last_valid_utc_time,
                          sizeof(tracker->snapshot.last_valid_utc_time),
                          rmc->utc_time);
        gps_fix_copy_text(tracker->snapshot.last_valid_utc_date,
                          sizeof(tracker->snapshot.last_valid_utc_date),
                          rmc->utc_date);
        tracker->snapshot.last_rmc_uptime_ms = now_ms;
        return;
    }

    /*
     * Legal RMC V (or a valid-looking V with coordinates): explicitly no fix.
     * Clear the current position, but preserve last valid coordinates/time for
     * history; never report the old coordinate as a current valid fix.
     */
    gps_fix_set_state(tracker, GPS_FIX_STATE_NO_FIX, now_ms);
    gps_fix_clear_current(tracker);
    tracker->snapshot.last_rmc_uptime_ms = now_ms;
}

void gps_fix_tick(GpsFixTracker *tracker, uint64_t now_ms)
{
    int64_t elapsed_ms;

    if (tracker == NULL) {
        return;
    }

    if (tracker->snapshot.state != GPS_FIX_STATE_FIXED) {
        /* SEARCHING cold start and NO_FIX stay unchanged without new RMC. */
        return;
    }

    elapsed_ms = (int64_t)(now_ms - tracker->snapshot.last_valid_uptime_ms);
    if (elapsed_ms >= (int64_t)GPS_FIX_TIMEOUT_MS) {
        gps_fix_set_state(tracker, GPS_FIX_STATE_NO_FIX, now_ms);
        gps_fix_clear_current(tracker);
        tracker->snapshot.timeout_count++;
        /* last_valid_* fields are intentionally preserved as history. */
    }
}

const GpsFixSnapshot *gps_fix_get_snapshot(const GpsFixTracker *tracker)
{
    if (tracker == NULL) {
        return NULL;
    }
    return &tracker->snapshot;
}
