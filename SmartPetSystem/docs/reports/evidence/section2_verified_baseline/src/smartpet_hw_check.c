/*
 * SmartPet stage 2 section 2: minimal hardware verification task.
 *
 * Validates E53_IA1 sensors, light, motor and the onboard button.
 * No Wi-Fi, TCP, JSON or business logic in this section.
 */

#include <stdio.h>
#include <stdint.h>
#include <unistd.h>

#include "cmsis_os2.h"
#include "ohos_init.h"
#include "smartpet_hw_check.h"

#define SP_SENSOR_STACK_SIZE   (1024 * 10)
#define SP_SENSOR_PRIO         24
#define SP_BUTTON_STACK_SIZE   (1024 * 4)
#define SP_BUTTON_PRIO         25
#define SP_SENSOR_PERIOD_US    1000000
#define SP_BUTTON_POLL_US      10000
#define SP_LIGHT_PULSE_US      500000
#define SP_MOTOR_PULSE_US      300000

static void ActuatorSelfTest(void)
{
    SpHwStatus status;
    int light_on = 0;
    int motor_on = 0;

    printf("[ACTUATOR] self-test start (light pulse 500ms, motor pulse 300ms)\r\n");

    status = sp_light_set(1);
    sp_actuator_get(&light_on, &motor_on);
    printf("[LIGHT] SET ON status=%s readback=%s\r\n", sp_hw_status_name(status),
           light_on ? "ON" : "OFF");
    usleep(SP_LIGHT_PULSE_US);
    status = sp_light_set(0);
    sp_actuator_get(&light_on, &motor_on);
    printf("[LIGHT] SET OFF status=%s readback=%s\r\n", sp_hw_status_name(status),
           light_on ? "ON" : "OFF");

    status = sp_motor_set(1);
    sp_actuator_get(&light_on, &motor_on);
    printf("[MOTOR] SET ON status=%s readback=%s\r\n", sp_hw_status_name(status),
           motor_on ? "ON" : "OFF");
    usleep(SP_MOTOR_PULSE_US);
    status = sp_motor_set(0);
    sp_actuator_get(&light_on, &motor_on);
    printf("[MOTOR] SET OFF status=%s readback=%s\r\n", sp_hw_status_name(status),
           motor_on ? "ON" : "OFF");

    printf("[ACTUATOR] self-test done, both outputs forced OFF\r\n");
}

static void PrintSensorSample(unsigned long seq, float temperature, float humidity, float lux)
{
    float t_mag;
    float rh_mag;
    float lux_mag;
    int t_sign;
    int t_int;
    int t_frac;
    int rh_int;
    int rh_frac;
    int lux_int;
    int lux_frac;

    t_sign = (temperature < 0.0f) ? -1 : 1;
    t_mag = (temperature < 0.0f) ? -temperature : temperature;
    t_int = (int)t_mag;
    t_frac = (int)((t_mag - (float)t_int) * 100.0f + 0.5f);
    if (t_frac >= 100) {
        t_int += 1;
        t_frac -= 100;
    }

    rh_int = (int)humidity;
    rh_frac = (int)((humidity - (float)rh_int) * 100.0f + 0.5f);
    if (rh_frac >= 100) {
        rh_int += 1;
        rh_frac -= 100;
    }

    lux_int = (int)lux;
    lux_frac = (int)((lux - (float)lux_int) * 10.0f + 0.5f);
    if (lux_frac >= 10) {
        lux_int += 1;
        lux_frac -= 10;
    }

    printf("[SENSOR][seq=%lu] VALID T=%s%d.%d%dC RH=%d.%d%d%%RH Lux=%d.%dx\r\n",
           seq, (t_sign < 0) ? "-" : "", t_int, t_frac / 10, t_frac % 10,
           rh_int, rh_frac / 10, rh_frac % 10, lux_int, lux_frac);
}

static void SensorTask(void)
{
    SpHwStatus init_status;
    SpHwStatus sht_status;
    SpHwStatus bh_status;
    float temperature = 0.0f;
    float humidity = 0.0f;
    float lux = 0.0f;
    unsigned long seq = 0;

    init_status = sp_hw_init();
    if (init_status != SP_HW_OK) {
        printf("[SENSOR] hardware init failed: %s\r\n", sp_hw_status_name(init_status));
    } else {
        printf("[SENSOR] hardware init OK (I2C1, GPIO9 light, GPIO11 motor)\r\n");
    }

    ActuatorSelfTest();

    for (;;) {
        init_status = sp_hw_init();
        if (init_status != SP_HW_OK) {
            seq++;
            printf("[SENSOR][seq=%lu] INIT_ERROR=%s\r\n", seq, sp_hw_status_name(init_status));
            usleep(SP_SENSOR_PERIOD_US);
            continue;
        }

        /* BH1750 first: its ~180 ms measurement wait also lets SHT30 settle. */
        bh_status = sp_bh1750_read(&lux);
        sht_status = sp_sht30_read(&temperature, &humidity);
        seq++;

        if (sht_status == SP_HW_OK && bh_status == SP_HW_OK) {
            PrintSensorSample(seq, temperature, humidity, lux);
        } else {
            printf("[SENSOR][seq=%lu] INVALID", seq);
            if (sht_status != SP_HW_OK) {
                printf(" SHT30=%s", sp_hw_status_name(sht_status));
            }
            if (bh_status != SP_HW_OK) {
                printf(" BH1750=%s", sp_hw_status_name(bh_status));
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
        status = sp_button_init();
        if (status == SP_HW_OK) {
            break;
        }
        printf("[BUTTON] init failed: %s\r\n", sp_hw_status_name(status));
        usleep(SP_SENSOR_PERIOD_US);
    }
    printf("[BUTTON] init OK (GPIO3, active low, pull-up, debounce 3x10ms)\r\n");

    for (;;) {
        event = sp_button_poll();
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
    printf("[SMARTPET] stage2 section2 hardware check started\r\n");
}

APP_FEATURE_INIT(SmartPetHwCheckEntry);
