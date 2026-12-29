/*
 * Pure C business policy for SmartPet stage 2 section 4.
 * No SDK, GPIO, I2C, UART or OS dependencies; safe for host unit tests.
 */

#include "business_logic.h"

#include <stddef.h>

static void sp_set_default_thresholds(SpBusinessThresholds *t)
{
    t->tempLowC = 10.0f;
    t->tempHighC = 30.0f;
    t->tempHysteresisC = 1.0f;
    t->humidityLowPct = 25.0f;
    t->humidityHighPct = 70.0f;
    t->humidityHysteresisPct = 5.0f;
    t->lightOnBelowLux = 150.0f;
    t->lightOffAboveLux = 300.0f;
}

const char *sp_business_mode_name(SpBusinessMode mode)
{
    return (mode == SP_MODE_MANUAL) ? "MANUAL" : "AUTO";
}

const char *sp_business_reason_name(SpBusinessReason reason)
{
    switch (reason) {
        case SP_REASON_AUTO_LIGHT_ON_LOW_LUX: return "AUTO_LOW_LUX";
        case SP_REASON_AUTO_LIGHT_OFF_RECOVERED: return "AUTO_LIGHT_RECOVERED";
        case SP_REASON_AUTO_MOTOR_ON_ENV_HIGH: return "AUTO_ENV_HIGH";
        case SP_REASON_AUTO_MOTOR_OFF_RECOVERED: return "AUTO_MOTOR_RECOVERED";
        case SP_REASON_KEY_LONG_TOGGLE_LIGHT: return "KEY_LONG_TOGGLE";
        case SP_REASON_REMOTE_COMMAND: return "REMOTE_COMMAND";
        case SP_REASON_NONE:
        default: return "NONE";
    }
}

int sp_business_validate_thresholds(const SpBusinessThresholds *t)
{
    if (t == NULL) {
        return 0;
    }
    /* The range checks also reject NaN and infinities. */
    if (!(t->tempLowC >= -40.0f && t->tempLowC <= 80.0f)
        || !(t->tempHighC >= -40.0f && t->tempHighC <= 80.0f)
        || !(t->tempLowC < t->tempHighC)) {
        return 0;
    }
    if (!(t->tempHysteresisC >= 0.0f
          && t->tempHysteresisC < t->tempHighC - t->tempLowC)) {
        return 0;
    }
    if (!(t->humidityLowPct >= 0.0f && t->humidityLowPct <= 100.0f)
        || !(t->humidityHighPct >= 0.0f && t->humidityHighPct <= 100.0f)
        || !(t->humidityLowPct < t->humidityHighPct)) {
        return 0;
    }
    if (!(t->humidityHysteresisPct >= 0.0f
          && t->humidityHysteresisPct < t->humidityHighPct - t->humidityLowPct)) {
        return 0;
    }
    if (!(t->lightOnBelowLux >= 0.0f && t->lightOnBelowLux <= 200000.0f)
        || !(t->lightOffAboveLux >= 0.0f && t->lightOffAboveLux <= 200000.0f)
        || !(t->lightOnBelowLux < t->lightOffAboveLux)
        || !(t->lightOffAboveLux - t->lightOnBelowLux >= 1.0f)) {
        return 0;
    }
    return 1;
}

void sp_business_init(SpBusinessState *state)
{
    if (state == NULL) {
        return;
    }
    state->mode = SP_MODE_AUTO;
    sp_set_default_thresholds(&state->thresholds);
    state->lightOn = 0;
    state->motorOn = 0;
    state->lightTargetOn = 0;
    state->motorTargetOn = 0;
    state->sht30Fault = 0;
    state->bh1750Fault = 0;
    state->sht30Status = SP_HW_OK;
    state->bh1750Status = SP_HW_OK;
    state->lightStatus = SP_HW_OK;
    state->motorStatus = SP_HW_OK;
}

static void sp_update_sensor_faults(SpBusinessState *state, const SpBusinessSample *sample,
                                    SpBusinessDecision *decision)
{
    if (sample->sht30Valid) {
        state->sht30Status = SP_HW_OK;
        if (state->sht30Fault) {
            state->sht30Fault = 0;
            decision->sht30FaultRecovered = 1;
        }
    } else {
        state->sht30Status = (sample->sht30Status == SP_HW_OK)
            ? SP_HW_ERR_SHT30_COMM : sample->sht30Status;
        if (!state->sht30Fault) {
            state->sht30Fault = 1;
            decision->sht30FaultEntered = 1;
        }
    }

    if (sample->bh1750Valid) {
        state->bh1750Status = SP_HW_OK;
        if (state->bh1750Fault) {
            state->bh1750Fault = 0;
            decision->bh1750FaultRecovered = 1;
        }
    } else {
        state->bh1750Status = (sample->bh1750Status == SP_HW_OK)
            ? SP_HW_ERR_BH1750_COMM : sample->bh1750Status;
        if (!state->bh1750Fault) {
            state->bh1750Fault = 1;
            decision->bh1750FaultEntered = 1;
        }
    }
}

static void sp_evaluate_light(SpBusinessState *state, const SpBusinessSample *sample,
                              SpBusinessDecision *decision)
{
    int target;

    if (!sample->bh1750Valid) {
        /* Invalid light data must not drive the light. */
        state->lightTargetOn = state->lightOn;
        return;
    }

    target = state->lightOn;
    if (!state->lightOn && sample->lightLux < state->thresholds.lightOnBelowLux) {
        target = 1;
        decision->lightReason = SP_REASON_AUTO_LIGHT_ON_LOW_LUX;
    } else if (state->lightOn && sample->lightLux >= state->thresholds.lightOffAboveLux) {
        target = 0;
        decision->lightReason = SP_REASON_AUTO_LIGHT_OFF_RECOVERED;
    }

    state->lightTargetOn = target;
    if (target != state->lightOn) {
        decision->lightRequested = 1;
        decision->lightTargetOn = target;
    }
}

static void sp_evaluate_motor(SpBusinessState *state, const SpBusinessSample *sample,
                              SpBusinessDecision *decision)
{
    int target;
    int trigger;
    int recovered;
    float tempRecover;
    float humRecover;

    if (!sample->sht30Valid) {
        /* Temperature/humidity faults must not drive the motor. */
        state->motorTargetOn = state->motorOn;
        return;
    }

    tempRecover = state->thresholds.tempHighC - state->thresholds.tempHysteresisC;
    humRecover = state->thresholds.humidityHighPct - state->thresholds.humidityHysteresisPct;
    trigger = (sample->temperatureC > state->thresholds.tempHighC)
        || (sample->humidityPct > state->thresholds.humidityHighPct);
    recovered = (sample->temperatureC <= tempRecover) && (sample->humidityPct <= humRecover);

    target = state->motorOn;
    if (!state->motorOn && trigger) {
        target = 1;
        decision->motorReason = SP_REASON_AUTO_MOTOR_ON_ENV_HIGH;
    } else if (state->motorOn && recovered) {
        target = 0;
        decision->motorReason = SP_REASON_AUTO_MOTOR_OFF_RECOVERED;
    }

    state->motorTargetOn = target;
    if (target != state->motorOn) {
        decision->motorRequested = 1;
        decision->motorTargetOn = target;
    }
}

void sp_business_evaluate_sample(SpBusinessState *state, const SpBusinessSample *sample,
                                 SpBusinessDecision *decision)
{
    if (decision != NULL) {
        decision->lightRequested = 0;
        decision->lightTargetOn = 0;
        decision->lightReason = SP_REASON_NONE;
        decision->motorRequested = 0;
        decision->motorTargetOn = 0;
        decision->motorReason = SP_REASON_NONE;
        decision->sht30FaultEntered = 0;
        decision->sht30FaultRecovered = 0;
        decision->bh1750FaultEntered = 0;
        decision->bh1750FaultRecovered = 0;
    }
    if (state == NULL || sample == NULL || decision == NULL) {
        return;
    }

    sp_update_sensor_faults(state, sample, decision);

    if (state->mode != SP_MODE_AUTO) {
        /* Manual mode: automatic policy must not overwrite operator state. */
        return;
    }

    sp_evaluate_light(state, sample, decision);
    sp_evaluate_motor(state, sample, decision);
}

void sp_business_handle_short_press(SpBusinessState *state, SpBusinessKeyResult *result)
{
    SpBusinessMode previous;

    if (result != NULL) {
        result->modeChanged = 0;
        result->previousMode = SP_MODE_AUTO;
        result->mode = SP_MODE_AUTO;
        result->lightRequested = 0;
        result->lightTargetOn = 0;
    }
    if (state == NULL) {
        return;
    }

    previous = state->mode;
    state->mode = (previous == SP_MODE_AUTO) ? SP_MODE_MANUAL : SP_MODE_AUTO;
    state->lightTargetOn = state->lightOn;
    state->motorTargetOn = state->motorOn;

    if (result != NULL) {
        result->modeChanged = (state->mode != previous);
        result->previousMode = previous;
        result->mode = state->mode;
        result->lightTargetOn = state->lightTargetOn;
    }
}

void sp_business_handle_long_press(SpBusinessState *state, SpBusinessKeyResult *result)
{
    SpBusinessMode previous;
    int target;

    if (result != NULL) {
        result->modeChanged = 0;
        result->previousMode = SP_MODE_MANUAL;
        result->mode = SP_MODE_MANUAL;
        result->lightRequested = 0;
        result->lightTargetOn = 0;
    }
    if (state == NULL) {
        return;
    }

    previous = state->mode;
    state->mode = SP_MODE_MANUAL;
    state->motorTargetOn = state->motorOn;
    target = state->lightOn ? 0 : 1;
    state->lightTargetOn = target;

    if (result != NULL) {
        result->modeChanged = (previous != SP_MODE_MANUAL);
        result->previousMode = previous;
        result->mode = state->mode;
        result->lightRequested = 1;
        result->lightTargetOn = target;
    }
}

void sp_business_commit_light(SpBusinessState *state, int targetOn, SpHwStatus status)
{
    if (state == NULL) {
        return;
    }
    state->lightStatus = status;
    state->lightTargetOn = targetOn ? 1 : 0;
    if (status == SP_HW_OK) {
        state->lightOn = targetOn ? 1 : 0;
    }
}

void sp_business_commit_motor(SpBusinessState *state, int targetOn, SpHwStatus status)
{
    if (state == NULL) {
        return;
    }
    state->motorStatus = status;
    state->motorTargetOn = targetOn ? 1 : 0;
    if (status == SP_HW_OK) {
        state->motorOn = targetOn ? 1 : 0;
    }
}
