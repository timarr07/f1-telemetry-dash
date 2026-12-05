/*
 * tests/test_dash.c - automatic tests for src/dash.c.
 *
 * Builds fake packets in memory (no network) and checks what the parser
 * and the shift light logic do with them. Plain C, no test framework:
 * every CHECK prints PASS or FAIL, and the exit code is the number of
 * failures, so 0 means everything passed.
 */
#include <stdio.h>
#include <string.h>

#include "../src/dash.h"
#include "../src/f1_packets.h"

static int failures = 0;

#define CHECK(condition, name)                                   \
    do {                                                         \
        if (condition) {                                         \
            printf("  PASS  %s\n", name);                        \
        } else {                                                 \
            printf("  FAIL  %s  (%s:%d)\n", name, __FILE__, __LINE__); \
            failures++;                                          \
        }                                                        \
    } while (0)

static void make_header(PacketHeader *h, uint8_t id, uint8_t player)
{
    memset(h, 0, sizeof(*h));
    h->m_packetFormat = F1_PACKET_FORMAT;
    h->m_packetId = id;
    h->m_playerCarIndex = player;
}

/* Telemetry packet where only car `player` has real values. */
static void make_telemetry(PacketCarTelemetryData *p, uint8_t player,
                           uint16_t speed, int8_t gear, uint8_t rev_percent)
{
    int i;
    memset(p, 0, sizeof(*p));
    make_header(&p->m_header, F1_PACKET_CAR_TELEMETRY, player);
    for (i = 0; i < F1_MAX_CARS; i++) {
        p->m_carTelemetryData[i].m_speed = 999; /* other cars: obviously wrong */
    }
    p->m_carTelemetryData[player].m_speed = speed;
    p->m_carTelemetryData[player].m_gear = gear;
    p->m_carTelemetryData[player].m_revLightsPercent = rev_percent;
}

static void test_parsing(void)
{
    static PacketCarTelemetryData packet;
    DashState s;

    printf("Parsing\n");
    dash_init(&s);
    make_telemetry(&packet, 5, 287, 7, 40);
    CHECK(dash_handle_packet(&s, (const uint8_t *)&packet, sizeof(packet)) == F1_PACKET_CAR_TELEMETRY,
          "telemetry packet is accepted");
    CHECK(s.speed_kmh == 287, "reads the player's car, not car 0");
    CHECK(s.gear == 7, "reads the gear");
    CHECK(s.has_telemetry == 1, "marks telemetry as received");

    dash_init(&s);
    packet.m_header.m_packetFormat = 2022;
    CHECK(dash_handle_packet(&s, (const uint8_t *)&packet, sizeof(packet)) == -1,
          "other game years are ignored");

    dash_init(&s);
    packet.m_header.m_packetFormat = F1_PACKET_FORMAT;
    CHECK(dash_handle_packet(&s, (const uint8_t *)&packet, 100) == -1,
          "a cut-off packet is ignored, not read past its end");
    CHECK(dash_handle_packet(&s, (const uint8_t *)&packet, 10) == -1,
          "a packet shorter than the header is ignored");
    CHECK(s.has_telemetry == 0, "ignored packets change nothing");

    {
        static PacketLapData lap;
        memset(&lap, 0, sizeof(lap));
        make_header(&lap.m_header, F1_PACKET_LAP_DATA, 2);
        lap.m_lapData[2].m_currentLapTimeInMS = 61234;
        lap.m_lapData[2].m_currentLapNum = 4;
        lap.m_lapData[2].m_carPosition = 3;
        dash_init(&s);
        dash_handle_packet(&s, (const uint8_t *)&lap, sizeof(lap));
        CHECK(s.current_lap_ms == 61234 && s.lap_number == 4 && s.position == 3,
              "lap data is read");
    }
}

/* Counts LEDs of one colour. */
static int count(const LedColor *leds, int n, LedColor color)
{
    int i, c = 0;
    for (i = 0; i < n; i++) c += (leds[i] == color);
    return c;
}

static void test_shift_lights(void)
{
    DashState s;
    LedColor leds[15];

    printf("Shift lights\n");
    dash_init(&s);
    dash_shift_lights(&s, 0, leds, 15);
    CHECK(count(leds, 15, LED_OFF) == 15, "all off before any data");

    s.has_telemetry = 1;
    s.rev_lights_percent = 0;
    dash_shift_lights(&s, 0, leds, 15);
    CHECK(count(leds, 15, LED_OFF) == 15, "all off at low revs");

    s.rev_lights_percent = 50;
    dash_shift_lights(&s, 0, leds, 15);
    CHECK(count(leds, 15, LED_GREEN) == 5 && count(leds, 15, LED_RED) == 3 &&
          count(leds, 15, LED_OFF) == 7, "half revs: 5 green + 3 red");
    CHECK(leds[0] == LED_GREEN && leds[7] == LED_RED && leds[8] == LED_OFF,
          "LEDs fill from the left");

    s.rev_lights_percent = 96;
    dash_shift_lights(&s, 0, leds, 15);
    CHECK(count(leds, 15, LED_BLUE) == 4 && leds[14] == LED_OFF,
          "just below the shift point: blue LEDs start, no blinking yet");

    s.rev_lights_percent = 100;
    dash_shift_lights(&s, 0, leds, 15);
    CHECK(count(leds, 15, LED_BLUE) == 15, "shift point: all blue (blink on)");
    dash_shift_lights(&s, 60, leds, 15);
    CHECK(count(leds, 15, LED_OFF) == 15, "shift point: all off half a blink later");

    s.rev_lights_percent = 50;
    s.fia_flag = 3;
    dash_shift_lights(&s, 0, leds, 15);
    CHECK(leds[0] == LED_YELLOW && leds[14] == LED_YELLOW, "yellow flag lights the outer LEDs");

    dash_shift_lights(&s, 0, leds, 8);
    CHECK(leds[0] == LED_YELLOW && leds[7] == LED_YELLOW, "works with a shorter strip too");
}

static void test_formatting(void)
{
    char text[16];

    printf("Formatting\n");
    dash_format_lap_time(83456, text, sizeof(text));
    CHECK(strcmp(text, "1:23.456") == 0, "83456 ms -> 1:23.456");
    dash_format_lap_time(5007, text, sizeof(text));
    CHECK(strcmp(text, "0:05.007") == 0, "5007 ms -> 0:05.007");
    CHECK(dash_gear_char(-1) == 'R' && dash_gear_char(0) == 'N' && dash_gear_char(8) == '8',
          "gear letters R, N, 8");
}

int main(void)
{
    test_parsing();
    test_shift_lights();
    test_formatting();
    printf(failures == 0 ? "\nAll tests passed.\n" : "\n%d test(s) FAILED.\n", failures);
    return failures;
}
