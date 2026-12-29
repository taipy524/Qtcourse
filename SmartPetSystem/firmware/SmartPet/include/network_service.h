#ifndef SMARTPET_NETWORK_SERVICE_H
#define SMARTPET_NETWORK_SERVICE_H

#ifdef __cplusplus
extern "C" {
#endif

/* RTOS task entry: waits for hardware/business self-test, then runs Wi-Fi +
 * lwIP TCP client with reconnect, framing, commands and telemetry. */
void sp_network_service_task(void);

#ifdef __cplusplus
}
#endif

#endif /* SMARTPET_NETWORK_SERVICE_H */
