#ifndef GPS_PROTOCOL_H
#define GPS_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * GPS device -> Qt outbound JSON-newline messages following the stage-1
 * smartpet/1.0 protocol draft. This module is independent from the
 * environment firmware and the Qt/common protocol code.
 */

#define GPS_PROTOCOL_VERSION "smartpet/1.0"
#define GPS_PROTOCOL_SOURCE  "hardware"

typedef struct {
    const char *deviceId;
    const char *deviceName;
    const char *model;
    const char *firmwareVersion;
    int heartbeatIntervalMs;
} GpsProtocolHelloInfo;

/*
 * Format real Unix UTC milliseconds as ISO-8601 UTC (e.g.
 * 2026-12-27T08:00:12.345Z). This is NOT an uptime counter; callers must pass
 * a UTC value from a reliable time source. outCap must be >= 25.
 */
void gps_protocol_format_utc_timestamp(uint64_t unixUtcMs, char *out, size_t outCap);

/*
 * Parse RMC UTC date ddmmyy and time hhmmss[.sss] into Unix UTC milliseconds.
 * Returns false when fields are empty, malformed or out of calendar range;
 * callers must not substitute a fabricated date on failure.
 */
bool gps_protocol_parse_rmc_utc(const char *utcDate, const char *utcTime,
                                uint64_t *unixUtcMs);

/*
 * Builders return frame length including trailing '\n', or -1 on error.
 * timestamp == NULL produces the explicit pre-UTC envelope
 * timestamp:null + time_synced:false (GPS tracker only); a real ISO-8601 UTC
 * timestamp produces timestamp + time_synced:true. Callers must never pass a
 * fabricated date when reliable UTC is unavailable.
 */
int gps_protocol_build_hello(const GpsProtocolHelloInfo *info, uint32_t seq,
                             const char *timestamp, char *out, size_t outCap);

int gps_protocol_build_heartbeat(const char *deviceId, uint32_t seq,
                                 const char *timestamp, uint64_t uptimeMs,
                                 char *out, size_t outCap);

/*
 * valid=true requires status="fixed", finite in-range coordinates and a
 * reliable UTC timestamp (timestamp != NULL).
 * valid=false requires status in {"searching","no_fix","unavailable"} and
 * omits latitude/longitude entirely from the payload; it is also allowed with
 * timestamp == NULL before the first reliable RMC A UTC is available.
 */
int gps_protocol_build_gps(const char *deviceId, uint32_t seq,
                           const char *timestamp, bool valid,
                           const char *status, double latitude,
                           double longitude, char *out, size_t outCap);

#ifdef __cplusplus
}
#endif

#endif /* GPS_PROTOCOL_H */
