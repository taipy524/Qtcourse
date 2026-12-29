/*
 * Host unit tests for GPS protocol builders (UTC cold-start extension):
 *   - timestamp=null + time_synced=false before reliable UTC
 *   - real ISO UTC timestamp + time_synced=true after RMC A sync
 *   - valid=true is rejected without reliable UTC; invalid fixes omit coordinates
 * No hardware, UART, COM port or RTOS is used.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "gps_protocol.h"

static int g_checks;
static int g_failures;

#define CHECK(cond) do { \
    g_checks++; \
    if (!(cond)) { \
        g_failures++; \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

static bool has_text(const char *text, const char *needle)
{
    return text != NULL && needle != NULL && strstr(text, needle) != NULL;
}

static void test_utc_parsing_and_formatting(void)
{
    uint64_t unix_ms = 0U;
    char timestamp[25];

    CHECK(gps_protocol_parse_rmc_utc("271226", "123519.5", &unix_ms));
    gps_protocol_format_utc_timestamp(unix_ms, timestamp, sizeof(timestamp));
    CHECK(strcmp(timestamp, "2026-12-27T12:35:19.500Z") == 0);

    CHECK(gps_protocol_parse_rmc_utc("290224", "000000", &unix_ms));
    gps_protocol_format_utc_timestamp(unix_ms, timestamp, sizeof(timestamp));
    CHECK(strcmp(timestamp, "2024-02-29T00:00:00.000Z") == 0);

    CHECK(!gps_protocol_parse_rmc_utc("300226", "000000", &unix_ms));
    CHECK(!gps_protocol_parse_rmc_utc("271226", "240000", &unix_ms));
    CHECK(!gps_protocol_parse_rmc_utc("", "", &unix_ms));
}

static void test_hello_builders(void)
{
    GpsProtocolHelloInfo info;
    char frame[4096];
    int len;

    info.deviceId = "bearpi-gps-001";
    info.deviceName = "SmartPet GPS BearPi";
    info.model = "BearPi-HM Nano 2 + E53-ST1 (L80-R)";
    info.firmwareVersion = "0.1.0-gps";
    info.heartbeatIntervalMs = 2000;

    len = gps_protocol_build_hello(&info, 1U, NULL, frame, sizeof(frame));
    CHECK(len > 0);
    if (len > 0) {
        CHECK(frame[len - 1] == '\n');
        CHECK(has_text(frame, "\"protocol\":\"smartpet/1.0\""));
        CHECK(has_text(frame, "\"msg_type\":\"hello\""));
        CHECK(has_text(frame, "\"seq\":1"));
        CHECK(has_text(frame, "\"timestamp\":null"));
        CHECK(has_text(frame, "\"time_synced\":false"));
        CHECK(has_text(frame, "\"source\":\"hardware\""));
        CHECK(has_text(frame, "\"role\":\"gps_tracker\""));
        CHECK(has_text(frame, "\"capabilities\":[\"heartbeat\",\"gps\"]"));
        CHECK(has_text(frame, "\"feeder\":{\"present\":false,\"capacity_g\":0,\"stock_g\":0}"));
        CHECK(!has_text(frame, "1970-01-01"));
        CHECK(!has_text(frame, "\"timestamp\":\""));
    }

    len = gps_protocol_build_hello(&info, 2U,
                                   "2026-12-27T12:35:19.500Z", frame, sizeof(frame));
    CHECK(len > 0);
    if (len > 0) {
        CHECK(has_text(frame, "\"timestamp\":\"2026-12-27T12:35:19.500Z\""));
        CHECK(has_text(frame, "\"time_synced\":true"));
        CHECK(!has_text(frame, "\"timestamp\":null"));
    }

    info.deviceId = "";
    CHECK(gps_protocol_build_hello(&info, 1U, NULL, frame, sizeof(frame)) < 0);
}

static void test_heartbeat_builders(void)
{
    char frame[4096];
    int len;

    len = gps_protocol_build_heartbeat("bearpi-gps-001", 3U, NULL, 12345U,
                                       frame, sizeof(frame));
    CHECK(len > 0);
    if (len > 0) {
        CHECK(has_text(frame, "\"msg_type\":\"heartbeat\""));
        CHECK(has_text(frame, "\"timestamp\":null"));
        CHECK(has_text(frame, "\"time_synced\":false"));
        CHECK(has_text(frame, "\"uptime_ms\":12345"));
        CHECK(has_text(frame, "\"source\":\"hardware\""));
    }

    len = gps_protocol_build_heartbeat("bearpi-gps-001", 4U,
                                       "2026-12-27T12:35:20.000Z", 13000U,
                                       frame, sizeof(frame));
    CHECK(len > 0);
    if (len > 0) {
        CHECK(has_text(frame, "\"timestamp\":\"2026-12-27T12:35:20.000Z\""));
        CHECK(has_text(frame, "\"time_synced\":true"));
        CHECK(!has_text(frame, "\"timestamp\":null"));
    }

    CHECK(gps_protocol_build_heartbeat("bearpi-gps-001", 1U,
                                       "not-an-iso-time", 1000U, frame, sizeof(frame)) < 0);
}

static void test_gps_builders(void)
{
    char frame[4096];
    int len;
    const char *statuses[] = { "searching", "no_fix", "unavailable" };
    size_t i;

    for (i = 0U; i < sizeof(statuses) / sizeof(statuses[0]); i++) {
        len = gps_protocol_build_gps("bearpi-gps-001", (uint32_t)(10U + i), NULL,
                                     false, statuses[i], 0.0, 0.0, frame, sizeof(frame));
        CHECK(len > 0);
        if (len > 0) {
            CHECK(has_text(frame, "\"msg_type\":\"gps\""));
            CHECK(has_text(frame, "\"timestamp\":null"));
            CHECK(has_text(frame, "\"time_synced\":false"));
            CHECK(has_text(frame, "\"valid\":false"));
            CHECK(has_text(frame, statuses[i]));
            CHECK(!has_text(frame, "latitude"));
            CHECK(!has_text(frame, "longitude"));
            CHECK(!has_text(frame, "altitude_m"));
            CHECK(!has_text(frame, "satellites"));
            CHECK(!has_text(frame, "1970-01-01"));
        }
    }

    /* A valid coordinate fix must never be emitted before real UTC is available. */
    CHECK(gps_protocol_build_gps("bearpi-gps-001", 20U, NULL, true, "fixed",
                                 22.543096, 114.057865, frame, sizeof(frame)) < 0);

    len = gps_protocol_build_gps("bearpi-gps-001", 21U,
                                 "2026-12-27T12:35:21.000Z", true, "fixed",
                                 22.543096, 114.057865, frame, sizeof(frame));
    CHECK(len > 0);
    if (len > 0) {
        CHECK(has_text(frame, "\"timestamp\":\"2026-12-27T12:35:21.000Z\""));
        CHECK(has_text(frame, "\"time_synced\":true"));
        CHECK(has_text(frame, "\"valid\":true"));
        CHECK(has_text(frame, "\"status\":\"fixed\""));
        CHECK(has_text(frame, "\"latitude\":22.543096"));
        CHECK(has_text(frame, "\"longitude\":114.057865"));
        CHECK(!has_text(frame, "altitude_m"));
        CHECK(!has_text(frame, "satellites"));
    }

    CHECK(gps_protocol_build_gps("bearpi-gps-001", 22U,
                                 "2026-12-27T12:35:22.000Z", true, "fixed",
                                 91.0, 114.0, frame, sizeof(frame)) < 0);
    CHECK(gps_protocol_build_gps("bearpi-gps-001", 23U, NULL, false, "fixed",
                                 0.0, 0.0, frame, sizeof(frame)) < 0);
    CHECK(gps_protocol_build_gps("bearpi-gps-001", 24U, NULL, true, "searching",
                                 0.0, 0.0, frame, sizeof(frame)) < 0);
}

int main(void)
{
    test_utc_parsing_and_formatting();
    test_hello_builders();
    test_heartbeat_builders();
    test_gps_builders();
    printf("SUMMARY checks=%d failures=%d\n", g_checks, g_failures);
    return (g_failures == 0) ? 0 : 1;
}
