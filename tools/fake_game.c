/*
 * tools/fake_game.c - pretends to be F1 23 so the dashboard can be tested
 * without starting the game.
 *
 * Simulates a car that accelerates through the gears, uses DRS on the
 * straight, brakes into a corner, and sometimes gets a yellow flag. It
 * sends the same packets the game does (car telemetry 60 times a second,
 * lap data and car status less often) to 127.0.0.1.
 *
 * Usage:  fake_game.exe [port] [seconds]      (defaults: 20777, run forever)
 */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <mmsystem.h>   /* timeBeginPeriod */

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>

#include "../src/f1_packets.h"

#define PLAYER_INDEX 3      /* not 0, to prove the dashboard reads the right car */
#define MAX_RPM      12500
#define IDLE_RPM     4000
#define LAP_LENGTH_S 88.0f

/* km/h per 1000 rpm in each gear (rough F1-like values). */
static const float KMH_PER_KRPM[9] = { 0, 8.0f, 10.5f, 13.0f, 15.5f, 18.0f, 20.5f, 23.0f, 25.5f };

typedef struct {
    int   gear;
    float rpm;
    float throttle, brake;
    int   drs;
    int   flag;            /* 0 none, 3 yellow */
    float lap_time;        /* seconds into the current lap */
    float last_lap;
    int   lap;
} Car;

static void fill_header(PacketHeader *h, uint8_t id, float session_time, uint32_t frame)
{
    memset(h, 0, sizeof(*h));
    h->m_packetFormat = F1_PACKET_FORMAT;
    h->m_gameYear = 23;
    h->m_gameMajorVersion = 1;
    h->m_packetVersion = 1;
    h->m_packetId = id;
    h->m_sessionUID = 0x1234567890ABCDEFull;
    h->m_sessionTime = session_time;
    h->m_frameIdentifier = frame;
    h->m_overallFrameIdentifier = frame;
    h->m_playerCarIndex = PLAYER_INDEX;
    h->m_secondaryPlayerCarIndex = 255;
}

/* One simulation step of dt seconds. The car follows a fixed 12-second
   pattern: 9 s flat out (DRS after 6 s), then 3 s of braking. */
static void simulate(Car *car, float t, float dt)
{
    float phase = (float)fmod(t, 12.0);
    int braking = phase >= 9.0f;

    car->throttle = braking ? 0.0f : 1.0f;
    car->brake = braking ? 0.9f : 0.0f;
    car->drs = !braking && phase >= 6.0f && car->gear >= 7;
    car->flag = ((int)(t / 24.0f) % 3 == 2) ? 3 : 0;   /* yellow every third cycle */

    if (braking) {
        car->rpm -= 9000.0f * dt;
        if (car->rpm < 8500.0f && car->gear > 3) {      /* downshift */
            car->rpm = car->rpm * KMH_PER_KRPM[car->gear] / KMH_PER_KRPM[car->gear - 1];
            car->gear--;
        }
    } else {
        car->rpm += (car->gear <= 3 ? 9000.0f : 4500.0f / (car->gear - 2)) * dt;
        if (car->rpm >= 12400.0f && car->gear < 8) {    /* upshift */
            car->rpm = car->rpm * KMH_PER_KRPM[car->gear] / KMH_PER_KRPM[car->gear + 1];
            car->gear++;
        }
    }
    if (car->rpm > MAX_RPM) car->rpm = MAX_RPM;
    if (car->rpm < IDLE_RPM) car->rpm = IDLE_RPM;

    car->lap_time += dt;
    if (car->lap_time >= LAP_LENGTH_S) {
        car->last_lap = car->lap_time;
        car->lap_time = 0;
        car->lap++;
    }
}

/* Same idea as the game: lights start at 10 500 rpm and are full at 12 300. */
static uint8_t rev_percent(float rpm)
{
    float p = (rpm - 10500.0f) / (12300.0f - 10500.0f) * 100.0f;
    if (p < 0) p = 0;
    if (p > 100) p = 100;
    return (uint8_t)p;
}

int main(int argc, char **argv)
{
    int port = (argc > 1) ? atoi(argv[1]) : F1_UDP_PORT;
    float run_for = (argc > 2) ? (float)atof(argv[2]) : 0.0f;
    WSADATA wsa;
    SOCKET sock;
    struct sockaddr_in to;
    Car car = { 1, IDLE_RPM, 0, 0, 0, 0, 0, 0, 1 };
    static PacketCarTelemetryData telemetry; /* static: big structs off the stack */
    static PacketCarStatusData status;
    static PacketLapData lapdata;
    uint32_t frame = 0;
    DWORD start;
    float previous_t = 0.0f;
    int i;

    WSAStartup(MAKEWORD(2, 2), &wsa);
    sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons((u_short)port);
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK); /* 127.0.0.1 */

    printf("Sending fake F1 23 telemetry to 127.0.0.1:%d (Ctrl+C to stop)\n", port);

    /* Windows normally sleeps in ~16 ms steps, so Sleep(16) can last 30 ms.
       Ask for 1 ms timer resolution so we really get about 60 frames/s. */
    timeBeginPeriod(1);
    start = GetTickCount();

    for (;;) {
        /* Advance the simulation by the real time that passed, so the car
           moves at the right speed even if a frame comes late. */
        float t = (GetTickCount() - start) / 1000.0f;
        if (run_for > 0 && t >= run_for) break;
        simulate(&car, t, t - previous_t);
        previous_t = t;

        /* Car telemetry: every frame (60 Hz). Other cars get junk values. */
        memset(&telemetry, 0, sizeof(telemetry));
        fill_header(&telemetry.m_header, F1_PACKET_CAR_TELEMETRY, t, frame);
        for (i = 0; i < F1_MAX_CARS; i++) {
            telemetry.m_carTelemetryData[i].m_speed = 999;
            telemetry.m_carTelemetryData[i].m_gear = 8;
        }
        CarTelemetryData *me = &telemetry.m_carTelemetryData[PLAYER_INDEX];
        me->m_speed = (uint16_t)(car.rpm / 1000.0f * KMH_PER_KRPM[car.gear]);
        me->m_throttle = car.throttle;
        me->m_brake = car.brake;
        me->m_gear = (int8_t)car.gear;
        me->m_engineRPM = (uint16_t)car.rpm;
        me->m_drs = (uint8_t)car.drs;
        me->m_revLightsPercent = rev_percent(car.rpm);
        telemetry.m_suggestedGear = 0;
        sendto(sock, (const char *)&telemetry, sizeof(telemetry), 0, (struct sockaddr *)&to, sizeof(to));

        /* Lap data: 20 Hz. */
        if (frame % 3 == 0) {
            memset(&lapdata, 0, sizeof(lapdata));
            fill_header(&lapdata.m_header, F1_PACKET_LAP_DATA, t, frame);
            LapData *lap = &lapdata.m_lapData[PLAYER_INDEX];
            lap->m_currentLapTimeInMS = (uint32_t)(car.lap_time * 1000);
            lap->m_lastLapTimeInMS = (uint32_t)(car.last_lap * 1000);
            lap->m_currentLapNum = (uint8_t)car.lap;
            lap->m_carPosition = 5;
            lap->m_currentLapInvalid = car.lap_time > 70.0f; /* "track limits" late in the lap */
            sendto(sock, (const char *)&lapdata, sizeof(lapdata), 0, (struct sockaddr *)&to, sizeof(to));
        }

        /* Car status: 10 Hz. */
        if (frame % 6 == 0) {
            memset(&status, 0, sizeof(status));
            fill_header(&status.m_header, F1_PACKET_CAR_STATUS, t, frame);
            CarStatusData *st = &status.m_carStatusData[PLAYER_INDEX];
            st->m_maxRPM = MAX_RPM;
            st->m_idleRPM = IDLE_RPM;
            st->m_maxGears = 8;
            st->m_drsAllowed = car.gear >= 7;
            st->m_vehicleFiaFlags = (int8_t)car.flag;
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
