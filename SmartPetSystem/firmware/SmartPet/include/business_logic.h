#ifndef SMARTPET_BUSINESS_LOGIC_H
#define SMARTPET_BUSINESS_LOGIC_H

#include "smartpet_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SP_MODE_AUTO = 0,
    SP_MODE_MANUAL = 1,
} SpBusinessMode;

typedef enum {
    SP_REASON_NONE = 0,
    SP_REASON_AUTO_LIGHT_ON_LOW_LUX,
    SP_REASON_AUTO_LIGHT_OFF_RECOVERED,
    SP_REASON_AUTO_MOTOR_ON_ENV_HIGH,
    SP_REASON_AUTO_MOTOR_OFF_RECOVERED,
    SP_REASON_KEY_LONG_TOGGLE_LIGHT,
    SP_REASON_REMOTE_COMMAND,
} SpBusinessReason;

typedef struct {
    float tempLowC;
    float tempHighC;
    float tempHysteresisC;
    float humidityLowPct;
    float humidityHighPct;
    float humidityHysteresisPct;
    float lightOnBelowLux;
    float lightOffAboveLux;
} SpBusinessThresholds;

typedef struct {
    int sht30Valid;
    int bh1750Valid;
    SpHwStatus sht30Status;
    SpHwStatus bh1750Status;
    float temperatureC;
    float humidityPct;
    float lightLux;
} SpBusinessSample;

typedef struct {
    int lightRequested;
    int lightTargetOn;
    SpBusinessReason lightReason;
    int motorRequested;
    int motorTargetOn;
    SpBusinessReason motorReason;
    int sht30FaultEntered;
    int sht30FaultRecovered;
    int bh1750FaultEntered;
    int bh1750FaultRecovered;
} SpBusinessDecision;

typedef struct {
    int modeChanged;
    SpBusinessMode previousMode;
    SpBusinessMode mode;
    int lightRequested;
    int lightTargetOn;
} SpBusinessKeyResult;

typedef struct {
    SpBusinessMode mode;
    SpBusinessThresholds thresholds;
    int lightOn;          /* confirmed hardware state */
    int motorOn;          /* confirmed hardware state */
    int lightTargetOn;    /* latest requested/target state */
    int motorTargetOn;    /* latest requested/target state */
    int sht30Fault;
    int bh1750Fault;
    SpHwStatus sht30Status;
    SpHwStatus bh1750Status;
    SpHwStatus lightStatus;
    SpHwStatus motorStatus;
} SpBusinessState;

const char *sp_business_mode_name(SpBusinessMode mode);
const char *sp_business_reason_name(SpBusinessReason reason);
int sp_business_validate_thresholds(const SpBusinessThresholds *thresholds);

void sp_business_init(SpBusinessState *state);
void sp_business_evaluate_sample(SpBusinessState *state, const SpBusinessSample *sample,
                                 SpBusinessDecision *decision);
void sp_business_handle_short_press(SpBusinessState *state, SpBusinessKeyResult *result);
void sp_business_handle_long_press(SpBusinessState *state, SpBusinessKeyResult *result);
/*
 * Commit an actuator target attempt. Confirmed hardware state is updated
 * only on success; error status is always retained.
 */
void sp_business_commit_light(SpBusinessState *state, int targetOn, SpHwStatus status);
void sp_business_commit_motor(SpBusinessState *state, int targetOn, SpHwStatus status);

#ifdef __cplusplus
}
#endif

#endif /* SMARTPET_BUSINESS_LOGIC_H */
