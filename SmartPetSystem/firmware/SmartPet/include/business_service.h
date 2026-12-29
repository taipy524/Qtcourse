#ifndef SMARTPET_BUSINESS_SERVICE_H
#define SMARTPET_BUSINESS_SERVICE_H

#include "business_logic.h"
#include "smartpet_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    SpBusinessMode mode;
    SpBusinessThresholds thresholds;
    int lightOn;          /* confirmed hardware state */
    int motorOn;          /* confirmed hardware state */
    int sht30Fault;
    int bh1750Fault;
    int sampleValid;      /* SHT30 and BH1750 samples both valid */
    uint32_t sampleSeq;
    float temperatureC;
    float humidityPct;
    float lightLux;
} SpBusinessSnapshot;

typedef enum {
    SP_BUSINESS_CMD_OK = 0,
    SP_BUSINESS_CMD_MODE_CONFLICT = 1,
    SP_BUSINESS_CMD_HARDWARE_ERROR = 2,
    SP_BUSINESS_CMD_INVALID_PARAMS = 3,
    SP_BUSINESS_CMD_INVALID_STATE = 4,
} SpBusinessCommandResult;

typedef enum {
    SP_BUSINESS_EVENT_NONE = 0,
    SP_BUSINESS_EVENT_KEY_SHORT,
    SP_BUSINESS_EVENT_KEY_LONG,
    SP_BUSINESS_EVENT_AUTO_LIGHT_ON,
    SP_BUSINESS_EVENT_AUTO_LIGHT_OFF,
    SP_BUSINESS_EVENT_AUTO_MOTOR_ON,
    SP_BUSINESS_EVENT_AUTO_MOTOR_OFF,
    SP_BUSINESS_EVENT_SENSOR_FAULT,
    SP_BUSINESS_EVENT_SENSOR_RECOVERED,
} SpBusinessEventType;

typedef struct {
    SpBusinessEventType type;
    int sensor;           /* 0 = SHT30, 1 = BH1750 for sensor events */
    SpBusinessMode mode;
    int lightOn;          /* confirmed hardware state */
    int motorOn;          /* confirmed hardware state */
    int lightRequested;
    int lightRequestOk;
} SpBusinessEvent;

/* Create business mutex and initialize policy state before starting tasks. */
SpHwStatus sp_business_service_init(void);

/* Sample sensors, evaluate policy safely, apply actuator changes, log state. */
void sp_business_service_sample(void);

/* Synchronize confirmed outputs/status after the startup actuator self-test. */
void sp_business_service_sync_outputs(void);

/* Handle a debounced button event from the button task. */
void sp_business_service_key(SpButtonEvent event);

/* Signal that hardware init and startup self-test completed. */
void sp_business_service_mark_ready(void);
int sp_business_service_is_ready(void);

/* Thread-safe snapshot for network telemetry/hello/ack/status messages. */
void sp_business_service_snapshot(SpBusinessSnapshot *out);

/* Drain queued key/auto/sensor events for outbound protocol messages. */
int sp_business_service_pop_event(SpBusinessEvent *out);
void sp_business_service_clear_events(void);

/* Serialized remote command handlers. Actuator setters require MANUAL mode. */
SpBusinessCommandResult sp_business_service_set_mode(SpBusinessMode mode);
SpBusinessCommandResult sp_business_service_set_light(int on);
SpBusinessCommandResult sp_business_service_set_motor(int on);
SpBusinessCommandResult sp_business_service_set_thresholds(const SpBusinessThresholds *thresholds);

#ifdef __cplusplus
}
#endif

#endif /* SMARTPET_BUSINESS_SERVICE_H */
