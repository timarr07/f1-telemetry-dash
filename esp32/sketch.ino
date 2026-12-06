/*
 * esp32/sketch.ino - F1 Telemetry Dash on an ESP32.
 *
 * Shows the shift lights on a WS2812B LED strip and gear / speed / DRS /
 * lap time on a 128x64 SSD1306 OLED. The parsing and LED logic are the
 * same dash.c files the PC version uses; only the input and the output
 * (real LEDs and a real screen instead of a terminal) are new here.
 *
 * Two input modes (see DEMO_MODE below):
 *   - Demo:  a simulated car (sim.c) builds real F1 23 packets on the
 *            ESP32 itself and feeds them to the parser. Works in the Wokwi
 *            simulator, which cannot receive packets from your PC.
 *   - Wi-Fi: joins your network and listens for the game's UDP packets.
 *
 * Wiring (also in diagram.json for Wokwi):
 *   LED strip  DIN -> GPIO 4 (through a 330 ohm resistor on real hardware),
 *              5V  -> 5V, GND -> GND
 *   OLED       SDA -> GPIO 21, SCL -> GPIO 22, VCC -> 3V3, GND -> GND
 *
 * Libraries: Adafruit NeoPixel, Adafruit SSD1306, Adafruit GFX Library.
 */
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_NeoPixel.h>

#include "dash.h"
#include "sim.h"

/* ------------------------------ settings ------------------------------ */

#define DEMO_MODE 1   /* 1 = simulated car (Wokwi), 0 = Wi-Fi telemetry from F1 23 */

const char *WIFI_SSID     = "your-wifi-name";
const char *WIFI_PASSWORD = "your-wifi-password";

#define LED_PIN        4
#define LED_COUNT      16
/* Each WS2812B LED can draw up to ~60 mA at full white, so 16 LEDs could
   need ~1 A: more than a laptop USB port gives. 40 of 255 brightness keeps
   the worst case around 150 mA, and they are still bright on a desk. */
#define LED_BRIGHTNESS 40

#define OLED_WIDTH     128
#define OLED_HEIGHT    64
#define OLED_ADDRESS   0x3C

#define NO_DATA_MS     2000   /* show "waiting" after this long without data */
#define OLED_REDRAW_MS 100    /* a full OLED redraw takes ~25 ms over I2C */

/* ------------------------------- globals ------------------------------ */

Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
Adafruit_SSD1306 oled(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);

DashState state;
uint32_t last_packet_ms = 0;

/* ----------------------------- input: demo ---------------------------- */

#if DEMO_MODE
SimCar car;
uint32_t demo_start_ms, demo_last_ms, demo_frame;

/* The packets are big (over 1 KB), so they live in static memory, not on
   the stack, which is small on a microcontroller. */
PacketCarTelemetryData demo_telemetry;
PacketLapData demo_lap;
PacketCarStatusData demo_status;

void input_setup()
{
    sim_init(&car);
    demo_start_ms = demo_last_ms = millis();
    Serial.println("Demo mode: simulated car");
}

/* Same rates as the game: telemetry 60 Hz, lap data 20 Hz, status 10 Hz.
   The packets go through the real parser, exactly like UDP data would. */
void input_update(uint32_t now)
{
    if (now - demo_last_ms < 16) return;
    float t = (now - demo_start_ms) / 1000.0f;
    float dt = (now - demo_last_ms) / 1000.0f;
    demo_last_ms = now;

    sim_step(&car, t, dt);

    sim_fill_telemetry(&car, t, demo_frame, &demo_telemetry);
    dash_handle_packet(&state, (const uint8_t *)&demo_telemetry, sizeof(demo_telemetry));
    if (demo_frame % 3 == 0) {
        sim_fill_lap_data(&car, t, demo_frame, &demo_lap);
        dash_handle_packet(&state, (const uint8_t *)&demo_lap, sizeof(demo_lap));
    }
    if (demo_frame % 6 == 0) {
        sim_fill_status(&car, t, demo_frame, &demo_status);
        dash_handle_packet(&state, (const uint8_t *)&demo_status, sizeof(demo_status));
    }
    demo_frame++;
    last_packet_ms = now;
}

/* ----------------------------- input: Wi-Fi --------------------------- */
#else
WiFiUDP udp;
uint8_t packet_buffer[2048];   /* the biggest F1 23 packet is 1460 bytes */

void input_setup()
{
    oled.clearDisplay();
    oled.setTextSize(1);
    oled.setCursor(0, 0);
    oled.print("Connecting to\n");
    oled.print(WIFI_SSID);
    oled.display();

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.print("Connecting to Wi-Fi");
    while (WiFi.status() != WL_CONNECTED) {
        delay(250);
        Serial.print('.');
    }
    Serial.print("\nConnected. Set this IP in F1 23 telemetry settings: ");
    Serial.println(WiFi.localIP());
    udp.begin(F1_UDP_PORT);
}

/* Read every packet that arrived since the last loop. */
void input_update(uint32_t now)
{
    int size;
    while ((size = udp.parsePacket()) > 0) {
        int length = udp.read(packet_buffer, sizeof(packet_buffer));
        if (length > 0 && dash_handle_packet(&state, packet_buffer, (size_t)length) >= 0) {
            last_packet_ms = now;
        }
    }
}
#endif

/* ------------------------------ output: LEDs -------------------------- */

uint32_t led_rgb(LedColor color)
{
    switch (color) {
    case LED_GREEN:  return strip.Color(0, 255, 0);
    case LED_RED:    return strip.Color(255, 0, 0);
    case LED_BLUE:   return strip.Color(0, 60, 255);
    case LED_YELLOW: return strip.Color(255, 170, 0);
    default:         return 0;
    }
}

void update_leds(uint32_t now)
{
    LedColor leds[LED_COUNT];
    dash_shift_lights(&state, now, leds, LED_COUNT);
    for (int i = 0; i < LED_COUNT; i++) {
        strip.setPixelColor(i, led_rgb(leds[i]));
    }
    strip.show();
}

/* ------------------------------ output: OLED -------------------------- */
/*
 *  +--------------------------------+
 *  | LAP 3  P5               [DRS]  |
 *  | 287          ___       11450   |
 *  | km/h        | 7 |      rpm     |
 *  |             |___|      YELLOW  |
 *  | 1:02.345 INVALID               |
 *  +--------------------------------+
 */
void update_oled(uint32_t now)
{
    char text[24];
    oled.clearDisplay();
    oled.setTextColor(SSD1306_WHITE);

    if (!state.has_telemetry || now - last_packet_ms > NO_DATA_MS) {
        oled.setTextSize(1);
        oled.setCursor(0, 0);
        oled.print("F1 Telemetry Dash");
        oled.setCursor(0, 20);
        oled.print("Waiting for data...");
#if !DEMO_MODE
        oled.setCursor(0, 40);
        oled.print("IP ");
        oled.print(WiFi.localIP());
        oled.setCursor(0, 52);
        oled.print("port ");
        oled.print(F1_UDP_PORT);
#endif
        oled.display();
        return;
    }

    /* Top row: lap and position on the left, DRS box on the right. */
    oled.setTextSize(1);
    oled.setCursor(0, 0);
    snprintf(text, sizeof(text), "LAP %u  P%u", state.lap_number, state.position);
    oled.print(text);
    if (state.drs_open) {
        oled.fillRect(104, 0, 24, 10, SSD1306_WHITE);   /* filled = open */
        oled.setTextColor(SSD1306_BLACK);
    } else if (state.drs_allowed) {
        oled.drawRect(104, 0, 24, 10, SSD1306_WHITE);   /* outline = available */
    }
    if (state.drs_open || state.drs_allowed) {
        oled.setCursor(107, 1);
        oled.print("DRS");
        oled.setTextColor(SSD1306_WHITE);
    }

    /* Big gear letter in the middle. */
    oled.setTextSize(5);
    oled.setCursor(50, 14);
    oled.print(dash_gear_char(state.gear));

    /* Speed on the left. */
    oled.setTextSize(2);
    oled.setCursor(0, 18);
    oled.print(state.speed_kmh);
    oled.setTextSize(1);
    oled.setCursor(0, 36);
    oled.print("km/h");

    /* RPM and flag on the right. */
    oled.setCursor(92, 18);
    oled.print(state.rpm);
    oled.setCursor(92, 28);
    oled.print("rpm");
    if (state.fia_flag == 3 || state.fia_flag == 2) {
        oled.setCursor(92, 40);
        oled.print(state.fia_flag == 3 ? "YELLOW" : "BLUE");
    }

    /* Bottom row: current lap time. */
    dash_format_lap_time(state.current_lap_ms, text, sizeof(text));
    oled.setCursor(0, 56);
    oled.print(text);
    if (state.lap_invalid) {
        oled.print(" INVALID");
    }

    oled.display();
}

/* -------------------------------- main -------------------------------- */

void setup()
{
    Serial.begin(115200);
    dash_init(&state);

    strip.begin();
    strip.setBrightness(LED_BRIGHTNESS);
    strip.show();   /* all off */

    Wire.begin();   /* SDA 21, SCL 22 on the ESP32 DevKit */
    if (!oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS)) {
        Serial.println("OLED not found: check wiring and address (0x3C or 0x3D)");
    }
    oled.clearDisplay();
    oled.display();

    input_setup();
}

void loop()
{
    static uint32_t last_oled_ms = 0, last_log_ms = 0;
    uint32_t now = millis();

    input_update(now);
    update_leds(now);   /* LEDs every loop: the shift blink must be smooth */

    if (now - last_oled_ms >= OLED_REDRAW_MS) {
        update_oled(now);
        last_oled_ms = now;
    }

    /* Once a second, a line on the serial monitor for debugging. */
    if (now - last_log_ms >= 1000) {
        Serial.printf("gear %c  %u km/h  %u rpm  rev lights %u%%  packets %lu\n",
                      dash_gear_char(state.gear), state.speed_kmh, state.rpm,
                      state.rev_lights_percent, (unsigned long)state.packets_received);
        last_log_ms = now;
    }
}
