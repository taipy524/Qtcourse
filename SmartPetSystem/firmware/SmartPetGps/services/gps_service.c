/*
 * Independent GPS service: hardware init, bounded polling loop and
 * mutex-protected snapshot publication. No network/protocol code lives here.
 */

#include "gps_service.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "cmsis_os2.h"
#include "iot_errno.h"
#include "iot_gpio.h"
#include "iot_gpio_ex.h"

#define GPS_RST_GPIO                  10
#define GPS_EN_GPIO                   13
#define GPS_TASK_CHUNK_SIZE           32U
#define GPS_TASK_MAX_BYTES_PER_LOOP   256U
#define GPS_TASK_PERIOD_US            50000U

static GpsNmeaParser g_parser;
static GpsFixTracker g_fix;
static GpsServiceSnapshot g_snapshot;
static osMutexId_t g_snapshot_mutex = NULL;

static uint64_t gps_service_uptime_ms(void)
{
    uint32_t freq = osKernelGetTickFreq();
    uint32_t ticks = osKernelGetTickCount();

    if (freq == 0U) {
        freq = 100U;
    }
    return ((uint64_t)ticks * 1000ULL) / (uint64_t)freq;
}

const char *gps_service_status_name(GpsServiceStatus status)
{
    switch (status) {
    case GPS_SERVICE_OK:
        return "ok";
    case GPS_SERVICE_ERR_NOT_READY:
        return "not_ready";
    case GPS_SERVICE_ERR_SYNC:
        return "sync_error";
    case GPS_SERVICE_ERR_GPIO:
        return "gpio_error";
    case GPS_SERVICE_ERR_UART:
        return "uart_error";
    default:
        return "unknown";
    }
}

static GpsServiceStatus gps_board_gpio_init(void)
{
    /*
     * GPS board only: GPIO10 = GPS_RST, GPIO13 = GPS_EN, both output low as
     * in the SDK reference initialization. GPIO11 is deliberately never
     * initialized or touched (no buzzer/PWM, no E53ST1Init/BeepStatusSet).
     */
    if (IoTGpioInit(GPS_RST_GPIO) != IOT_SUCCESS) {
        return GPS_SERVICE_ERR_GPIO;
    }
    if (IoTGpioSetFunc(GPS_RST_GPIO, IOT_GPIO_FUNC_GPIO_10_GPIO) != IOT_SUCCESS) {
        return GPS_SERVICE_ERR_GPIO;
    }
    if (IoTGpioSetDir(GPS_RST_GPIO, IOT_GPIO_DIR_OUT) != IOT_SUCCESS) {
        return GPS_SERVICE_ERR_GPIO;
    }
    if (IoTGpioSetOutputVal(GPS_RST_GPIO, IOT_GPIO_VALUE0) != IOT_SUCCESS) {
        return GPS_SERVICE_ERR_GPIO;
    }

    if (IoTGpioInit(GPS_EN_GPIO) != IOT_SUCCESS) {
        return GPS_SERVICE_ERR_GPIO;
    }
    if (IoTGpioSetFunc(GPS_EN_GPIO, IOT_GPIO_FUNC_GPIO_13_GPIO) != IOT_SUCCESS) {
        return GPS_SERVICE_ERR_GPIO;
    }
    if (IoTGpioSetDir(GPS_EN_GPIO, IOT_GPIO_DIR_OUT) != IOT_SUCCESS) {
        return GPS_SERVICE_ERR_GPIO;
    }
    if (IoTGpioSetOutputVal(GPS_EN_GPIO, IOT_GPIO_VALUE0) != IOT_SUCCESS) {
        return GPS_SERVICE_ERR_GPIO;
    }

    return GPS_SERVICE_OK;
}

static void gps_service_publish_snapshot(uint64_t uptime_ms,
                                         GpsServiceStatus init_status,
                                         bool uart_ready)
{
    const GpsFixSnapshot *fix_snapshot;
    const GpsNmeaStats *parser_stats;
    GpsUartStats uart_stats;

    if (g_snapshot_mutex == NULL) {
        return;
    }

    fix_snapshot = gps_fix_get_snapshot(&g_fix);
    parser_stats = gps_nmea_get_stats(&g_parser);
    gps_uart_get_stats(&uart_stats);

    if (osMutexAcquire(g_snapshot_mutex, osWaitForever) != osOK) {
        return;
    }

    g_snapshot.init_status = init_status;
    g_snapshot.uart_ready = uart_ready;
    g_snapshot.uptime_ms = uptime_ms;
    if (fix_snapshot != NULL) {
        g_snapshot.fix = *fix_snapshot;
    } else {
        memset(&g_snapshot.fix, 0, sizeof(g_snapshot.fix));
    }
    if (parser_stats != NULL) {
        g_snapshot.parser = *parser_stats;
    } else {
        memset(&g_snapshot.parser, 0, sizeof(g_snapshot.parser));
    }
    g_snapshot.uart = uart_stats;

    (void)osMutexRelease(g_snapshot_mutex);
}

GpsServiceStatus gps_service_init(void)
{
    osMutexId_t mutex;

    if (g_snapshot_mutex != NULL) {
        return GPS_SERVICE_OK;
    }

    gps_nmea_init(&g_parser);
    gps_fix_init(&g_fix);
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    g_snapshot.init_status = GPS_SERVICE_ERR_NOT_READY;
    if (gps_fix_get_snapshot(&g_fix) != NULL) {
        g_snapshot.fix = *gps_fix_get_snapshot(&g_fix);
    }

    mutex = osMutexNew(NULL);
    if (mutex == NULL) {
        return GPS_SERVICE_ERR_SYNC;
    }
    g_snapshot_mutex = mutex;
    return GPS_SERVICE_OK;
}

bool gps_service_get_snapshot(GpsServiceSnapshot *out_snapshot)
{
    if (out_snapshot == NULL || g_snapshot_mutex == NULL) {
        return false;
    }
    if (osMutexAcquire(g_snapshot_mutex, osWaitForever) != osOK) {
        return false;
    }
    *out_snapshot = g_snapshot;
    if (osMutexRelease(g_snapshot_mutex) != osOK) {
        return false;
    }
    return true;
}

static GpsServiceStatus gps_service_hardware_init(void)
{
    GpsServiceStatus status;
    GpsUartStatus uart_status;
    uint64_t now_ms;

    gps_nmea_init(&g_parser);
    gps_fix_init(&g_fix);
    now_ms = gps_service_uptime_ms();

    status = gps_board_gpio_init();
    if (status == GPS_SERVICE_OK) {
        uart_status = gps_uart_init();
        if (uart_status != GPS_UART_OK) {
            printf("[GPS][ERROR] UART2 init failed: %s\r\n",
                   gps_uart_status_name(uart_status));
            status = GPS_SERVICE_ERR_UART;
        }
    } else {
        printf("[GPS][ERROR] GPIO10/13 init failed\r\n");
    }

    if (status == GPS_SERVICE_OK) {
        gps_fix_set_available(&g_fix, true, now_ms);
        printf("[GPS] init OK: UART2 9600 8N1, GPIO10=RST low, GPIO13=EN low, GPIO11 untouched\r\n");
    } else {
        gps_fix_set_available(&g_fix, false, now_ms);
        printf("[GPS][ERROR] hardware init failed: %s\r\n",
               gps_service_status_name(status));
    }

    gps_service_publish_snapshot(now_ms, status, status == GPS_SERVICE_OK);
    return status;
}

void gps_service_task(void)
{
    GpsServiceStatus status;
    const GpsFixSnapshot *fix_snapshot;
    GpsFixState last_logged_state;
    uint8_t chunk[GPS_TASK_CHUNK_SIZE];
    GpsRmcSentence rmc;
    size_t processed;
    size_t i;

    status = gps_service_hardware_init();
    fix_snapshot = gps_fix_get_snapshot(&g_fix);
    last_logged_state = (fix_snapshot != NULL) ? fix_snapshot->state
                                               : GPS_FIX_STATE_UNAVAILABLE;

    for (;;) {
        uint64_t now_ms = gps_service_uptime_ms();

        if (status == GPS_SERVICE_OK) {
            processed = 0U;
            while (processed < GPS_TASK_MAX_BYTES_PER_LOOP) {
                size_t count = gps_uart_read(chunk, sizeof(chunk));

                if (count == 0U) {
                    break;
                }
                for (i = 0U; i < count; i++) {
                    GpsNmeaEvent event = gps_nmea_feed_byte(&g_parser, chunk[i], &rmc);

                    if (event == GPS_NMEA_EVENT_RMC) {
                        gps_fix_handle_rmc(&g_fix, &rmc, now_ms);
                    }
                }
                processed += count;
            }
            gps_fix_tick(&g_fix, now_ms);
        }

        fix_snapshot = gps_fix_get_snapshot(&g_fix);
        if (fix_snapshot != NULL && fix_snapshot->state != last_logged_state) {
            last_logged_state = fix_snapshot->state;
            if (last_logged_state == GPS_FIX_STATE_FIXED) {
                printf("[GPS] state=fixed lat=%.6f lon=%.6f\r\n",
                       fix_snapshot->latitude, fix_snapshot->longitude);
            } else {
                printf("[GPS] state=%s\r\n", gps_fix_state_name(last_logged_state));
            }
        }

        gps_service_publish_snapshot(now_ms, status, status == GPS_SERVICE_OK);
        usleep(GPS_TASK_PERIOD_US);
    }
}
