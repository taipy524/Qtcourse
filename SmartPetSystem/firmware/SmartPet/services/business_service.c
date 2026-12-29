/*
 * Business service layer: sampling, button events, policy execution,
 * actuator control, thread-safe snapshots/events and remote commands.
 */

#include "business_service.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "business_logic.h"
#include "cmsis_os2.h"
#include "device_service.h"

#define SP_BUSINESS_EVENT_CAPACITY 16

static osMutexId_t g_businessMutex = NULL;
static SpBusinessState g_businessState;
static unsigned long g_sampleSeq = 0;
static unsigned long g_keySeq = 0;
static SpEnvironmentSample g_lastRawSample;
static int g_lastShtOk = 0;
static int g_lastBhOk = 0;
static int g_lastSampleStored = 0;
static SpBusinessEvent g_eventQueue[SP_BUSINESS_EVENT_CAPACITY];
static int g_eventHead = 0;
static int g_eventCount = 0;
static volatile int g_ready = 0;

static int sp_business_lock(void)
{
    if (g_businessMutex == NULL) {
        return 0;
    }
    return osMutexAcquire(g_businessMutex, osWaitForever) == osOK;
}

static void sp_business_unlock(void)
{
    if (g_businessMutex != NULL && osMutexRelease(g_businessMutex) != osOK) {
        printf("[BUSINESS][ERROR] mutex release failed\r\n");
    }
}

static void sp_business_push_event_locked(const SpBusinessEvent *event)
{
    int tail;

    if (event == NULL || g_eventCount >= SP_BUSINESS_EVENT_CAPACITY) {
        return;
    }
    tail = (g_eventHead + g_eventCount) % SP_BUSINESS_EVENT_CAPACITY;
    g_eventQueue[tail] = *event;
    g_eventCount++;
}

static SpBusinessEvent sp_business_event_from_state_locked(SpBusinessEventType type)
{
    SpBusinessEvent event;

    memset(&event, 0, sizeof(event));
    event.type = type;
    event.mode = g_businessState.mode;
    event.lightOn = g_businessState.lightOn;
    event.motorOn = g_businessState.motorOn;
    return event;
}

static void sp_print_temp_humidity(float temperature, float humidity)
{
    float tMag;
    int tSign;
    int tInt;
    int tFrac;
    int rhInt;
    int rhFrac;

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

    printf("T=%s%d.%d%dC RH=%d.%d%d%%RH", (tSign < 0) ? "-" : "",
           tInt, tFrac / 10, tFrac % 10,
           rhInt, rhFrac / 10, rhFrac % 10);
}

static void sp_print_lux(float lux)
{
    int luxInt = (int)lux;
    int luxFrac = (int)((lux - (float)luxInt) * 10.0f + 0.5f);

    if (luxFrac >= 10) {
        luxInt += 1;
        luxFrac -= 10;
    }
    printf("Lux=%d.%dx", luxInt, luxFrac);
}

static void sp_log_sensor_sample(unsigned long seq, const SpDeviceState *device,
                                 const SpEnvironmentSample *raw, int shtOk, int bhOk)
{
    if (shtOk && bhOk) {
        printf("[SENSOR][seq=%lu] VALID ", seq);
        sp_print_temp_humidity(raw->temperatureC, raw->humidityPct);
        printf(" ");
        sp_print_lux(raw->lightLux);
        printf("\r\n");
        return;
    }

    printf("[SENSOR][seq=%lu] %s", seq, (shtOk || bhOk) ? "PARTIAL" : "INVALID");
    if (shtOk) {
        printf(" ");
        sp_print_temp_humidity(raw->temperatureC, raw->humidityPct);
    } else {
        printf(" SHT30=%s", sp_hw_status_name(device->sht30Status));
    }
    if (bhOk) {
        printf(" ");
        sp_print_lux(raw->lightLux);
    } else {
        printf(" BH1750=%s", sp_hw_status_name(device->bh1750Status));
    }
    printf("\r\n");
}

static SpHwStatus sp_apply_light(int targetOn, SpBusinessReason reason)
{
    SpHwStatus status = sp_device_set_light(targetOn);

    sp_business_commit_light(&g_businessState, targetOn, status);
    if (status == SP_HW_OK) {
        printf("[CTRL] LIGHT %s status=OK reason=%s\r\n",
               targetOn ? "ON" : "OFF", sp_business_reason_name(reason));
    } else {
        printf("[CTRL][ERROR] LIGHT target=%s status=%s reason=%s\r\n",
               targetOn ? "ON" : "OFF", sp_hw_status_name(status),
               sp_business_reason_name(reason));
    }
    return status;
}

static SpHwStatus sp_apply_motor(int targetOn, SpBusinessReason reason)
{
    SpHwStatus status = sp_device_set_motor(targetOn);

    sp_business_commit_motor(&g_businessState, targetOn, status);
    if (status == SP_HW_OK) {
        printf("[CTRL] MOTOR %s status=OK reason=%s\r\n",
               targetOn ? "ON" : "OFF", sp_business_reason_name(reason));
    } else {
        printf("[CTRL][ERROR] MOTOR target=%s status=%s reason=%s\r\n",
               targetOn ? "ON" : "OFF", sp_hw_status_name(status),
               sp_business_reason_name(reason));
    }
    return status;
}

SpHwStatus sp_business_service_init(void)
{
    if (g_businessMutex != NULL) {
        return SP_HW_OK;
    }

    sp_business_init(&g_businessState);
    g_sampleSeq = 0;
    g_keySeq = 0;
    memset(&g_lastRawSample, 0, sizeof(g_lastRawSample));
    g_lastShtOk = 0;
    g_lastBhOk = 0;
    g_lastSampleStored = 0;
    g_eventHead = 0;
    g_eventCount = 0;
    g_ready = 0;
    g_businessMutex = osMutexNew(NULL);
    if (g_businessMutex == NULL) {
        return SP_HW_ERR_INIT_SYNC;
    }
    return SP_HW_OK;
}

void sp_business_service_sample(void)
{
    SpEnvironmentSample raw = { 0.0f, 0.0f, 0.0f };
    SpBusinessSample sample = { 0 };
    SpBusinessDecision decision;
    const SpDeviceState *device;
    SpBusinessEvent event;
    SpHwStatus status;
    int shtOk;
    int bhOk;

    if (!sp_business_lock()) {
        return;
    }

    device = sp_device_state();
    if (device == NULL || !device->initialized) {
        printf("[BUSINESS][ERROR] sample skipped: hardware not initialized\r\n");
        sp_business_unlock();
        return;
    }

    (void)sp_device_read_sample(&raw);
    shtOk = (device->sht30Status == SP_HW_OK) ? 1 : 0;
    bhOk = (device->bh1750Status == SP_HW_OK) ? 1 : 0;

    sample.sht30Valid = shtOk;
    sample.bh1750Valid = bhOk;
    sample.sht30Status = device->sht30Status;
    sample.bh1750Status = device->bh1750Status;
    if (shtOk) {
        sample.temperatureC = raw.temperatureC;
        sample.humidityPct = raw.humidityPct;
    }
    if (bhOk) {
        sample.lightLux = raw.lightLux;
    }

    g_sampleSeq++;
    g_lastRawSample = raw;
    g_lastShtOk = shtOk;
    g_lastBhOk = bhOk;
    g_lastSampleStored = 1;
    sp_log_sensor_sample(g_sampleSeq, device, &raw, shtOk, bhOk);

    sp_business_evaluate_sample(&g_businessState, &sample, &decision);

    if (decision.sht30FaultEntered) {
        printf("[FAULT][SENSOR] SHT30=%s\r\n", sp_hw_status_name(g_businessState.sht30Status));
        event = sp_business_event_from_state_locked(SP_BUSINESS_EVENT_SENSOR_FAULT);
        event.sensor = 0;
        sp_business_push_event_locked(&event);
    }
    if (decision.sht30FaultRecovered) {
        printf("[RECOVER][SENSOR] SHT30\r\n");
        event = sp_business_event_from_state_locked(SP_BUSINESS_EVENT_SENSOR_RECOVERED);
        event.sensor = 0;
        sp_business_push_event_locked(&event);
    }
    if (decision.bh1750FaultEntered) {
        printf("[FAULT][SENSOR] BH1750=%s\r\n", sp_hw_status_name(g_businessState.bh1750Status));
        event = sp_business_event_from_state_locked(SP_BUSINESS_EVENT_SENSOR_FAULT);
        event.sensor = 1;
        sp_business_push_event_locked(&event);
    }
    if (decision.bh1750FaultRecovered) {
        printf("[RECOVER][SENSOR] BH1750\r\n");
        event = sp_business_event_from_state_locked(SP_BUSINESS_EVENT_SENSOR_RECOVERED);
        event.sensor = 1;
        sp_business_push_event_locked(&event);
    }

    if (decision.lightRequested) {
        status = sp_apply_light(decision.lightTargetOn, decision.lightReason);
        if (status == SP_HW_OK) {
            event = sp_business_event_from_state_locked(
                decision.lightTargetOn ? SP_BUSINESS_EVENT_AUTO_LIGHT_ON
                                       : SP_BUSINESS_EVENT_AUTO_LIGHT_OFF);
            sp_business_push_event_locked(&event);
        }
    }
    if (decision.motorRequested) {
        status = sp_apply_motor(decision.motorTargetOn, decision.motorReason);
        if (status == SP_HW_OK) {
            event = sp_business_event_from_state_locked(
                decision.motorTargetOn ? SP_BUSINESS_EVENT_AUTO_MOTOR_ON
                                       : SP_BUSINESS_EVENT_AUTO_MOTOR_OFF);
            sp_business_push_event_locked(&event);
        }
    }

    sp_business_unlock();
}

void sp_business_service_sync_outputs(void)
{
    const SpDeviceState *device;

    if (!sp_business_lock()) {
        return;
    }
    device = sp_device_state();
    if (device != NULL) {
        g_businessState.lightOn = device->lightOn ? 1 : 0;
        g_businessState.motorOn = device->motorOn ? 1 : 0;
        g_businessState.lightTargetOn = g_businessState.lightOn;
        g_businessState.motorTargetOn = g_businessState.motorOn;
        g_businessState.lightStatus = device->lightStatus;
        g_businessState.motorStatus = device->motorStatus;
    }
    sp_business_unlock();
}

void sp_business_service_key(SpButtonEvent event)
{
    SpBusinessKeyResult result;
    SpBusinessEvent outEvent;
    SpHwStatus status = SP_HW_OK;

    if (event == SP_BUTTON_NONE || !sp_business_lock()) {
        return;
    }

    if (event == SP_BUTTON_SHORT) {
        g_keySeq++;
        sp_business_handle_short_press(&g_businessState, &result);
        printf("[KEY][seq=%lu] SHORT_PRESS mode=%s->%s\r\n", g_keySeq,
               sp_business_mode_name(result.previousMode),
               sp_business_mode_name(result.mode));
        outEvent = sp_business_event_from_state_locked(SP_BUSINESS_EVENT_KEY_SHORT);
        sp_business_push_event_locked(&outEvent);
    } else if (event == SP_BUTTON_LONG) {
        g_keySeq++;
        sp_business_handle_long_press(&g_businessState, &result);
        printf("[KEY][seq=%lu] LONG_PRESS mode=%s->%s light_request=%s\r\n", g_keySeq,
               sp_business_mode_name(result.previousMode),
               sp_business_mode_name(result.mode),
               result.lightTargetOn ? "ON" : "OFF");
        if (result.lightRequested) {
            status = sp_apply_light(result.lightTargetOn, SP_REASON_KEY_LONG_TOGGLE_LIGHT);
        }
        outEvent = sp_business_event_from_state_locked(SP_BUSINESS_EVENT_KEY_LONG);
        outEvent.lightRequested = result.lightRequested;
        outEvent.lightRequestOk = (status == SP_HW_OK) ? 1 : 0;
        sp_business_push_event_locked(&outEvent);
    }

    sp_business_unlock();
}

void sp_business_service_mark_ready(void)
{
    g_ready = 1;
}

int sp_business_service_is_ready(void)
{
    return g_ready ? 1 : 0;
}

void sp_business_service_snapshot(SpBusinessSnapshot *out)
{
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    if (!sp_business_lock()) {
        return;
    }
    out->mode = g_businessState.mode;
    out->thresholds = g_businessState.thresholds;
    out->lightOn = g_businessState.lightOn;
    out->motorOn = g_businessState.motorOn;
    out->sht30Fault = g_businessState.sht30Fault;
    out->bh1750Fault = g_businessState.bh1750Fault;
    out->sampleSeq = (uint32_t)g_sampleSeq;
    out->sampleValid = (g_lastSampleStored && g_lastShtOk && g_lastBhOk) ? 1 : 0;
    if (g_lastShtOk) {
        out->temperatureC = g_lastRawSample.temperatureC;
        out->humidityPct = g_lastRawSample.humidityPct;
    }
    if (g_lastBhOk) {
        out->lightLux = g_lastRawSample.lightLux;
    }
    sp_business_unlock();
}

int sp_business_service_pop_event(SpBusinessEvent *out)
{
    if (out == NULL || !sp_business_lock()) {
        return 0;
    }
    if (g_eventCount <= 0) {
        sp_business_unlock();
        return 0;
    }
    *out = g_eventQueue[g_eventHead];
    g_eventHead = (g_eventHead + 1) % SP_BUSINESS_EVENT_CAPACITY;
    g_eventCount--;
    sp_business_unlock();
    return 1;
}

void sp_business_service_clear_events(void)
{
    if (!sp_business_lock()) {
        return;
    }
    g_eventHead = 0;
    g_eventCount = 0;
    sp_business_unlock();
}

SpBusinessCommandResult sp_business_service_set_mode(SpBusinessMode mode)
{
    if (mode != SP_MODE_AUTO && mode != SP_MODE_MANUAL) {
        return SP_BUSINESS_CMD_INVALID_PARAMS;
    }
    if (!sp_business_lock()) {
        return SP_BUSINESS_CMD_INVALID_STATE;
    }
    g_businessState.mode = mode;
    g_businessState.lightTargetOn = g_businessState.lightOn;
    g_businessState.motorTargetOn = g_businessState.motorOn;
    printf("[BUSINESS] REMOTE SET_MODE mode=%s\r\n", sp_business_mode_name(mode));
    sp_business_unlock();
    return SP_BUSINESS_CMD_OK;
}

SpBusinessCommandResult sp_business_service_set_light(int on)
{
    SpHwStatus status;

    if (!sp_business_lock()) {
        return SP_BUSINESS_CMD_INVALID_STATE;
    }
    if (g_businessState.mode != SP_MODE_MANUAL) {
        sp_business_unlock();
        return SP_BUSINESS_CMD_MODE_CONFLICT;
    }
    status = sp_apply_light(on ? 1 : 0, SP_REASON_REMOTE_COMMAND);
    sp_business_unlock();
    return (status == SP_HW_OK) ? SP_BUSINESS_CMD_OK : SP_BUSINESS_CMD_HARDWARE_ERROR;
}

SpBusinessCommandResult sp_business_service_set_motor(int on)
{
    SpHwStatus status;

    if (!sp_business_lock()) {
        return SP_BUSINESS_CMD_INVALID_STATE;
    }
    if (g_businessState.mode != SP_MODE_MANUAL) {
        sp_business_unlock();
        return SP_BUSINESS_CMD_MODE_CONFLICT;
    }
    status = sp_apply_motor(on ? 1 : 0, SP_REASON_REMOTE_COMMAND);
    sp_business_unlock();
    return (status == SP_HW_OK) ? SP_BUSINESS_CMD_OK : SP_BUSINESS_CMD_HARDWARE_ERROR;
}

SpBusinessCommandResult sp_business_service_set_thresholds(const SpBusinessThresholds *thresholds)
{
    if (thresholds == NULL || !sp_business_validate_thresholds(thresholds)) {
        return SP_BUSINESS_CMD_INVALID_PARAMS;
    }
    if (!sp_business_lock()) {
        return SP_BUSINESS_CMD_INVALID_STATE;
    }
    g_businessState.thresholds = *thresholds;
    printf("[BUSINESS] REMOTE SET_THRESHOLDS applied\r\n");
    sp_business_unlock();
    return SP_BUSINESS_CMD_OK;
}
