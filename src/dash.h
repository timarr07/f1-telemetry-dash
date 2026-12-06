/*
 * dash.h - turns raw F1 23 packets into a small "dashboard state" and
 * computes what the shift light LEDs should show.
 *
 * This part is plain C with no sockets, no printing and no hardware, so
 * the same files run on the PC now and on the ESP32 later.
 */
#ifndef DASH_H
#define DASH_H

#include <stddef.h>
#include <stdint.h>

/* The Arduino sketch on the ESP32 is C++; this tells the C++ compiler that
   these functions are compiled as C, so the names link up. */
#ifdef __cplusplus
extern "C" {
#endif

/* Everything the dashboard shows, for the player's car only. */
typedef struct {
    int      has_telemetry;       /* 1 once the first telemetry packet arrived */
    float    session_time;        /* seconds */

    /* from car telemetry (packet 6) */
    uint16_t speed_kmh;
    int8_t   gear;                /* -1 reverse, 0 neutral, 1-8 */
    int8_t   suggested_gear;      /* 0 = none */
    uint16_t rpm;
    float    throttle;            /* 0.0 - 1.0 */
    float    brake;               /* 0.0 - 1.0 */
    uint8_t  drs_open;
    uint8_t  rev_lights_percent;  /* 0 - 100 */

    /* from car status (packet 7) */
    uint16_t max_rpm;
    uint8_t  drs_allowed;
    int8_t   fia_flag;            /* -1 unknown, 0 none, 1 green, 2 blue, 3 yellow */

    /* from lap data (packet 2) */
    uint32_t current_lap_ms;
    uint32_t last_lap_ms;
    uint8_t  lap_number;
    uint8_t  position;
    uint8_t  lap_invalid;

    uint32_t packets_received;
    uint32_t packets_ignored;
} DashState;

/* What one LED should show. */
typedef enum {
    LED_OFF = 0,
    LED_GREEN,
    LED_RED,
    LED_BLUE,
    LED_YELLOW,
} LedColor;

void dash_init(DashState *state);

/*
 * Reads one UDP packet. Returns the packet id if it was used, or -1 if it
 * was ignored (wrong game version, too short, or a type we do not need).
 */
int dash_handle_packet(DashState *state, const uint8_t *data, size_t length);

/*
 * Fills 'leds[0..led_count-1]' for the current state.
 * 'now_ms' is any running millisecond clock; it is only used for blinking.
 */
void dash_shift_lights(const DashState *state, uint32_t now_ms,
                       LedColor *leds, int led_count);

/* 'R', 'N' or '1'..'8'. */
char dash_gear_char(int8_t gear);

/* 83456 ms -> "1:23.456" (buffer needs at least 10 bytes). */
void dash_format_lap_time(uint32_t ms, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif

#endif /* DASH_H */
