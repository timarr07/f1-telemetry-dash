/*
 * dash.c - packet parsing and shift light logic (see dash.h).
 */
#include "dash.h"
#include "f1_packets.h"

#include <stddef.h>   /* offsetof */
#include <stdio.h>    /* snprintf */
#include <string.h>   /* memcpy, memset */

/* Shift light tuning. */
#define BLINK_FROM_PERCENT 97   /* at or above this, all LEDs blink: shift now */
#define BLINK_PERIOD_MS    120  /* one on/off cycle of the blink */

void dash_init(DashState *state)
{
    memset(state, 0, sizeof(*state));
    state->fia_flag = -1;
}

/*
 * Copies car number 'index' out of an array that starts 'array_offset'
 * bytes into the packet. Using memcpy instead of casting the buffer to a
 * struct pointer matters on microcontrollers: the UDP buffer has no
 * alignment guarantee, and reading a float from an unaligned address can
 * crash some CPUs. memcpy is always safe.
 */
static int copy_car(void *out, size_t item_size, const uint8_t *data, size_t length,
                    size_t array_offset, uint8_t index)
{
    size_t start = array_offset + (size_t)index * item_size;
    if (index >= F1_MAX_CARS || start + item_size > length) {
        return 0;
    }
    memcpy(out, data + start, item_size);
    return 1;
}

int dash_handle_packet(DashState *state, const uint8_t *data, size_t length)
{
    PacketHeader header;

    if (length < sizeof(header)) {
        state->packets_ignored++;
        return -1;
    }
    memcpy(&header, data, sizeof(header));

    /* Only accept the F1 23 format. Other years use different layouts. */
    if (header.m_packetFormat != F1_PACKET_FORMAT) {
        state->packets_ignored++;
        return -1;
    }

    const uint8_t me = header.m_playerCarIndex;
    state->session_time = header.m_sessionTime;

    switch (header.m_packetId) {
    case F1_PACKET_CAR_TELEMETRY: {
        CarTelemetryData car;
        if (length < sizeof(PacketCarTelemetryData) ||
            !copy_car(&car, sizeof(car), data, length,
                      offsetof(PacketCarTelemetryData, m_carTelemetryData), me)) {
            break;
        }
        state->speed_kmh = car.m_speed;
        state->gear = car.m_gear;
        state->rpm = car.m_engineRPM;
        state->throttle = car.m_throttle;
        state->brake = car.m_brake;
        state->drs_open = car.m_drs;
        state->rev_lights_percent = car.m_revLightsPercent;
        state->suggested_gear =
            (int8_t)data[offsetof(PacketCarTelemetryData, m_suggestedGear)];
        state->has_telemetry = 1;
        state->packets_received++;
        return header.m_packetId;
    }

    case F1_PACKET_CAR_STATUS: {
        CarStatusData car;
        if (length < sizeof(PacketCarStatusData) ||
            !copy_car(&car, sizeof(car), data, length,
                      offsetof(PacketCarStatusData, m_carStatusData), me)) {
            break;
        }
        state->max_rpm = car.m_maxRPM;
        state->drs_allowed = car.m_drsAllowed;
        state->fia_flag = car.m_vehicleFiaFlags;
        state->packets_received++;
        return header.m_packetId;
    }

    case F1_PACKET_LAP_DATA: {
        LapData lap;
        if (length < sizeof(PacketLapData) ||
            !copy_car(&lap, sizeof(lap), data, length,
                      offsetof(PacketLapData, m_lapData), me)) {
            break;
        }
        state->current_lap_ms = lap.m_currentLapTimeInMS;
        state->last_lap_ms = lap.m_lastLapTimeInMS;
        state->lap_number = lap.m_currentLapNum;
        state->position = lap.m_carPosition;
        state->lap_invalid = lap.m_currentLapInvalid;
        state->packets_received++;
        return header.m_packetId;
    }

    default:
        break; /* motion, session, events...: not needed for the dashboard */
    }

    state->packets_ignored++;
    return -1;
}

/*
 * F1-style shift light:
 *   - LEDs fill up from left to right as revs rise (the game's own
 *     rev_lights_percent, so it matches the in-game steering wheel),
 *   - first third green, middle third red, last third blue,
 *   - at the shift point every LED blinks blue,
 *   - a yellow or blue flag lights the two outermost LEDs in that colour.
 */
void dash_shift_lights(const DashState *state, uint32_t now_ms,
                       LedColor *leds, int led_count)
{
    int i;

    for (i = 0; i < led_count; i++) {
        leds[i] = LED_OFF;
    }
    if (!state->has_telemetry || led_count <= 0) {
        return;
    }

    if (state->rev_lights_percent >= BLINK_FROM_PERCENT) {
        int on = (now_ms % BLINK_PERIOD_MS) < (BLINK_PERIOD_MS / 2);
        for (i = 0; i < led_count; i++) {
            leds[i] = on ? LED_BLUE : LED_OFF;
        }
        return; /* shifting matters more than anything else */
    }

    /* Rounded number of lit LEDs: percent * count / 100. */
    int lit = (state->rev_lights_percent * led_count + 50) / 100;
    for (i = 0; i < lit; i++) {
        if (i < led_count / 3) {
            leds[i] = LED_GREEN;
        } else if (i < (2 * led_count) / 3) {
            leds[i] = LED_RED;
        } else {
            leds[i] = LED_BLUE;
        }
    }

    if (state->fia_flag == 3 || state->fia_flag == 2) {
        LedColor flag = (state->fia_flag == 3) ? LED_YELLOW : LED_BLUE;
        leds[0] = flag;
        leds[led_count - 1] = flag;
    }
}

char dash_gear_char(int8_t gear)
{
    if (gear < 0) return 'R';
    if (gear == 0) return 'N';
    if (gear > 9) return '?';
    return (char)('0' + gear);
}

void dash_format_lap_time(uint32_t ms, char *out, size_t out_size)
{
    unsigned minutes = (unsigned)(ms / 60000u);
    unsigned seconds = (unsigned)((ms / 1000u) % 60u);
    unsigned millis  = (unsigned)(ms % 1000u);
    snprintf(out, out_size, "%u:%02u.%03u", minutes, seconds, millis);
}
