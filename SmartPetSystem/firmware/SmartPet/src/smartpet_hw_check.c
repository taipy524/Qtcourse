/*
 * SmartPet stage 2 section 5 task entry.
 * Sensor sampling, auto/manual policy, button handling and actuator control
 * are delegated to the business service layer; Wi-Fi/TCP/JSON runs in the
 * network service task.
 */

#include <stdio.h>
#include <unistd.h>

#include "business_service.h"
#include "cmsis_os2.h"
#include "device_service.h"
#include "network_service.h"
#include "ohos_init.h"

#define SP_SENSOR_STACK_SIZE   (1024 * 10)
#define SP_SENSOR_PRIO         24
#define SP_BUTTON_STACK_SIZE   (1024 * 4)
#define SP_BUTTON_PRIO         25
#define SP_NETWORK_STACK_SIZE  (1024 * 10)
#define SP_NETWORK_PRIO        23
#define SP_SENSOR_PERIOD_US    1000000
#define SP_BUTTON_POLL_US      10000
#define SP_LIGHT_PULSE_US      500000
#define SP_MOTOR_PULSE_US      300000

static volatile int g_businessReady = 0;

static void ActuatorSelfTest(void)
{
    SpHwStatus status;
    const SpDeviceState *state;

    printf("[ACTUATOR] self-test start (light pulse 500ms, motor pulse 300ms)\r\n");

    status = sp_device_set_light(1);
    state = sp_device_state();
    printf("[LIGHT] SET ON status=%s readback=%s\r\n", sp_hw_status_name(status),
           state->lightOn ? "ON" : "OFF");
    usleep(SP_LIGHT_PULSE_US);
    status = sp_device_set_light(0);
    state = sp_device_state();
    printf("[LIGHT] SET OFF status=%s readback=%s\r\n", sp_hw_status_name(status),
           state->lightOn ? "ON" : "OFF");

    status = sp_device_set_motor(1);
    state = sp_device_state();
    printf("[MOTOR] SET ON status=%s readback=%s\r\n", sp_hw_status_name(status),
           state->motorOn ? "ON" : "OFF");
    usleep(SP_MOTOR_PULSE_US);
    status = sp_device_set_motor(0);
    state = sp_device_state();
    printf("[MOTOR] SET OFF status=%s readback=%s\r\n", sp_hw_status_name(status),
           state->motorOn ? "ON" : "OFF");

    printf("[ACTUATOR] self-test done, requested outputs OFF\r\n");
}

static void SensorTask(void)
{
    SpHwStatus initStatus;

    for (;;) {
        initStatus = sp_device_init();
        if (initStatus == SP_HW_OK) {
            break;
        }
        printf("[SENSOR] hardware init failed, retry: %s\r\n", sp_hw_status_name(initStatus));
        usleep(SP_SENSOR_PERIOD_US);
    }
    printf("[SENSOR] hardware init OK (I2C1, SHT30, BH1750, GPIO9 light, GPIO11 motor)\r\n");

    ActuatorSelfTest();
    sp_business_service_sync_outputs();
    sp_business_service_mark_ready();
    g_businessReady = 1;

    for (;;) {
        sp_business_service_sample();
        usleep(SP_SENSOR_PERIOD_US);
    }
}

static void ButtonTask(void)
{
    SpHwStatus status;
    SpButtonEvent event;

    for (;;) {
        status = sp_device_init();
        if (status == SP_HW_OK) {
            break;
        }
        printf("[BUTTON] init failed, retry: %s\r\n", sp_hw_status_name(status));
        usleep(SP_SENSOR_PERIOD_US);
    }
    printf("[BUTTON] init OK (GPIO3, active low, pull-up, debounce 3x10ms)\r\n");

    while (!g_businessReady) {
        usleep(SP_BUTTON_POLL_US);
    }

    for (;;) {
        event = sp_device_button_poll();
        if (event != SP_BUTTON_NONE) {
            sp_business_service_key(event);
        }
        usleep(SP_BUTTON_POLL_US);
    }
}

static void SmartPetHwCheckEntry(void)
{
    osThreadAttr_t attr;
    SpHwStatus initStatus;

    initStatus = sp_device_init_guard_init();
    if (initStatus != SP_HW_OK) {
        printf("[SMARTPET] init guard failed: %s\r\n", sp_hw_status_name(initStatus));
        return;
    }

    initStatus = sp_business_service_init();
    if (initStatus != SP_HW_OK) {
        printf("[SMARTPET] business service init failed: %s\r\n", sp_hw_status_name(initStatus));
        return;
    }

    printf("[BUSINESS] defaults mode=AUTO light_on_below=150lx light_off_at=300lx "
           "temp_trigger_above=30C recover_le=29C hum_trigger_above=70%%RH recover_le=65%%RH\r\n");

    attr.name = "SpSensorTask";
    attr.attr_bits = 0U;
    attr.cb_mem = NULL;
    attr.cb_size = 0U;
    attr.stack_mem = NULL;
    attr.stack_size = SP_SENSOR_STACK_SIZE;
    attr.priority = SP_SENSOR_PRIO;
    if (osThreadNew((osThreadFunc_t)SensorTask, NULL, &attr) == NULL) {
        printf("[SMARTPET] failed to create sensor task\r\n");
        return;
    }

    attr.name = "SpButtonTask";
    attr.stack_size = SP_BUTTON_STACK_SIZE;
    attr.priority = SP_BUTTON_PRIO;
    if (osThreadNew((osThreadFunc_t)ButtonTask, NULL, &attr) == NULL) {
        printf("[SMARTPET] failed to create button task\r\n");
    }

    attr.name = "SpNetworkTask";
    attr.stack_size = SP_NETWORK_STACK_SIZE;
    attr.priority = SP_NETWORK_PRIO;
    if (osThreadNew((osThreadFunc_t)sp_network_service_task, NULL, &attr) == NULL) {
        printf("[SMARTPET] failed to create network task\r\n");
        return;
    }
    printf("[SMARTPET] stage2 section5 Wi-Fi/TCP/JSON network started\r\n");
}

APP_FEATURE_INIT(SmartPetHwCheckEntry);
