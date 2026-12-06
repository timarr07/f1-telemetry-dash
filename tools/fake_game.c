/*
 * tools/fake_game.c - pretends to be F1 23 so the dashboard can be tested
 * without starting the game.
 *
 * Runs the simulated car from src/sim.c and sends the same packets the
 * game does (car telemetry 60 times a second, lap data 20, car status 10).
 * By default to this PC; give an IP address to send to an ESP32 instead.
 *
 * Usage:  fake_game.exe [port] [seconds] [ip]
 *         defaults: 20777, run forever, 127.0.0.1
 *         e.g. fake_game.exe 20777 0 192.168.1.50
 */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <mmsystem.h>   /* timeBeginPeriod */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/sim.h"

int main(int argc, char **argv)
{
    int port = (argc > 1) ? atoi(argv[1]) : F1_UDP_PORT;
    float run_for = (argc > 2) ? (float)atof(argv[2]) : 0.0f;
    const char *ip = (argc > 3) ? argv[3] : "127.0.0.1";
    WSADATA wsa;
    SOCKET sock;
    struct sockaddr_in to;
    SimCar car;
    static PacketCarTelemetryData telemetry; /* static: big structs off the stack */
    static PacketCarStatusData status;
    static PacketLapData lapdata;
    uint32_t frame = 0;
    DWORD start;
    float previous_t = 0.0f;

    WSAStartup(MAKEWORD(2, 2), &wsa);
    sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons((u_short)port);
    to.sin_addr.s_addr = inet_addr(ip);
    if (to.sin_addr.s_addr == INADDR_NONE) {
        fprintf(stderr, "Not a valid IPv4 address: %s\n", ip);
        return 1;
    }

    sim_init(&car);
    printf("Sending fake F1 23 telemetry to %s:%d (Ctrl+C to stop)\n", ip, port);

    /* Windows normally sleeps in ~16 ms steps, so Sleep(16) can last 30 ms.
       Ask for 1 ms timer resolution so we really get about 60 frames/s. */
    timeBeginPeriod(1);
    start = GetTickCount();

    for (;;) {
        /* Advance the simulation by the real time that passed, so the car
           moves at the right speed even if a frame comes late. */
        float t = (GetTickCount() - start) / 1000.0f;
        if (run_for > 0 && t >= run_for) break;
        sim_step(&car, t, t - previous_t);
        previous_t = t;

        sim_fill_telemetry(&car, t, frame, &telemetry);
        sendto(sock, (const char *)&telemetry, sizeof(telemetry), 0, (struct sockaddr *)&to, sizeof(to));

        if (frame % 3 == 0) {
            sim_fill_lap_data(&car, t, frame, &lapdata);
            sendto(sock, (const char *)&lapdata, sizeof(lapdata), 0, (struct sockaddr *)&to, sizeof(to));
        }
        if (frame % 6 == 0) {
            sim_fill_status(&car, t, frame, &status);
            sendto(sock, (const char *)&status, sizeof(status), 0, (struct sockaddr *)&to, sizeof(to));
        }

        frame++;
        Sleep(16); /* about 60 frames per second */
    }

    timeEndPeriod(1);
    closesocket(sock);
    WSACleanup();
    return 0;
}
