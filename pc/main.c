/*
 * pc/main.c - PC preview of F1 Telemetry Dash.
 *
 * Listens for F1 23 UDP telemetry, feeds every packet to dash.c and draws
 * the result in the terminal: the LED bar in colour, plus gear, speed,
 * revs, DRS, flag and lap times. The ESP32 version will reuse dash.c and
 * only replace this file (Wi-Fi instead of Winsock, real LEDs instead of
 * terminal colours).
 *
 * Usage:  telemetry_dash.exe [port]      (default port 20777)
 */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/dash.h"
#include "../src/f1_packets.h"

#define LED_COUNT       15    /* the game's steering wheel also has 15 rev lights */
#define REDRAW_MS       50    /* redraw the terminal 20 times a second */
#define NO_DATA_WARN_MS 2000

/* ANSI escape codes (colours, cursor movement). */
#define ESC          "\x1b["
#define RESET        ESC "0m"
#define CLEAR_LINE   ESC "K"
/* End a line and wipe whatever an earlier screen left on the line, even on
   empty lines, so no old text stays behind when the layout changes. */
#define NL           CLEAR_LINE "\n"

static HANDLE console;

/* Lets the terminal understand ANSI colour codes and UTF-8 symbols. */
static void setup_console(void)
{
    DWORD mode = 0;
    console = GetStdHandle(STD_OUTPUT_HANDLE);
    GetConsoleMode(console, &mode);
    SetConsoleMode(console, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    SetConsoleOutputCP(CP_UTF8);
    printf(ESC "2J" ESC "?25l"); /* clear screen, hide cursor */
}

/* Ctrl+C: show the cursor again before exiting. */
static BOOL WINAPI on_ctrl_c(DWORD type)
{
    (void)type;
    printf(RESET ESC "?25h\n");
    fflush(stdout);
    ExitProcess(0);
    return TRUE;
}

static const char *led_ansi(LedColor color)
{
    switch (color) {
    case LED_GREEN:  return ESC "92m";
    case LED_RED:    return ESC "91m";
    case LED_BLUE:   return ESC "94m";
    case LED_YELLOW: return ESC "93m";
    default:         return ESC "90m";   /* dark grey for "off" */
    }
}

/* A text bar like [##########----------] for 0.0 - 1.0. */
static void print_bar(float value, int width)
{
    int filled = (int)(value * width + 0.5f);
    int i;
    putchar('[');
    for (i = 0; i < width; i++) {
        putchar(i < filled ? '#' : '-');
    }
    putchar(']');
}

static const char *flag_name(int8_t flag)
{
    switch (flag) {
    case 0:  return "none";
    case 1:  return ESC "92mGREEN" RESET;
    case 2:  return ESC "94mBLUE" RESET;
    case 3:  return ESC "93mYELLOW" RESET;
    default: return "-";
    }
}

static void draw(const DashState *s, int port, DWORD now, DWORD last_packet_at)
{
    LedColor leds[LED_COUNT];
    char current[16], last[16];
    int i;

    /* The "waiting" and "data" screens have different lines. When we switch
       between them, erase everything once so nothing old stays behind.
       We use "cursor home + erase below" (ESC[H ESC[J) rather than "clear
       screen" (ESC[2J): some terminals, like the one in VS Code, scroll the
       old text up on ESC[2J instead of erasing it. */
    static int was_waiting = -1;
    int waiting = !s->has_telemetry || now - last_packet_at > NO_DATA_WARN_MS;
    if (waiting != was_waiting) {
        printf(ESC "H" ESC "J");
        was_waiting = waiting;
    }

    printf(ESC "H"); /* cursor to top-left, then overwrite line by line */
    printf("F1 Telemetry Dash - PC preview    (UDP port %d, Ctrl+C to quit)" NL NL, port);

    dash_shift_lights(s, now, leds, LED_COUNT);
    printf("   ");
    for (i = 0; i < LED_COUNT; i++) {
        printf("%s\xE2\x97\x8F " RESET, led_ansi(leds[i])); /* U+25CF black circle */
    }
    printf(NL NL);

    if (waiting) {
        printf("   Waiting for data from the game..." NL);
        printf("   In F1 23: Settings > Telemetry Settings > UDP Telemetry: On," NL);
        printf("   UDP IP Address: 127.0.0.1 (same laptop), UDP Port: %d, Format: 2023" NL, port);
        printf(ESC "J"); /* clear the rest of the screen */
        fflush(stdout);
        return;
    }

    printf("   GEAR  " ESC "1m%c" RESET, dash_gear_char(s->gear));
    if (s->suggested_gear > 0 && s->suggested_gear != s->gear) {
        printf("  (suggested %c)", dash_gear_char(s->suggested_gear));
    } else {
        printf("               ");
    }
    printf("   SPEED %3u km/h   RPM %5u / %u   REV LIGHTS %3u%%" NL NL,
           s->speed_kmh, s->rpm, s->max_rpm, s->rev_lights_percent);

    printf("   THROTTLE ");
    print_bar(s->throttle, 20);
    printf(" %3d%%    BRAKE ", (int)(s->throttle * 100 + 0.5f));
    print_bar(s->brake, 20);
    printf(" %3d%%" NL NL, (int)(s->brake * 100 + 0.5f));

    printf("   DRS   %s      FLAG  %s" NL NL,
           s->drs_open ? ESC "92mOPEN" RESET
                       : (s->drs_allowed ? ESC "93mAVAILABLE" RESET : "-"),
           flag_name(s->fia_flag));

    dash_format_lap_time(s->current_lap_ms, current, sizeof(current));
    dash_format_lap_time(s->last_lap_ms, last, sizeof(last));
    printf("   LAP %u   P%u   current %s%s   last %s" NL NL,
           s->lap_number, s->position, current,
           s->lap_invalid ? ESC "91m (invalid)" RESET : "", last);

    /* The game also sends motion, session, event... packets we do not need. */
    printf(ESC "90m   packets used %lu, other types skipped %lu" RESET NL,
           (unsigned long)s->packets_received, (unsigned long)s->packets_ignored);
    printf(ESC "J");
    fflush(stdout);
}

int main(int argc, char **argv)
{
    int port = (argc > 1) ? atoi(argv[1]) : F1_UDP_PORT;
    WSADATA wsa;
    SOCKET sock;
    struct sockaddr_in addr;
    DashState state;
    uint8_t buffer[2048]; /* the biggest F1 23 packet is 1460 bytes */
    DWORD last_draw = 0, last_packet_at = 0;

    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "WSAStartup failed\n");
        return 1;
    }

    sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == INVALID_SOCKET) {
        fprintf(stderr, "socket() failed: %d\n", WSAGetLastError());
        return 1;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY); /* accept packets on every network card */
    addr.sin_port = htons((u_short)port);
    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) == SOCKET_ERROR) {
        fprintf(stderr, "Could not open UDP port %d (error %d). Is another program using it?\n",
                port, WSAGetLastError());
        return 1;
    }

    dash_init(&state);
    setup_console();
    SetConsoleCtrlHandler(on_ctrl_c, TRUE);

    for (;;) {
        /* Wait up to 20 ms for a packet, so the screen keeps redrawing
           (and the LEDs keep blinking) even when no data arrives. */
        fd_set readable;
        struct timeval timeout = { 0, 20 * 1000 };
        FD_ZERO(&readable);
        FD_SET(sock, &readable);

        if (select(0, &readable, NULL, NULL, &timeout) > 0) {
            int received = recvfrom(sock, (char *)buffer, sizeof(buffer), 0, NULL, NULL);
            if (received > 0 && dash_handle_packet(&state, buffer, (size_t)received) >= 0) {
                last_packet_at = GetTickCount();
            }
        }

        DWORD now = GetTickCount();
        if (now - last_draw >= REDRAW_MS) {
            draw(&state, port, now, last_packet_at);
            last_draw = now;
        }
    }
}
