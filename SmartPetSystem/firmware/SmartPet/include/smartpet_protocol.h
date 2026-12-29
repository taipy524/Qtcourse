#ifndef SMARTPET_PROTOCOL_H
#define SMARTPET_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#include "business_logic.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SP_PROTOCOL_VERSION          "smartpet/1.0"
#define SP_PROTOCOL_MAX_FRAME_BYTES  4096
#define SP_PROTOCOL_MAX_ID_CHARS     128
#define SP_PROTOCOL_ACK_CACHE_SLOTS  8
#define SP_PROTOCOL_ACK_CACHE_FRAME  1536

/* ---------------- newline framing (Qt/device protocol) ---------------- */

typedef struct {
    char line[SP_PROTOCOL_MAX_FRAME_BYTES + 1];
    size_t len;
    int discarding;
    int ready;
} SpProtocolFramer;

void sp_protocol_framer_reset(SpProtocolFramer *framer);

/*
 * Consume one byte.
 * Return 1 when framer->line holds a trimmed, NUL-terminated frame;
 * return -1 when the current line exceeded the firmware frame limit and is
 * being discarded until newline; return 0 otherwise.
 */
int sp_protocol_framer_put(SpProtocolFramer *framer, char ch);

/* ---------------- shared JSON message model ---------------- */

typedef struct {
    SpBusinessMode mode;
    int lightOn;
    int motorOn;
    SpBusinessThresholds thresholds;
} SpProtocolStateSnapshot;

typedef struct {
    const char *deviceName;
    const char *model;
    const char *firmwareVersion;
    int heartbeatIntervalMs;
} SpProtocolHelloInfo;

typedef struct {
    const char *event;
    int hasActive;
    int active;
    int hasMode;
    SpBusinessMode mode;
    int hasOutputs;
    int lightOn;
    int motorOn;
    const char *message;
    const char *sensor;
} SpProtocolEventInfo;

typedef enum {
    SP_PROTOCOL_CMD_UNKNOWN = 0,
    SP_PROTOCOL_CMD_SET_MODE,
    SP_PROTOCOL_CMD_SET_LIGHT,
    SP_PROTOCOL_CMD_SET_MOTOR,
    SP_PROTOCOL_CMD_SET_THRESHOLDS,
    SP_PROTOCOL_CMD_FEED,
    SP_PROTOCOL_CMD_REFILL,
} SpProtocolCommandType;

typedef struct {
    SpProtocolCommandType type;
    char command[SP_PROTOCOL_MAX_ID_CHARS + 1];
    char requestId[SP_PROTOCOL_MAX_ID_CHARS + 1];
    int paramsValid;
    SpBusinessMode mode;
    int on;
    SpBusinessThresholds thresholds;
    double amountG;
    char paramError[96];
} SpProtocolCommand;

typedef enum {
    SP_PROTOCOL_PARSE_OK = 0,
    SP_PROTOCOL_PARSE_DEVICE_MISMATCH,
    SP_PROTOCOL_PARSE_INVALID_JSON,
    SP_PROTOCOL_PARSE_NOT_OBJECT,
    SP_PROTOCOL_PARSE_UNSUPPORTED_PROTOCOL,
    SP_PROTOCOL_PARSE_MISSING_FIELD,
    SP_PROTOCOL_PARSE_INVALID_FIELD,
    SP_PROTOCOL_PARSE_UNSUPPORTED_MESSAGE,
    SP_PROTOCOL_PARSE_INVALID_PAYLOAD,
} SpProtocolParseResult;

/* ---------------- outbound message builders ---------------- */

/* UTC ISO-8601 from uptime (no RTC/NTP): epoch 1970-01-01 + uptime, e.g.
 * 1970-01-01T00:00:01.250Z. outCap must be >= 25. */
void sp_protocol_format_timestamp(uint64_t uptimeMs, char *out, size_t outCap);

/* Strict ISO-8601 timestamp with Z or +/-HH:MM timezone. */
int sp_protocol_validate_timestamp(const char *text);

/* Builders return frame length including trailing '\n', or -1 on error. */
int sp_protocol_build_hello(const char *deviceId, uint32_t seq, const char *timestamp,
                            const SpProtocolHelloInfo *info, const SpProtocolStateSnapshot *state,
                            char *out, size_t outCap);
int sp_protocol_build_heartbeat(const char *deviceId, uint32_t seq, const char *timestamp,
                                uint64_t uptimeMs, char *out, size_t outCap);
int sp_protocol_build_telemetry(const char *deviceId, uint32_t seq, const char *timestamp,
                                double temperatureC, double humidityPct, double lightLux,
                                char *out, size_t outCap);
int sp_protocol_build_ack(const char *deviceId, uint32_t seq, const char *timestamp,
                          const char *requestId, const char *command, int success,
                          const char *status, const char *errorCode, const char *errorMessage,
                          const SpProtocolStateSnapshot *state, char *out, size_t outCap);
int sp_protocol_build_status(const char *deviceId, uint32_t seq, const char *timestamp,
                             const char *reasonCode, const char *const *changed, size_t changedCount,
                             const SpProtocolStateSnapshot *state, char *out, size_t outCap);
int sp_protocol_build_event(const char *deviceId, uint32_t seq, const char *timestamp,
                            const SpProtocolEventInfo *event, char *out, size_t outCap);

/* ---------------- Qt->device command validation ---------------- */

/* Parse/validate a Qt command frame envelope and payload. Invalid params for a
 * known command return OK with paramsValid=0 so the caller can ACK rejected. */
SpProtocolParseResult sp_protocol_parse_command(const char *frame, size_t frameLen,
                                                const char *expectedDeviceId,
                                                SpProtocolCommand *out);
const char *sp_protocol_parse_result_name(SpProtocolParseResult result);

/* ---------------- duplicate request_id ACK cache ---------------- */

typedef struct {
    char requestId[SP_PROTOCOL_MAX_ID_CHARS + 1];
    char frame[SP_PROTOCOL_ACK_CACHE_FRAME];
    size_t frameLen;
    int used;
} SpProtocolAckCacheEntry;

typedef struct {
    SpProtocolAckCacheEntry entries[SP_PROTOCOL_ACK_CACHE_SLOTS];
    int nextSlot;
} SpProtocolAckCache;

void sp_protocol_ack_cache_init(SpProtocolAckCache *cache);
/* Return cached frame (length includes '\n') or NULL when not found. */
const char *sp_protocol_ack_cache_get(const SpProtocolAckCache *cache, const char *requestId,
                                      size_t *frameLen);
/* Store/replace an ACK frame. Returns 0 on success, -1 if request/frame invalid. */
int sp_protocol_ack_cache_put(SpProtocolAckCache *cache, const char *requestId,
                              const char *frame, size_t frameLen);

/* Re-emit a cached ACK with a fresh monotonic seq/timestamp while preserving
 * its payload/result/state. Returns frame length including '\n', or -1. */
int sp_protocol_refresh_cached_ack(const char *cachedFrame, size_t cachedLen,
                                   const char *deviceId, uint32_t seq, const char *timestamp,
                                   char *out, size_t outCap);

#ifdef __cplusplus
}
#endif

#endif /* SMARTPET_PROTOCOL_H */
