/*
 * Host unit tests for pure C business policy (no SDK/hardware dependencies).
 * Build and run with scripts/test_smartpet_business.ps1.
 */

#include "business_logic.h"

#include <stdio.h>

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond) do { \
    g_checks++; \
    if (!(cond)) { \
        g_failures++; \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

static SpBusinessSample make_sample(int shtValid, int bhValid, float temperature,
                                    float humidity, float lux)
{
    SpBusinessSample sample;

    sample.sht30Valid = shtValid;
    sample.bh1750Valid = bhValid;
    sample.sht30Status = shtValid ? SP_HW_OK : SP_HW_ERR_SHT30_COMM;
    sample.bh1750Status = bhValid ? SP_HW_OK : SP_HW_ERR_BH1750_COMM;
    sample.temperatureC = temperature;
    sample.humidityPct = humidity;
    sample.lightLux = lux;
    return sample;
}

static void assert_no_request(const SpBusinessDecision *decision)
{
    CHECK(!decision->lightRequested);
    CHECK(!decision->motorRequested);
    CHECK(decision->sht30FaultEntered == 0);
    CHECK(decision->sht30FaultRecovered == 0);
    CHECK(decision->bh1750FaultEntered == 0);
    CHECK(decision->bh1750FaultRecovered == 0);
}

static void test_defaults(void)
{
    SpBusinessState state;

    sp_business_init(&state);
    CHECK(state.mode == SP_MODE_AUTO);
    CHECK(state.thresholds.tempLowC == 10.0f);
    CHECK(state.thresholds.tempHighC == 30.0f);
    CHECK(state.thresholds.tempHysteresisC == 1.0f);
    CHECK(state.thresholds.humidityLowPct == 25.0f);
    CHECK(state.thresholds.humidityHighPct == 70.0f);
    CHECK(state.thresholds.humidityHysteresisPct == 5.0f);
    CHECK(state.thresholds.lightOnBelowLux == 150.0f);
    CHECK(state.thresholds.lightOffAboveLux == 300.0f);
    CHECK(state.lightOn == 0 && state.motorOn == 0);
    CHECK(state.lightTargetOn == 0 && state.motorTargetOn == 0);
    CHECK(state.lightStatus == SP_HW_OK && state.motorStatus == SP_HW_OK);
    CHECK(state.sht30Fault == 0 && state.bh1750Fault == 0);
}

static void test_light_thresholds_and_hysteresis(void)
{
    SpBusinessState state;
    SpBusinessDecision decision;
    SpBusinessSample sample;

    sp_business_init(&state);

    /* OFF -> ON strictly below 150 lx. */
    sample = make_sample(1, 1, 25.0f, 50.0f, 149.9f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.lightRequested == 1);
    CHECK(decision.lightTargetOn == 1);
    CHECK(decision.lightReason == SP_REASON_AUTO_LIGHT_ON_LOW_LUX);
    CHECK(decision.motorRequested == 0);
    CHECK(state.lightOn == 0);      /* confirmed state not changed yet */
    CHECK(state.lightTargetOn == 1); /* target distinguished from confirmed */
    sp_business_commit_light(&state, decision.lightTargetOn, SP_HW_OK);
    CHECK(state.lightOn == 1);
    CHECK(state.lightStatus == SP_HW_OK);

    /* In the 150..299.9 lx band, keep current state. */
    sample = make_sample(1, 1, 25.0f, 50.0f, 150.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    assert_no_request(&decision);
    CHECK(state.lightOn == 1 && state.lightTargetOn == 1);

    sample = make_sample(1, 1, 25.0f, 50.0f, 299.9f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    assert_no_request(&decision);
    CHECK(state.lightOn == 1);

    /* ON -> OFF at 300 lx or above. */
    sample = make_sample(1, 1, 25.0f, 50.0f, 300.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.lightRequested == 1);
    CHECK(decision.lightTargetOn == 0);
    CHECK(decision.lightReason == SP_REASON_AUTO_LIGHT_OFF_RECOVERED);
    CHECK(decision.motorRequested == 0);
    CHECK(state.lightOn == 1 && state.lightTargetOn == 0);
    sp_business_commit_light(&state, decision.lightTargetOn, SP_HW_OK);
    CHECK(state.lightOn == 0);

    /* OFF stays OFF at 150 lx and above. */
    sample = make_sample(1, 1, 25.0f, 50.0f, 150.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    assert_no_request(&decision);
    CHECK(state.lightOn == 0);

    /* Strict boundary: 149.99 lx triggers ON. */
    sample = make_sample(1, 1, 25.0f, 50.0f, 149.99f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.lightRequested == 1);
    CHECK(decision.lightTargetOn == 1);
}

static void test_motor_thresholds_and_recovery(void)
{
    SpBusinessState state;
    SpBusinessDecision decision;
    SpBusinessSample sample;

    sp_business_init(&state);

    /* Trigger requires strictly >30 C or >70 %RH. */
    sample = make_sample(1, 1, 30.0f, 70.0f, 500.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    assert_no_request(&decision);

    sample = make_sample(1, 1, 30.01f, 50.0f, 500.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.motorRequested == 1);
    CHECK(decision.motorTargetOn == 1);
    CHECK(decision.motorReason == SP_REASON_AUTO_MOTOR_ON_ENV_HIGH);
    CHECK(decision.lightRequested == 0);
    CHECK(state.motorOn == 0 && state.motorTargetOn == 1);
    sp_business_commit_motor(&state, decision.motorTargetOn, SP_HW_OK);
    CHECK(state.motorOn == 1);

    /* In the hysteresis band (29..30 C or 65..70 %RH), keep ON. */
    sample = make_sample(1, 1, 29.1f, 60.0f, 500.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    assert_no_request(&decision);
    CHECK(state.motorOn == 1);

    sample = make_sample(1, 1, 25.0f, 65.1f, 500.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    assert_no_request(&decision);
    CHECK(state.motorOn == 1);

    sample = make_sample(1, 1, 30.0f, 70.0f, 500.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    assert_no_request(&decision);
    CHECK(state.motorOn == 1);

    /* OFF only when both <=29 C and <=65 %RH. */
    sample = make_sample(1, 1, 29.0f, 65.0f, 500.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.motorRequested == 1);
    CHECK(decision.motorTargetOn == 0);
    CHECK(decision.motorReason == SP_REASON_AUTO_MOTOR_OFF_RECOVERED);
    CHECK(state.motorOn == 1 && state.motorTargetOn == 0);
    sp_business_commit_motor(&state, decision.motorTargetOn, SP_HW_OK);
    CHECK(state.motorOn == 0);

    /* Existing stage-one policy has no low-temp/low-humidity motor control. */
    sample = make_sample(1, 1, 5.0f, 10.0f, 500.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    assert_no_request(&decision);
    CHECK(state.motorOn == 0);

    /* Humidity alone can trigger the motor. */
    sample = make_sample(1, 1, 25.0f, 70.01f, 500.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.motorRequested == 1);
    CHECK(decision.motorTargetOn == 1);
    CHECK(decision.motorReason == SP_REASON_AUTO_MOTOR_ON_ENV_HIGH);
}

static void test_mode_short_press_and_manual_override_protection(void)
{
    SpBusinessState state;
    SpBusinessKeyResult key;
    SpBusinessDecision decision;
    SpBusinessSample sample;

    sp_business_init(&state);

    sp_business_handle_short_press(&state, &key);
    CHECK(key.modeChanged == 1);
    CHECK(key.previousMode == SP_MODE_AUTO);
    CHECK(key.mode == SP_MODE_MANUAL);
    CHECK(state.mode == SP_MODE_MANUAL);
    CHECK(key.lightRequested == 0);

    /* Manual mode must not be overwritten by extreme auto conditions. */
    sample = make_sample(1, 1, 40.0f, 90.0f, 20.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    assert_no_request(&decision);
    CHECK(state.lightOn == 0 && state.motorOn == 0);
    CHECK(state.lightTargetOn == 0 && state.motorTargetOn == 0);

    /* Short press switches back to AUTO; next valid sample re-evaluates. */
    sp_business_handle_short_press(&state, &key);
    CHECK(key.modeChanged == 1);
    CHECK(key.previousMode == SP_MODE_MANUAL);
    CHECK(key.mode == SP_MODE_AUTO);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.lightRequested == 1 && decision.lightTargetOn == 1);
    CHECK(decision.motorRequested == 1 && decision.motorTargetOn == 1);
    sp_business_commit_light(&state, decision.lightTargetOn, SP_HW_OK);
    sp_business_commit_motor(&state, decision.motorTargetOn, SP_HW_OK);
    CHECK(state.lightOn == 1 && state.motorOn == 1);

    /* Manual mode protects ON outputs from auto recovery rules. */
    sp_business_handle_short_press(&state, &key);
    CHECK(state.mode == SP_MODE_MANUAL);
    sample = make_sample(1, 1, 20.0f, 40.0f, 600.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    assert_no_request(&decision);
    CHECK(state.lightOn == 1 && state.motorOn == 1);

    /* Return to AUTO: the next sample may turn both outputs OFF. */
    sp_business_handle_short_press(&state, &key);
    CHECK(state.mode == SP_MODE_AUTO);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.lightRequested == 1 && decision.lightTargetOn == 0);
    CHECK(decision.motorRequested == 1 && decision.motorTargetOn == 0);
}

static void test_long_press_manual_and_light_toggle(void)
{
    SpBusinessState state;
    SpBusinessKeyResult key;
    SpBusinessDecision decision;
    SpBusinessSample sample;

    sp_business_init(&state);

    /* Long press from AUTO enters MANUAL and toggles light OFF -> ON. */
    sp_business_handle_long_press(&state, &key);
    CHECK(key.modeChanged == 1);
    CHECK(key.previousMode == SP_MODE_AUTO);
    CHECK(key.mode == SP_MODE_MANUAL);
    CHECK(key.lightRequested == 1);
    CHECK(key.lightTargetOn == 1);
    CHECK(state.lightOn == 0);
    sp_business_commit_light(&state, key.lightTargetOn, SP_HW_OK);
    CHECK(state.lightOn == 1);

    /* Manual policy does not override the manually toggled light. */
    sample = make_sample(1, 1, 25.0f, 50.0f, 600.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    assert_no_request(&decision);
    CHECK(state.lightOn == 1);

    /* Long press while already MANUAL keeps MANUAL and toggles ON -> OFF. */
    sp_business_handle_long_press(&state, &key);
    CHECK(key.modeChanged == 0);
    CHECK(key.previousMode == SP_MODE_MANUAL);
    CHECK(key.mode == SP_MODE_MANUAL);
    CHECK(key.lightRequested == 1);
    CHECK(key.lightTargetOn == 0);
    sp_business_commit_light(&state, key.lightTargetOn, SP_HW_OK);
    CHECK(state.lightOn == 0);
}

static void test_single_sensor_fault_independence_and_recovery(void)
{
    SpBusinessState state;
    SpBusinessDecision decision;
    SpBusinessSample sample;

    sp_business_init(&state);

    /* SHT30 fails; BH1750 remains valid and controls the light. */
    sample = make_sample(0, 1, 25.0f, 50.0f, 50.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.sht30FaultEntered == 1);
    CHECK(decision.sht30FaultRecovered == 0);
    CHECK(decision.bh1750FaultEntered == 0);
    CHECK(decision.lightRequested == 1 && decision.lightTargetOn == 1);
    CHECK(decision.motorRequested == 0);
    CHECK(state.sht30Fault == 1 && state.bh1750Fault == 0);
    sp_business_commit_light(&state, decision.lightTargetOn, SP_HW_OK);
    CHECK(state.lightOn == 1);

    /* Repeated SHT30 fault logs only once; BH1750 still turns light OFF. */
    sample = make_sample(0, 1, 25.0f, 50.0f, 500.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.sht30FaultEntered == 0);
    CHECK(decision.bh1750FaultEntered == 0);
    CHECK(decision.lightRequested == 1 && decision.lightTargetOn == 0);
    CHECK(decision.motorRequested == 0);
    sp_business_commit_light(&state, decision.lightTargetOn, SP_HW_OK);
    CHECK(state.lightOn == 0);

    /* SHT30 recovers while BH1750 fails; motor can be controlled. */
    sample = make_sample(1, 0, 40.0f, 80.0f, 500.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.sht30FaultRecovered == 1);
    CHECK(decision.bh1750FaultEntered == 1);
    CHECK(decision.bh1750FaultRecovered == 0);
    CHECK(decision.motorRequested == 1 && decision.motorTargetOn == 1);
    CHECK(decision.lightRequested == 0);
    CHECK(state.sht30Fault == 0 && state.bh1750Fault == 1);
    CHECK(state.lightOn == 0 && state.lightTargetOn == 0);
    sp_business_commit_motor(&state, decision.motorTargetOn, SP_HW_OK);
    CHECK(state.motorOn == 1);

    /* BH1750 recovers; next valid sample re-evaluates both outputs. */
    sample = make_sample(1, 1, 25.0f, 50.0f, 100.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.sht30FaultRecovered == 0);
    CHECK(decision.sht30FaultEntered == 0);
    CHECK(decision.bh1750FaultRecovered == 1);
    CHECK(decision.bh1750FaultEntered == 0);
    CHECK(state.sht30Fault == 0 && state.bh1750Fault == 0);
    CHECK(decision.lightRequested == 1 && decision.lightTargetOn == 1);
    CHECK(decision.motorRequested == 1 && decision.motorTargetOn == 0);
    sp_business_commit_light(&state, decision.lightTargetOn, SP_HW_OK);
    sp_business_commit_motor(&state, decision.motorTargetOn, SP_HW_OK);
    CHECK(state.lightOn == 1 && state.motorOn == 0);
}

static void test_invalid_data_does_not_trigger_control(void)
{
    SpBusinessState state;
    SpBusinessDecision decision;
    SpBusinessSample sample;

    sp_business_init(&state);

    /* Extreme values must be ignored when both sensors are invalid. */
    sample = make_sample(0, 0, 99.0f, 99.0f, 0.0f);
    sample.sht30Status = SP_HW_ERR_SHT30_CRC;
    sample.bh1750Status = SP_HW_ERR_BH1750_RANGE;
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.sht30FaultEntered == 1);
    CHECK(decision.bh1750FaultEntered == 1);
    CHECK(decision.lightRequested == 0);
    CHECK(decision.motorRequested == 0);
    CHECK(state.lightOn == 0 && state.motorOn == 0);
    CHECK(state.lightTargetOn == 0 && state.motorTargetOn == 0);
    CHECK(state.sht30Status == SP_HW_ERR_SHT30_CRC);
    CHECK(state.bh1750Status == SP_HW_ERR_BH1750_RANGE);

    /* Recovery with safe values logs recovery but makes no control change. */
    sample = make_sample(1, 1, 25.0f, 50.0f, 500.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.sht30FaultRecovered == 1);
    CHECK(decision.bh1750FaultRecovered == 1);
    CHECK(decision.lightRequested == 0);
    CHECK(decision.motorRequested == 0);
    CHECK(state.lightOn == 0 && state.motorOn == 0);
}

static void test_actuator_failure_preserves_confirmed_state(void)
{
    SpBusinessState state;
    SpBusinessDecision decision;
    SpBusinessKeyResult key;
    SpBusinessSample sample;

    sp_business_init(&state);

    /* Light ON attempt fails: target retained, confirmed stays OFF, error kept. */
    sample = make_sample(1, 1, 25.0f, 50.0f, 50.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.lightRequested == 1 && decision.lightTargetOn == 1);
    sp_business_commit_light(&state, decision.lightTargetOn, SP_HW_ERR_GPIO);
    CHECK(state.lightOn == 0);
    CHECK(state.lightTargetOn == 1);
    CHECK(state.lightStatus == SP_HW_ERR_GPIO);

    /* Next AUTO sample retries from confirmed state and can succeed. */
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.lightRequested == 1 && decision.lightTargetOn == 1);
    sp_business_commit_light(&state, decision.lightTargetOn, SP_HW_OK);
    CHECK(state.lightOn == 1);
    CHECK(state.lightStatus == SP_HW_OK);

    /* Motor ON failure preserves OFF; next sample retries. */
    sample = make_sample(1, 1, 40.0f, 80.0f, 500.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.motorRequested == 1 && decision.motorTargetOn == 1);
    sp_business_commit_motor(&state, decision.motorTargetOn, SP_HW_ERR_GPIO);
    CHECK(state.motorOn == 0);
    CHECK(state.motorTargetOn == 1);
    CHECK(state.motorStatus == SP_HW_ERR_GPIO);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.motorRequested == 1 && decision.motorTargetOn == 1);
    sp_business_commit_motor(&state, decision.motorTargetOn, SP_HW_OK);
    CHECK(state.motorOn == 1);
    CHECK(state.motorStatus == SP_HW_OK);

    /* Failed OFF attempt must not pretend the motor stopped. */
    sample = make_sample(1, 1, 25.0f, 50.0f, 500.0f);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.motorRequested == 1 && decision.motorTargetOn == 0);
    sp_business_commit_motor(&state, decision.motorTargetOn, SP_HW_ERR_GPIO);
    CHECK(state.motorOn == 1);
    CHECK(state.motorTargetOn == 0);
    CHECK(state.motorStatus == SP_HW_ERR_GPIO);
    sp_business_evaluate_sample(&state, &sample, &decision);
    CHECK(decision.motorRequested == 1 && decision.motorTargetOn == 0);
    sp_business_commit_motor(&state, decision.motorTargetOn, SP_HW_OK);
    CHECK(state.motorOn == 0);
    CHECK(state.motorStatus == SP_HW_OK);

    /* Failed manual long-press toggle keeps error and does not fake light ON. */
    sp_business_handle_long_press(&state, &key);
    CHECK(state.mode == SP_MODE_MANUAL);
    CHECK(key.lightRequested == 1 && key.lightTargetOn == 0);
    /* Light is currently ON from the earlier auto test; toggle OFF fails. */
    sp_business_commit_light(&state, key.lightTargetOn, SP_HW_ERR_GPIO);
    CHECK(state.lightOn == 1);
    CHECK(state.lightTargetOn == 0);
    CHECK(state.lightStatus == SP_HW_ERR_GPIO);

    /* Manual sampling must not clear or retry the failed manual request. */
    sp_business_evaluate_sample(&state, &sample, &decision);
    assert_no_request(&decision);
    CHECK(state.lightOn == 1);
    CHECK(state.lightTargetOn == 0);
    CHECK(state.lightStatus == SP_HW_ERR_GPIO);
}

int main(void)
{
    test_defaults();
    test_light_thresholds_and_hysteresis();
    test_motor_thresholds_and_recovery();
    test_mode_short_press_and_manual_override_protection();
    test_long_press_manual_and_light_toggle();
    test_single_sensor_fault_independence_and_recovery();
    test_invalid_data_does_not_trigger_control();
    test_actuator_failure_preserves_confirmed_state();

    printf("checks=%d failures=%d\n", g_checks, g_failures);
    if (g_failures != 0) {
        printf("RESULT: FAIL\n");
        return 1;
    }
    printf("RESULT: PASS\n");
    return 0;
}
