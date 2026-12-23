/*
 * SmartPet stage 2 section 3 regression task.
 * Uses the device service layer only; log format kept compatible with the
 * section 2 hardware verification firmware for direct regression comparison.
 */

#include <stdio.h>
#include <unistd.h>

#include "cmsis_os2.h"
#include "device_service.h"
#include "ohos_init.h"

#define SP_SENSOR_STACK_SIZE   (1024 * 10)
#define SP_SENSOR_PRIO         24
#define SP_BUTTON_STACK_SIZE   (1024 * 4)
#define SP_BUTTON_PRIO         25
#define SP_SENSOR_PERIOD_US    1000000
#define SP_BUTTON_POLL_US      10000
#define SP_LIGHT_PULSE_US      500000
#define SP_MOTOR_PULSE_US      300000

static void PrintSensorSample(unsigned long seq, float temperature, float humidity, float lux)
{
    float tMag;
    float rhMag;
    float luxMag;
    int tSign;
    int tInt;
    int tFrac;
    int rhInt;
    int rhFrac;
    int luxInt;
    int luxFrac;

    tSign = (temperature < 0.0f) ? -1 : 1;
    tMag = (temperature < 0.0f) ? -temperature : temperature;
    tInt = (int)tMag;
    tFrac = (int)((tMag - (float)tInt) * 100.0f + 0.5f);
    if (tFrac >= 100) {
        tInt += 1;
        tFrac -= 100;
    }

    rhInt = (int)humidity;
    rhFrac = (int)((humidity - (float)rhInt) * 100.0f + 0.5f);
    if (rhFrac >= 100) {
        rhInt += 1;
        rhFrac -= 100;
    }

    luxInt = (int)lux;
    luxFrac = (int)((lux - (float)luxInt) * 10.0f + 0.5f);
    if (luxFrac >= 10) {
        luxInt += 1;
        luxFrac -= 10;
    }

    printf("[SENSOR][seq=%lu] VALID T=%s%d.%d%dC RH=%d.%d%d%%RH Lux=%d.%dx\r\n",
           seq, (tSign < 0) ? "-" : "", tInt, tFrac / 10, tFrac % 10,
           rhInt, rhFrac / 10, rhFrac % 10, luxInt, luxFrac);
}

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

    printf("[ACTUATOR] self-test done, both outputs forced OFF\r\n");
}

static void SensorTask(void)
{
    SpHwStatus initStatus;
    SpHwStatus readStatus;
    SpEnvironmentSample sample;
    const SpDeviceState *state;

    initStatus = sp_device_init();
    if (initStatus != SP_HW_OK) {
        printf("[SENSOR] hardware init failed: %s\r\n", sp_hw_status_name(initStatus));
    } else {
        printf("[SENSOR] hardware init OK (I2C1, GPIO9 light, GPIO11 motor)\r\n");
    }

    ActuatorSelfTest();

    for (;;) {
        initStatus = sp_device_init();
        if (initStatus != SP_HW_OK) {
            printf("[SENSOR] hardware init retry: %s\r\n", sp_hw_status_name(initStatus));
            usleep(SP_SENSOR_PERIOD_US);
            continue;
        }

        readStatus = sp_device_read_sample(&sample);
        state = sp_device_state();
        if (readStatus == SP_HW_OK && state->sampleValid) {
            PrintSensorSample((unsigned long)state->sampleSeq, sample.temperatureC,
                              sample.humidityPct, sample.lightLux);
        } else {
            printf("[SENSOR][seq=%lu] INVALID", (unsigned long)state->sampleSeq);
            if (state->sht30Status != SP_HW_OK) {
                printf(" SHT30=%s", sp_hw_status_name(state->sht30Status));
            }
            if (state->bh1750Status != SP_HW_OK) {
                printf(" BH1750=%s", sp_hw_status_name(state->bh1750Status));
            }
            printf("\r\n");
        }
        usleep(SP_SENSOR_PERIOD_US);
    }
}

static void ButtonTask(void)
{
    SpHwStatus status;
    SpButtonEvent event;
    unsigned long seq = 0;

    for (;;) {
        status = sp_device_init();
        if (status == SP_HW_OK) {
            break;
        }
        printf("[BUTTON] init failed: %s\r\n", sp_hw_status_name(status));
        usleep(SP_SENSOR_PERIOD_US);
    }
    printf("[BUTTON] init OK (GPIO3, active low, pull-up, debounce 3x10ms)\r\n");

    for (;;) {
        event = sp_device_button_poll();
        if (event == SP_BUTTON_SHORT) {
            seq++;
            printf("[BUTTON][seq=%lu] SHORT_PRESS detected (held < 1500ms)\r\n", seq);
        } else if (event == SP_BUTTON_LONG) {
            seq++;
            printf("[BUTTON][seq=%lu] LONG_PRESS detected (held >= 1500ms)\r\n", seq);
        }
        usleep(SP_BUTTON_POLL_US);
    }
}

static void SmartPetHwCheckEntry(void)
{
    osThreadAttr_t attr;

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
    printf("[SMARTPET] stage2 section3 device service started\r\n");
}

APP_FEATURE_INIT(SmartPetHwCheckEntry);
