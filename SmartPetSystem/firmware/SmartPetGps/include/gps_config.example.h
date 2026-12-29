/*
 * SmartPet GPS step A configuration template.
 *
 * Copy this file to gps_config.h (same include directory) when the GPS
 * firmware needs different tunables. gps_config.h is preferred when present;
 * this example is compiled as the fallback when it does not exist.
 *
 * Step A only adds UART/NMEA/fix-state modules. Wi-Fi/TCP credentials and the
 * complete GPS firmware startup are deliberately not part of this step.
 */
#ifndef GPS_CONFIG_EXAMPLE_H
#define GPS_CONFIG_EXAMPLE_H

/* GPS UART2 on BearPi-HM Nano 2: GPIO7 RXD / GPIO8 TXD, 9600 8N1. */
#ifndef GPS_UART_BUS
#define GPS_UART_BUS 2
#endif

#ifndef GPS_UART_BAUD_RATE
#define GPS_UART_BAUD_RATE 9600U
#endif

/* Static buffer passed to uapi_uart_init(); must stay alive for UART life. */
#ifndef GPS_UART_HW_RX_BUFFER_SIZE
#define GPS_UART_HW_RX_BUFFER_SIZE 512U
#endif

/* Fixed SPSC ring buffer drained by the GPS parsing task (bytes). */
#ifndef GPS_UART_RING_BUFFER_SIZE
#define GPS_UART_RING_BUFFER_SIZE 1024U
#endif

/*
 * RX callback size hint passed to uapi_uart_register_rx_callback(). The SDK
 * clamps it to its RX FIFO threshold and may deliver a larger backlog block;
 * the callback always copies at most what fits in the bounded ring buffer.
 */
#ifndef GPS_UART_RX_TRIGGER_SIZE
#define GPS_UART_RX_TRIGGER_SIZE 128U
#endif

/* Maximum NMEA sentence length excluding CR/LF (standard RMC is far shorter). */
#ifndef GPS_NMEA_MAX_SENTENCE_LEN
#define GPS_NMEA_MAX_SENTENCE_LEN 160U
#endif

/* No new valid RMC A within this window invalidates the current fix. */
#ifndef GPS_FIX_TIMEOUT_MS
#define GPS_FIX_TIMEOUT_MS 5000ULL
#endif

#endif /* GPS_CONFIG_EXAMPLE_H */
