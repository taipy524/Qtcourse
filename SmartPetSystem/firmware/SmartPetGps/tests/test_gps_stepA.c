/*
 * Host unit tests for GPS step A:
 *   - gps_uart bounded ring / SDK callback wrapper (fake SDK)
 *   - gps_nmea line assembler, checksum, RMC A/V and coordinate parsing
 *   - gps_fix_state transitions/timeout/history preservation
 * No real GPS, UART, COM port or hardware is used.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fake_uart.h"
#include "gps_fix_state.h"
#include "gps_nmea.h"
#include "gps_uart.h"

#define TEST_SENTENCE_CAP 256U
#define TEST_PAYLOAD_CAP 200U
#define TEST_CONCAT_CAP 512U
#define TEST_CAPTURE_EVENTS 16U

static int g_checks;
static int g_failures;

#define CHECK(cond) do { \
    g_checks++; \
    if (!(cond)) { \
        g_failures++; \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

static bool nearly_equal(double a, double b, double epsilon)
{
    double diff = a - b;
    return (diff <= epsilon && diff >= -epsilon);
}

static uint8_t checksum_payload(const char *payload)
{
    uint8_t checksum = 0U;
    const char *p;

    for (p = payload; *p != '\0'; p++) {
        checksum ^= (uint8_t)*p;
    }
    return checksum;
}

static void make_sentence_from_payload(char *out, size_t out_capacity,
                                       const char *payload)
{
    (void)snprintf(out, out_capacity, "$%s*%02X\r\n", payload,
                   (unsigned int)checksum_payload(payload));
}

static void make_rmc_payload(char *payload, size_t payload_capacity,
                             const char *talker, const char *utc_time,
                             char status, const char *lat, const char *ns,
                             const char *lon, const char *ew,
                             const char *date)
{
    (void)snprintf(payload, payload_capacity, "%s,%s,%c,%s,%s,%s,%s,000.0,,%s,,",
                   talker, utc_time, status, lat, ns, lon, ew, date);
}

static void make_rmc_sentence(char *out, size_t out_capacity,
                              const char *talker, const char *utc_time,
                              char status, const char *lat, const char *ns,
                              const char *lon, const char *ew,
                              const char *date)
{
    char payload[TEST_PAYLOAD_CAP];

    make_rmc_payload(payload, sizeof(payload), talker, utc_time, status,
                     lat, ns, lon, ew, date);
    make_sentence_from_payload(out, out_capacity, payload);
}

static void corrupt_checksum(char *sentence)
{
    char *star = strchr(sentence, '*');

    if (star != NULL && star[1] != '\0') {
        star[1] = (star[1] == '0') ? '1' : '0';
    }
}

typedef struct {
    GpsNmeaEvent events[TEST_CAPTURE_EVENTS];
    size_t count;
    GpsRmcSentence last_rmc;
    size_t rmc_count;
} EventCapture;

static void capture_event(void *user, GpsNmeaEvent event,
                          const GpsRmcSentence *sentence)
{
    EventCapture *capture = (EventCapture *)user;

    if (capture->count < TEST_CAPTURE_EVENTS) {
        capture->events[capture->count] = event;
    }
    capture->count++;
    if (event == GPS_NMEA_EVENT_RMC && sentence != NULL) {
        capture->last_rmc = *sentence;
        capture->rmc_count++;
    }
}

static void feed_parser_text(GpsNmeaParser *parser, const char *text,
                             EventCapture *capture)
{
    memset(capture, 0, sizeof(*capture));
    gps_nmea_feed_bytes(parser, (const uint8_t *)text, strlen(text),
                        capture_event, capture);
}

typedef struct {
    GpsNmeaParser parser;
    GpsFixTracker fix;
    EventCapture capture;
    uint64_t now_ms;
} GpsPipeline;

static void pipeline_event_cb(void *user, GpsNmeaEvent event,
                              const GpsRmcSentence *sentence)
{
    GpsPipeline *pipeline = (GpsPipeline *)user;

    capture_event(&pipeline->capture, event, sentence);
    if (event == GPS_NMEA_EVENT_RMC && sentence != NULL) {
        gps_fix_handle_rmc(&pipeline->fix, sentence, pipeline->now_ms);
    }
}

static void pipeline_init(GpsPipeline *pipeline, uint64_t now_ms)
{
    memset(pipeline, 0, sizeof(*pipeline));
    gps_nmea_init(&pipeline->parser);
    gps_fix_init(&pipeline->fix);
    gps_fix_set_available(&pipeline->fix, true, now_ms);
    pipeline->now_ms = now_ms;
}

static void pipeline_feed_bytes(GpsPipeline *pipeline, const uint8_t *data,
                                size_t length, uint64_t now_ms)
{
    memset(&pipeline->capture, 0, sizeof(pipeline->capture));
    pipeline->now_ms = now_ms;
    gps_nmea_feed_bytes(&pipeline->parser, data, length, pipeline_event_cb,
                        pipeline);
    gps_fix_tick(&pipeline->fix, now_ms);
}

static void pipeline_feed_text(GpsPipeline *pipeline, const char *text,
                               uint64_t now_ms)
{
    pipeline_feed_bytes(pipeline, (const uint8_t *)text, strlen(text), now_ms);
}

static void drain_uart_to_pipeline(GpsPipeline *pipeline, uint64_t now_ms)
{
    uint8_t chunk[5];
    size_t count;

    while ((count = gps_uart_read(chunk, sizeof(chunk))) > 0U) {
        pipeline_feed_bytes(pipeline, chunk, count, now_ms);
    }
}

static void test_normal_rmc_a(void)
{
    const char *known =
        "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A\r\n";
    GpsPipeline pipeline;
    const GpsFixSnapshot *snapshot;
    const GpsNmeaStats *stats;
    char sentence[TEST_SENTENCE_CAP];

    pipeline_init(&pipeline, 1000U);
    pipeline_feed_text(&pipeline, known, 1000U);

    snapshot = gps_fix_get_snapshot(&pipeline.fix);
    stats = gps_nmea_get_stats(&pipeline.parser);
    CHECK(pipeline.capture.count == 1U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_RMC);
    CHECK(snapshot != NULL);
    CHECK(snapshot->state == GPS_FIX_STATE_FIXED);
    CHECK(snapshot->valid);
    CHECK(nearly_equal(snapshot->latitude, 48.1173, 1e-6));
    CHECK(nearly_equal(snapshot->longitude, 11.5166666667, 1e-6));
    CHECK(snapshot->has_last_valid);
    CHECK(snapshot->last_valid_uptime_ms == 1000U);
    CHECK(strcmp(snapshot->last_valid_utc_time, "123519") == 0);
    CHECK(strcmp(snapshot->last_valid_utc_date, "230394") == 0);
    CHECK(stats != NULL);
    CHECK(stats->rmc_valid == 1U);
    CHECK(stats->checksum_fail == 0U);
    CHECK(stats->bad_format == 0U);
    CHECK(stats->bad_field == 0U);

    /* $GNRMC is the other supported talker ID. */
    make_rmc_sentence(sentence, sizeof(sentence), "GNRMC", "081530", 'A',
                      "3113.1234", "N", "11403.1234", "E", "271226");
    pipeline_init(&pipeline, 2000U);
    pipeline_feed_text(&pipeline, sentence, 2000U);
    snapshot = gps_fix_get_snapshot(&pipeline.fix);
    CHECK(pipeline.capture.count == 1U);
    CHECK(snapshot->state == GPS_FIX_STATE_FIXED);
    CHECK(nearly_equal(snapshot->latitude, 31.2187233333, 1e-6));
    CHECK(nearly_equal(snapshot->longitude, 114.0520566667, 1e-6));
    CHECK(strcmp(snapshot->last_valid_utc_time, "081530") == 0);
    CHECK(strcmp(snapshot->last_valid_utc_date, "271226") == 0);

    /* (0,0) is a real coordinate and is legal when RMC status is A. */
    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "090000", 'A',
                      "0000.0000", "N", "00000.0000", "E", "271226");
    pipeline_init(&pipeline, 3000U);
    pipeline_feed_text(&pipeline, sentence, 3000U);
    snapshot = gps_fix_get_snapshot(&pipeline.fix);
    stats = gps_nmea_get_stats(&pipeline.parser);
    CHECK(pipeline.capture.count == 1U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_RMC);
    CHECK(snapshot->state == GPS_FIX_STATE_FIXED);
    CHECK(snapshot->valid);
    CHECK(snapshot->latitude == 0.0);
    CHECK(snapshot->longitude == 0.0);
    CHECK(snapshot->has_last_valid);
    CHECK(snapshot->last_valid_latitude == 0.0);
    CHECK(snapshot->last_valid_longitude == 0.0);
    CHECK(snapshot->last_valid_uptime_ms == 3000U);
    CHECK(stats->rmc_valid == 1U);
    CHECK(stats->bad_field == 0U);
}

static void test_south_west_conversion(void)
{
    GpsPipeline pipeline;
    const GpsFixSnapshot *snapshot;
    char sentence[TEST_SENTENCE_CAP];

    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'A',
                      "3352.1234", "S", "07039.1234", "W", "230394");
    pipeline_init(&pipeline, 100U);
    pipeline_feed_text(&pipeline, sentence, 100U);
    snapshot = gps_fix_get_snapshot(&pipeline.fix);
    CHECK(snapshot->state == GPS_FIX_STATE_FIXED);
    CHECK(snapshot->valid);
    CHECK(nearly_equal(snapshot->latitude, -33.8687233333, 1e-6));
    CHECK(nearly_equal(snapshot->longitude, -70.6520566667, 1e-6));
    CHECK(nearly_equal(snapshot->last_valid_latitude, -33.8687233333, 1e-6));
    CHECK(nearly_equal(snapshot->last_valid_longitude, -70.6520566667, 1e-6));
}

static void test_legal_rmc_v_no_fix(void)
{
    GpsPipeline pipeline;
    const GpsFixSnapshot *snapshot;
    const GpsNmeaStats *stats;
    char sentence[TEST_SENTENCE_CAP];

    pipeline_init(&pipeline, 100U);
    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'V',
                      "", "", "", "", "230394");
    pipeline_feed_text(&pipeline, sentence, 100U);

    snapshot = gps_fix_get_snapshot(&pipeline.fix);
    stats = gps_nmea_get_stats(&pipeline.parser);
    CHECK(pipeline.capture.count == 1U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_RMC);
    CHECK(snapshot->state == GPS_FIX_STATE_NO_FIX);
    CHECK(!snapshot->valid);
    CHECK(!snapshot->has_last_valid);
    CHECK(snapshot->latitude == 0.0);
    CHECK(snapshot->longitude == 0.0);
    CHECK(stats->rmc_no_fix == 1U);

    /* Once fixed, a legal V with coordinates preserves history but is invalid. */
    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123520", 'A',
                      "3113.1234", "N", "11403.1234", "E", "230394");
    pipeline_feed_text(&pipeline, sentence, 200U);
    CHECK(snapshot->state == GPS_FIX_STATE_FIXED);
    CHECK(snapshot->valid);
    CHECK(nearly_equal(snapshot->last_valid_latitude, 31.2187233333, 1e-6));

    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123521", 'V',
                      "3113.1234", "N", "11403.1234", "E", "230394");
    pipeline_feed_text(&pipeline, sentence, 300U);
    CHECK(snapshot->state == GPS_FIX_STATE_NO_FIX);
    CHECK(!snapshot->valid);
    CHECK(snapshot->latitude == 0.0);
    CHECK(snapshot->longitude == 0.0);
    CHECK(snapshot->has_last_valid);
    CHECK(nearly_equal(snapshot->last_valid_latitude, 31.2187233333, 1e-6));
    CHECK(nearly_equal(snapshot->last_valid_longitude, 114.0520566667, 1e-6));
    CHECK(stats->rmc_valid == 1U);
    CHECK(stats->rmc_no_fix == 2U);
}

static void test_checksum_error_discarded(void)
{
    GpsNmeaParser parser;
    EventCapture capture;
    const GpsNmeaStats *stats;
    char sentence[TEST_SENTENCE_CAP];

    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'A',
                      "4807.038", "N", "01131.000", "E", "230394");
    corrupt_checksum(sentence);

    gps_nmea_init(&parser);
    feed_parser_text(&parser, sentence, &capture);
    stats = gps_nmea_get_stats(&parser);
    CHECK(capture.count == 1U);
    CHECK(capture.events[0] == GPS_NMEA_EVENT_CHECKSUM_ERROR);
    CHECK(stats->checksum_fail == 1U);
    CHECK(stats->rmc_valid == 0U);
    CHECK(stats->rmc_no_fix == 0U);
    CHECK(stats->bad_field == 0U);
    CHECK(stats->bad_format == 0U);
}

static void test_checksum_error_does_not_change_state(void)
{
    GpsPipeline pipeline;
    GpsFixSnapshot before;
    const GpsNmeaStats *stats;
    char sentence[TEST_SENTENCE_CAP];

    /* Searching must stay searching, not become no_fix, on corrupted V. */
    pipeline_init(&pipeline, 100U);
    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'V',
                      "", "", "", "", "230394");
    corrupt_checksum(sentence);
    pipeline_feed_text(&pipeline, sentence, 100U);
    stats = gps_nmea_get_stats(&pipeline.parser);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_CHECKSUM_ERROR);
    CHECK(gps_fix_get_snapshot(&pipeline.fix)->state == GPS_FIX_STATE_SEARCHING);
    CHECK(!gps_fix_get_snapshot(&pipeline.fix)->valid);
    CHECK(stats->checksum_fail == 1U);
    CHECK(stats->rmc_no_fix == 0U);

    /* Fixed must stay fixed with the same position on corrupted V. */
    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'A',
                      "4807.038", "N", "01131.000", "E", "230394");
    pipeline_feed_text(&pipeline, sentence, 200U);
    before = *gps_fix_get_snapshot(&pipeline.fix);
    CHECK(before.state == GPS_FIX_STATE_FIXED);

    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123520", 'V',
                      "", "", "", "", "230394");
    corrupt_checksum(sentence);
    pipeline_feed_text(&pipeline, sentence, 300U);
    CHECK(gps_fix_get_snapshot(&pipeline.fix)->state == GPS_FIX_STATE_FIXED);
    CHECK(gps_fix_get_snapshot(&pipeline.fix)->valid);
    CHECK(gps_fix_get_snapshot(&pipeline.fix)->latitude == before.latitude);
    CHECK(gps_fix_get_snapshot(&pipeline.fix)->longitude == before.longitude);
    CHECK(gps_fix_get_snapshot(&pipeline.fix)->last_valid_uptime_ms ==
          before.last_valid_uptime_ms);
    CHECK(stats->checksum_fail == 2U);
    CHECK(stats->rmc_no_fix == 0U);
}

static void test_truncated_and_resync(void)
{
    GpsNmeaParser parser;
    EventCapture capture;
    const GpsNmeaStats *stats;
    char sentence[TEST_SENTENCE_CAP];

    gps_nmea_init(&parser);
    feed_parser_text(&parser, "$GPRMC,123519,A,4807.038,N\r\n", &capture);
    stats = gps_nmea_get_stats(&parser);
    CHECK(capture.count == 1U);
    CHECK(capture.events[0] == GPS_NMEA_EVENT_BAD_FORMAT);
    CHECK(stats->bad_format == 1U);
    CHECK(stats->checksum_fail == 0U);

    /* A new '$' before LF drops the unfinished prefix and resynchronizes. */
    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'A',
                      "4807.038", "N", "01131.000", "E", "230394");
    feed_parser_text(&parser, "$GPRMC,123519,A,4807", &capture);
    feed_parser_text(&parser, sentence, &capture);
    CHECK(capture.count == 1U);
    CHECK(capture.events[0] == GPS_NMEA_EVENT_RMC);
    CHECK(stats->resync_drop == 1U);
    CHECK(stats->rmc_valid == 1U);
}

static void test_overlong_sentence(void)
{
    GpsNmeaParser parser;
    EventCapture capture;
    const GpsNmeaStats *stats;
    char long_line[200];
    char sentence[TEST_SENTENCE_CAP];
    size_t i;

    long_line[0] = '$';
    for (i = 1U; i < 180U; i++) {
        long_line[i] = 'A';
    }
    long_line[180] = '\n';
    long_line[181] = '\0';

    gps_nmea_init(&parser);
    feed_parser_text(&parser, long_line, &capture);
    stats = gps_nmea_get_stats(&parser);
    CHECK(capture.count == 1U);
    CHECK(capture.events[0] == GPS_NMEA_EVENT_OVERLONG);
    CHECK(stats->overlong_drop == 1U);
    CHECK(stats->rmc_valid == 0U);
    CHECK(stats->bad_field == 0U);

    /* Recovery: next valid line after the overlong line parses normally. */
    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'A',
                      "4807.038", "N", "01131.000", "E", "230394");
    feed_parser_text(&parser, sentence, &capture);
    CHECK(capture.count == 1U);
    CHECK(capture.events[0] == GPS_NMEA_EVENT_RMC);
    CHECK(stats->rmc_valid == 1U);
    CHECK(stats->overlong_drop == 1U);
}

static void test_missing_required_fields(void)
{
    GpsNmeaParser parser;
    EventCapture capture;
    const GpsNmeaStats *stats;
    char sentence[TEST_SENTENCE_CAP];
    char payload[TEST_PAYLOAD_CAP];

    gps_nmea_init(&parser);

    /* Checksum valid, but fewer than fields 0..7 (missing lon/E/W/speed). */
    strcpy(payload, "GPRMC,123519,A,4807.038,N,11403.1234");
    make_sentence_from_payload(sentence, sizeof(sentence), payload);
    feed_parser_text(&parser, sentence, &capture);
    stats = gps_nmea_get_stats(&parser);
    CHECK(capture.count == 1U);
    CHECK(capture.events[0] == GPS_NMEA_EVENT_BAD_FIELD);
    CHECK(stats->bad_field == 1U);
    CHECK(stats->rmc_valid == 0U);

    /* Empty status field is not A or V. */
    strcpy(payload, "GPRMC,123519,,4807.038,N,01131.000,E,000.0,,230394,,");
    make_sentence_from_payload(sentence, sizeof(sentence), payload);
    feed_parser_text(&parser, sentence, &capture);
    CHECK(capture.count == 1U);
    CHECK(capture.events[0] == GPS_NMEA_EVENT_BAD_FIELD);
    CHECK(stats->bad_field == 2U);
}

static void test_bad_coordinate_format(void)
{
    GpsPipeline pipeline;
    const GpsNmeaStats *stats;
    const GpsFixSnapshot *snapshot;
    char sentence[TEST_SENTENCE_CAP];

    pipeline_init(&pipeline, 100U);
    stats = gps_nmea_get_stats(&pipeline.parser);
    snapshot = gps_fix_get_snapshot(&pipeline.fix);

    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'A',
                      "4807.03X", "N", "01131.000", "E", "230394");
    pipeline_feed_text(&pipeline, sentence, 100U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_BAD_FIELD);
    CHECK(snapshot->state == GPS_FIX_STATE_SEARCHING);
    CHECK(!snapshot->valid);

    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'A',
                      "48.038", "N", "01131.000", "E", "230394");
    pipeline_feed_text(&pipeline, sentence, 100U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_BAD_FIELD);

    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'A',
                      "4807.038", "X", "01131.000", "E", "230394");
    pipeline_feed_text(&pipeline, sentence, 100U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_BAD_FIELD);

    CHECK(stats->bad_field == 3U);
    CHECK(stats->checksum_fail == 0U);
    CHECK(snapshot->state == GPS_FIX_STATE_SEARCHING);
    CHECK(!snapshot->valid);
}

static void test_coordinate_out_of_range(void)
{
    GpsPipeline pipeline;
    const GpsNmeaStats *stats;
    const GpsFixSnapshot *snapshot;
    char sentence[TEST_SENTENCE_CAP];

    pipeline_init(&pipeline, 100U);
    stats = gps_nmea_get_stats(&pipeline.parser);
    snapshot = gps_fix_get_snapshot(&pipeline.fix);

    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'A',
                      "9001.0000", "N", "01131.000", "E", "230394");
    pipeline_feed_text(&pipeline, sentence, 100U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_BAD_FIELD);

    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'A',
                      "4807.038", "N", "18100.0000", "E", "230394");
    pipeline_feed_text(&pipeline, sentence, 100U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_BAD_FIELD);

    CHECK(stats->bad_field == 2U);
    CHECK(stats->checksum_fail == 0U);
    CHECK(snapshot->state == GPS_FIX_STATE_SEARCHING);
    CHECK(!snapshot->valid);
    CHECK(!snapshot->has_last_valid);
}

static void test_continuous_multiple_frames(void)
{
    GpsPipeline pipeline;
    const GpsNmeaStats *stats;
    const GpsFixSnapshot *snapshot;
    char first[TEST_SENTENCE_CAP];
    char second[TEST_SENTENCE_CAP];
    char combined[TEST_CONCAT_CAP];

    make_rmc_sentence(first, sizeof(first), "GPRMC", "123519", 'A',
                      "3113.1234", "N", "11403.1234", "E", "230394");
    make_rmc_sentence(second, sizeof(second), "GPRMC", "123520", 'A',
                      "3114.0000", "N", "11404.0000", "E", "230394");
    (void)snprintf(combined, sizeof(combined), "%s%s", first, second);

    pipeline_init(&pipeline, 100U);
    pipeline_feed_text(&pipeline, combined, 100U);
    stats = gps_nmea_get_stats(&pipeline.parser);
    snapshot = gps_fix_get_snapshot(&pipeline.fix);
    CHECK(pipeline.capture.count == 2U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_RMC);
    CHECK(pipeline.capture.events[1] == GPS_NMEA_EVENT_RMC);
    CHECK(stats->rmc_valid == 2U);
    CHECK(stats->rmc_no_fix == 0U);
    CHECK(stats->checksum_fail == 0U);
    CHECK(snapshot->state == GPS_FIX_STATE_FIXED);
    CHECK(nearly_equal(snapshot->latitude, 31.2333333333, 1e-6));
    CHECK(nearly_equal(snapshot->longitude, 114.0666666667, 1e-6));
}

static void test_split_across_uart_callbacks(void)
{
    GpsUartStats uart_stats;
    GpsPipeline pipeline;
    const GpsFixSnapshot *snapshot;
    const GpsNmeaStats *stats;
    char sentence[TEST_SENTENCE_CAP];
    size_t length;
    size_t first_chunk = 7U;
    size_t second_chunk = 13U;

    fake_uart_reset();
    CHECK(gps_uart_init() == GPS_UART_OK);
    CHECK(gps_uart_is_initialized());
    CHECK(fake_uart_get_callback() != NULL);

    make_rmc_sentence(sentence, sizeof(sentence), "GNRMC", "101112", 'A',
                      "3352.1234", "S", "07039.1234", "W", "230394");
    length = strlen(sentence);
    pipeline_init(&pipeline, 500U);

    CHECK(fake_uart_emit(sentence, (uint16_t)first_chunk, false) == 1);
    drain_uart_to_pipeline(&pipeline, 500U);
    CHECK(fake_uart_emit(sentence + first_chunk,
                         (uint16_t)second_chunk, false) == 1);
    drain_uart_to_pipeline(&pipeline, 510U);
    CHECK(fake_uart_emit(sentence + first_chunk + second_chunk,
                         (uint16_t)(length - first_chunk - second_chunk),
                         false) == 1);
    drain_uart_to_pipeline(&pipeline, 520U);

    snapshot = gps_fix_get_snapshot(&pipeline.fix);
    stats = gps_nmea_get_stats(&pipeline.parser);
    CHECK(gps_uart_available() == 0U);
    CHECK(pipeline.capture.count == 1U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_RMC);
    CHECK(stats->rmc_valid == 1U);
    CHECK(stats->checksum_fail == 0U);
    CHECK(snapshot->state == GPS_FIX_STATE_FIXED);
    CHECK(nearly_equal(snapshot->latitude, -33.8687233333, 1e-6));
    CHECK(nearly_equal(snapshot->longitude, -70.6520566667, 1e-6));

    gps_uart_get_stats(&uart_stats);
    CHECK(uart_stats.rx_callbacks == 3U);
    CHECK(uart_stats.enqueued_bytes == (uint32_t)length);
    CHECK(uart_stats.dropped_bytes == 0U);
    CHECK(uart_stats.buffered_bytes == 0U);
    CHECK(gps_uart_deinit() == GPS_UART_OK);
    CHECK(!fake_uart_is_inited());
    CHECK(fake_uart_get_callback() == NULL);
}

static void test_ring_buffer_full(void)
{
    GpsUartStats uart_stats;
    uint8_t first[600];
    uint8_t second[600];
    uint8_t drained[GPS_UART_RING_BUFFER_SIZE + 64U];
    GpsPipeline pipeline;
    const GpsFixSnapshot *snapshot;
    char sentence[TEST_SENTENCE_CAP];
    size_t i;
    size_t read_count;

    for (i = 0U; i < sizeof(first); i++) {
        first[i] = (uint8_t)(1U + (i % 250U));
        second[i] = (uint8_t)(251U - (i % 200U));
    }

    fake_uart_reset();
    CHECK(gps_uart_init() == GPS_UART_OK);
    CHECK(fake_uart_emit(first, (uint16_t)sizeof(first), false) == 1);
    CHECK(fake_uart_emit(second, (uint16_t)sizeof(second), false) == 1);

    gps_uart_get_stats(&uart_stats);
    CHECK(uart_stats.rx_callbacks == 2U);
    CHECK(uart_stats.rx_bytes == 1200U);
    CHECK(uart_stats.enqueued_bytes == GPS_UART_RING_BUFFER_SIZE);
    CHECK(uart_stats.dropped_bytes == 1200U - GPS_UART_RING_BUFFER_SIZE);
    CHECK(uart_stats.overflow_events == 1U);
    CHECK(uart_stats.buffered_bytes == GPS_UART_RING_BUFFER_SIZE);

    read_count = gps_uart_read(drained, sizeof(drained));
    CHECK(read_count == GPS_UART_RING_BUFFER_SIZE);
    for (i = 0U; i < sizeof(first); i++) {
        CHECK(drained[i] == first[i]);
    }
    for (i = 0U; i < GPS_UART_RING_BUFFER_SIZE - sizeof(first); i++) {
        CHECK(drained[sizeof(first) + i] == second[i]);
    }
    CHECK(gps_uart_read(drained, sizeof(drained)) == 0U);
    CHECK(gps_uart_available() == 0U);

    /* After draining, the ring accepts new data again. */
    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'A',
                      "4807.038", "N", "01131.000", "E", "230394");
    pipeline_init(&pipeline, 100U);
    CHECK(fake_uart_emit(sentence, (uint16_t)strlen(sentence), false) == 1);
    drain_uart_to_pipeline(&pipeline, 100U);
    snapshot = gps_fix_get_snapshot(&pipeline.fix);
    CHECK(snapshot->state == GPS_FIX_STATE_FIXED);
    CHECK(pipeline.capture.count == 1U);
    CHECK(gps_uart_deinit() == GPS_UART_OK);
}

static void test_uart_no_data_nonblocking(void)
{
    GpsFixTracker fix;
    uint8_t buffer[16];
    bool all_reads_zero = true;
    int i;

    fake_uart_reset();
    CHECK(gps_uart_init() == GPS_UART_OK);
    for (i = 0; i < 10000; i++) {
        if (gps_uart_read(buffer, sizeof(buffer)) != 0U) {
            all_reads_zero = false;
        }
    }
    CHECK(all_reads_zero);
    CHECK(gps_uart_available() == 0U);

    /* Without a legal fix, searching stays searching during cold start. */
    gps_fix_init(&fix);
    gps_fix_set_available(&fix, true, 0U);
    gps_fix_tick(&fix, 1000000U);
    CHECK(gps_fix_get_snapshot(&fix)->state == GPS_FIX_STATE_SEARCHING);
    CHECK(!gps_fix_get_snapshot(&fix)->valid);
    CHECK(gps_uart_deinit() == GPS_UART_OK);
}

static void test_fix_timeout(void)
{
    GpsFixTracker fix;
    const GpsFixSnapshot *snapshot;
    GpsRmcSentence rmc;
    uint64_t timeout = (uint64_t)GPS_FIX_TIMEOUT_MS;
    char sentence[TEST_SENTENCE_CAP];

    gps_fix_init(&fix);
    snapshot = gps_fix_get_snapshot(&fix);
    CHECK(snapshot->state == GPS_FIX_STATE_UNAVAILABLE);
    gps_fix_set_available(&fix, true, 1000U);
    CHECK(snapshot->state == GPS_FIX_STATE_SEARCHING);
    CHECK(!snapshot->valid);

    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'A',
                      "4807.038", "N", "01131.000", "E", "230394");
    memset(&rmc, 0, sizeof(rmc));
    {
        GpsNmeaParser parser;
        EventCapture capture;

        gps_nmea_init(&parser);
        feed_parser_text(&parser, sentence, &capture);
        CHECK(capture.rmc_count == 1U);
        rmc = capture.last_rmc;
    }
    gps_fix_handle_rmc(&fix, &rmc, 2000U);
    CHECK(snapshot->state == GPS_FIX_STATE_FIXED);
    CHECK(snapshot->valid);
    CHECK(snapshot->last_valid_uptime_ms == 2000U);

    gps_fix_tick(&fix, 2000U + timeout - 1U);
    CHECK(snapshot->state == GPS_FIX_STATE_FIXED);
    CHECK(snapshot->valid);

    gps_fix_tick(&fix, 2000U + timeout);
    CHECK(snapshot->state == GPS_FIX_STATE_NO_FIX);
    CHECK(!snapshot->valid);
    CHECK(snapshot->latitude == 0.0);
    CHECK(snapshot->longitude == 0.0);
    CHECK(snapshot->timeout_count == 1U);
    CHECK(snapshot->has_last_valid);
    CHECK(nearly_equal(snapshot->last_valid_latitude, 48.1173, 1e-6));
    CHECK(nearly_equal(snapshot->last_valid_longitude, 11.5166666667, 1e-6));
    CHECK(snapshot->last_valid_uptime_ms == 2000U);

    gps_fix_tick(&fix, 2000U + timeout + 1000U);
    CHECK(snapshot->state == GPS_FIX_STATE_NO_FIX);
    CHECK(snapshot->timeout_count == 1U);

    /* A new valid RMC recovers from timeout NO_FIX. */
    gps_fix_handle_rmc(&fix, &rmc, 9000U);
    CHECK(snapshot->state == GPS_FIX_STATE_FIXED);
    CHECK(snapshot->valid);
    CHECK(snapshot->last_valid_uptime_ms == 9000U);

    /* UART unavailability clears current fix, preserves history. */
    gps_fix_set_available(&fix, false, 9100U);
    CHECK(snapshot->state == GPS_FIX_STATE_UNAVAILABLE);
    CHECK(!snapshot->valid);
    CHECK(snapshot->has_last_valid);
    CHECK(snapshot->last_valid_uptime_ms == 9000U);

    /* RMC is ignored while UNAVAILABLE. */
    gps_fix_handle_rmc(&fix, &rmc, 9200U);
    CHECK(snapshot->state == GPS_FIX_STATE_UNAVAILABLE);
    CHECK(!snapshot->valid);
    CHECK(snapshot->last_valid_uptime_ms == 9000U);
}

static void test_invalid_packets_do_not_overwrite_last_valid(void)
{
    GpsPipeline pipeline;
    GpsFixSnapshot before;
    const GpsFixSnapshot *snapshot;
    const GpsNmeaStats *stats;
    char sentence[TEST_SENTENCE_CAP];
    char long_line[200];
    size_t i;

    pipeline_init(&pipeline, 100U);
    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'A',
                      "3113.1234", "N", "11403.1234", "E", "230394");
    pipeline_feed_text(&pipeline, sentence, 100U);
    snapshot = gps_fix_get_snapshot(&pipeline.fix);
    before = *snapshot;
    CHECK(before.state == GPS_FIX_STATE_FIXED);
    CHECK(before.valid);

    /* Bad checksum with V and different coordinates must not overwrite. */
    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123520", 'V',
                      "4807.038", "N", "01131.000", "E", "230394");
    corrupt_checksum(sentence);
    pipeline_feed_text(&pipeline, sentence, 200U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_CHECKSUM_ERROR);

    /* Overlong line must not overwrite. */
    long_line[0] = '$';
    for (i = 1U; i < 175U; i++) {
        long_line[i] = 'Z';
    }
    long_line[175] = '\n';
    long_line[176] = '\0';
    pipeline_feed_text(&pipeline, long_line, 300U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_OVERLONG);

    /* Truncated line must not overwrite. */
    pipeline_feed_text(&pipeline, "$GPRMC,123521,A,4807.038,N\r\n", 400U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_BAD_FORMAT);

    /* Checksum-valid but out-of-range coordinates must not overwrite. */
    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123522", 'A',
                      "9500.0000", "N", "01131.000", "E", "230394");
    pipeline_feed_text(&pipeline, sentence, 500U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_BAD_FIELD);

    snapshot = gps_fix_get_snapshot(&pipeline.fix);
    stats = gps_nmea_get_stats(&pipeline.parser);
    CHECK(snapshot->state == GPS_FIX_STATE_FIXED);
    CHECK(snapshot->valid);
    CHECK(snapshot->latitude == before.latitude);
    CHECK(snapshot->longitude == before.longitude);
    CHECK(snapshot->last_valid_latitude == before.last_valid_latitude);
    CHECK(snapshot->last_valid_longitude == before.last_valid_longitude);
    CHECK(snapshot->last_valid_uptime_ms == before.last_valid_uptime_ms);
    CHECK(stats->checksum_fail == 1U);
    CHECK(stats->overlong_drop == 1U);
    CHECK(stats->bad_format == 1U);
    CHECK(stats->bad_field == 1U);

    /* Legal V clears current but history still stays untouched. */
    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123523", 'V',
                      "", "", "", "", "230394");
    pipeline_feed_text(&pipeline, sentence, 600U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_RMC);
    CHECK(snapshot->state == GPS_FIX_STATE_NO_FIX);
    CHECK(!snapshot->valid);
    CHECK(snapshot->latitude == 0.0);
    CHECK(snapshot->longitude == 0.0);
    CHECK(snapshot->last_valid_latitude == before.last_valid_latitude);
    CHECK(snapshot->last_valid_longitude == before.last_valid_longitude);
    CHECK(snapshot->last_valid_uptime_ms == before.last_valid_uptime_ms);

    /* Corrupted A after V must not self-heal or overwrite. */
    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123524", 'A',
                      "4807.038", "N", "01131.000", "E", "230394");
    corrupt_checksum(sentence);
    pipeline_feed_text(&pipeline, sentence, 700U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_CHECKSUM_ERROR);
    CHECK(snapshot->state == GPS_FIX_STATE_NO_FIX);
    CHECK(!snapshot->valid);
    CHECK(snapshot->last_valid_latitude == before.last_valid_latitude);
}

static void test_rmc_v_malformed_coordinates_rejected(void)
{
    GpsPipeline pipeline;
    const GpsFixSnapshot *snapshot;
    const GpsNmeaStats *stats;
    char sentence[TEST_SENTENCE_CAP];

    pipeline_init(&pipeline, 100U);
    snapshot = gps_fix_get_snapshot(&pipeline.fix);
    stats = gps_nmea_get_stats(&pipeline.parser);

    make_rmc_sentence(sentence, sizeof(sentence), "GPRMC", "123519", 'V',
                      "9500.0000", "N", "", "", "230394");
    pipeline_feed_text(&pipeline, sentence, 100U);
    CHECK(pipeline.capture.events[0] == GPS_NMEA_EVENT_BAD_FIELD);
    CHECK(snapshot->state == GPS_FIX_STATE_SEARCHING);
    CHECK(stats->bad_field == 1U);
    CHECK(stats->rmc_no_fix == 0U);
}

static void test_uart_init_errors_and_params(void)
{
    const uart_attr_t *attr;
    const uart_pin_config_t *pins;
    GpsUartStats stats;

    fake_uart_reset();
    CHECK(gps_uart_deinit() == GPS_UART_ERR_NOT_INITIALIZED);

    fake_uart_reset();
    fake_uart_set_init_result(ERRCODE_INVALID_PARAM);
    CHECK(gps_uart_init() == GPS_UART_ERR_INIT_FAILED);
    CHECK(gps_uart_get_status() == GPS_UART_ERR_INIT_FAILED);
    CHECK(!gps_uart_is_initialized());
    CHECK(fake_uart_init_calls() == 1);
    CHECK(fake_uart_register_calls() == 0);
    CHECK(fake_uart_get_callback() == NULL);

    fake_uart_reset();
    fake_uart_set_register_result(ERRCODE_FAIL);
    CHECK(gps_uart_init() == GPS_UART_ERR_CALLBACK_FAILED);
    CHECK(gps_uart_get_status() == GPS_UART_ERR_CALLBACK_FAILED);
    CHECK(!gps_uart_is_initialized());
    CHECK(fake_uart_get_callback() == NULL);
    CHECK(fake_uart_deinit_calls() == 1);
    CHECK(fake_uart_unregister_calls() >= 1);

    fake_uart_reset();
    CHECK(gps_uart_init() == GPS_UART_OK);
    CHECK(gps_uart_init() == GPS_UART_ERR_ALREADY_INITIALIZED);
    attr = fake_uart_last_attr();
    pins = fake_uart_last_pins();
    CHECK(attr->baud_rate == 9600U);
    CHECK(attr->data_bits == UART_DATA_BIT_8);
    CHECK(attr->stop_bits == UART_STOP_BIT_1);
    CHECK(attr->parity == UART_PARITY_NONE);
    CHECK(attr->flow_ctrl == UART_FLOW_CTRL_NONE);
    CHECK(pins->tx_pin == S_MGPIO8);
    CHECK(pins->rx_pin == S_MGPIO7);
    CHECK(pins->cts_pin == PIN_NONE);
    CHECK(pins->rts_pin == PIN_NONE);
    CHECK(fake_uart_last_buffer_size() == GPS_UART_HW_RX_BUFFER_SIZE);
    CHECK(fake_uart_last_condition() ==
          UART_RX_CONDITION_FULL_OR_SUFFICIENT_DATA_OR_IDLE);
    CHECK(fake_uart_last_trigger_size() == GPS_UART_RX_TRIGGER_SIZE);
    CHECK(fake_uart_get_callback() != NULL);

    gps_uart_get_stats(&stats);
    CHECK(stats.rx_callbacks == 0U);
    CHECK(stats.buffered_bytes == 0U);

    CHECK(gps_uart_deinit() == GPS_UART_OK);
    CHECK(!fake_uart_is_inited());
    CHECK(!gps_uart_is_initialized());
    CHECK(gps_uart_get_status() == GPS_UART_OK);
    CHECK(gps_uart_deinit() == GPS_UART_ERR_NOT_INITIALIZED);
}

static void test_uart_error_callback_discards_block(void)
{
    const uint8_t bytes[4] = { '$', 'G', 'P', 'R' };
    GpsUartStats stats;
    uint8_t out[8];

    fake_uart_reset();
    CHECK(gps_uart_init() == GPS_UART_OK);
    CHECK(fake_uart_emit(bytes, 4U, true) == 1);
    gps_uart_get_stats(&stats);
    CHECK(stats.rx_callbacks == 1U);
    CHECK(stats.line_error_callbacks == 1U);
    CHECK(stats.line_error_dropped_bytes == 4U);
    CHECK(stats.rx_bytes == 0U);
    CHECK(stats.enqueued_bytes == 0U);
    CHECK(stats.buffered_bytes == 0U);
    CHECK(gps_uart_read(out, sizeof(out)) == 0U);
    CHECK(gps_uart_deinit() == GPS_UART_OK);
}

static void run_test(const char *name, void (*test_function)(void))
{
    int failures_before = g_failures;
    int checks_before = g_checks;

    test_function();
    if (g_failures == failures_before) {
        printf("PASS %s (%d checks)\n", name, g_checks - checks_before);
    } else {
        printf("FAIL %s (%d failed)\n", name, g_failures - failures_before);
    }
}

int main(void)
{
    run_test("1_normal_rmc_a_and_gnrmc", test_normal_rmc_a);
    run_test("2_south_west_conversion", test_south_west_conversion);
    run_test("3_legal_rmc_v_no_fix", test_legal_rmc_v_no_fix);
    run_test("4_checksum_error_discarded", test_checksum_error_discarded);
    run_test("5_checksum_error_does_not_change_state",
             test_checksum_error_does_not_change_state);
    run_test("6_truncated_and_resync", test_truncated_and_resync);
    run_test("7_overlong_sentence", test_overlong_sentence);
    run_test("8_missing_required_fields", test_missing_required_fields);
    run_test("9_bad_coordinate_format", test_bad_coordinate_format);
    run_test("10_coordinate_out_of_range", test_coordinate_out_of_range);
    run_test("11_continuous_multiple_frames", test_continuous_multiple_frames);
    run_test("12_split_across_uart_callbacks",
             test_split_across_uart_callbacks);
    run_test("13_ring_buffer_full", test_ring_buffer_full);
    run_test("14_uart_no_data_nonblocking", test_uart_no_data_nonblocking);
    run_test("15_fix_timeout", test_fix_timeout);
    run_test("16_invalid_packets_do_not_overwrite_last_valid",
             test_invalid_packets_do_not_overwrite_last_valid);
    run_test("17_rmc_v_malformed_coordinates_rejected",
             test_rmc_v_malformed_coordinates_rejected);
    run_test("18_uart_init_errors_and_params",
             test_uart_init_errors_and_params);
    run_test("19_uart_error_callback_discards_block",
             test_uart_error_callback_discards_block);

    printf("SUMMARY checks=%d failures=%d\n", g_checks, g_failures);
    if (g_failures == 0) {
        printf("RESULT PASS\n");
        return 0;
    }
    printf("RESULT FAIL\n");
    return 1;
}
