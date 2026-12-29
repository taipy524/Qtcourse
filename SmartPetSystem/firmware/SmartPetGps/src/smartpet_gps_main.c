/*
 * SmartPet GPS independent firmware entry (stage 2 step B).
 *
 * Initializes the GPS service, creates SpGpsTask and the independent
 * SpNetworkTask. Wi-Fi/TCP/protocol failures or missing configuration only
 * affect SpNetworkTask; SpGpsTask continues UART/NMEA/fix processing.
 */

#include <stdio.h>
#include <string.h>

#include "cmsis_os2.h"
#include "ohos_init.h"

#include "gps_network_service.h"
#include "gps_service.h"

#define SP_GPS_TASK_STACK_SIZE         (1024 * 8)
#define SP_GPS_TASK_PRIO               22
#define SP_GPS_NETWORK_STACK_SIZE      (1024 * 10)
#define SP_GPS_NETWORK_TASK_PRIO       23

static void SmartPetGpsEntry(void)
{
    osThreadAttr_t attr;
    GpsServiceStatus status;

    status = gps_service_init();
    if (status != GPS_SERVICE_OK) {
        printf("[GPS][ERROR] service init failed: %s; continuing to create tasks\r\n",
               gps_service_status_name(status));
    }

    memset(&attr, 0, sizeof(attr));
    attr.name = "SpGpsTask";
    attr.attr_bits = 0U;
    attr.cb_mem = NULL;
    attr.cb_size = 0U;
    attr.stack_mem = NULL;
    attr.stack_size = SP_GPS_TASK_STACK_SIZE;
    attr.priority = SP_GPS_TASK_PRIO;

    if (osThreadNew((osThreadFunc_t)gps_service_task, NULL, &attr) == NULL) {
        printf("[GPS][ERROR] failed to create GPS task\r\n");
    } else {
        printf("[GPS] GPS task created\r\n");
    }

    memset(&attr, 0, sizeof(attr));
    attr.name = "SpNetworkTask";
    attr.attr_bits = 0U;
    attr.cb_mem = NULL;
    attr.cb_size = 0U;
    attr.stack_mem = NULL;
    attr.stack_size = SP_GPS_NETWORK_STACK_SIZE;
    attr.priority = SP_GPS_NETWORK_TASK_PRIO;

    if (osThreadNew((osThreadFunc_t)gps_network_service_task, NULL, &attr) == NULL) {
        printf("[GPS][ERROR] failed to create GPS network task\r\n");
    } else {
        printf("[GPS] standalone firmware entry: GPS + network tasks created\r\n");
    }
}

APP_FEATURE_INIT(SmartPetGpsEntry);
