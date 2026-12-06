/*
 * sim.c - simulated F1 car (see sim.h).
 *
 * The car follows a fixed 12-second pattern: 9 s flat out through the
 * gears (DRS after 6 s), then 3 s of braking and downshifting. Every third
 * minute-ish cycle it gets a yellow flag, and late in each lap the lap is
 * marked invalid, so every part of the dashboard gets exercised.
 */
#include "sim.h"

#include <math.h>
#include <string.h>

#define LAP_LENGTH_S 88.0f

/* km/h per 1000 rpm in each gear (rough F1-like values). */
static const float KMH_PER_KRPM[9] = { 0, 8.0f, 10.5f, 13.0f, 15.5f, 18.0f, 20.5f, 23.0f, 25.5f };

void sim_init(SimCar *car)
{
    memset(car, 0, sizeof(*car));
    car->gear = 1;
    car->rpm = SIM_IDLE_RPM;
    car->lap = 1;
}

void sim_step(SimCar *car, float t, float dt)
{
    float phase = fmodf(t, 12.0f);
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
    if (car->rpm > SIM_MAX_RPM) car->rpm = SIM_MAX_RPM;
    if (car->rpm < SIM_IDLE_RPM) car->rpm = SIM_IDLE_RPM;

    car->lap_time += dt;
    if (car->lap_time >= LAP_LENGTH_S) {
        car->last_lap = car->lap_time;
        car->lap_time = 0;
        car->lap++;
    }
}

static void fill_header(PacketHeader *h, uint8_t id, float t, uint32_t frame)
{
    memset(h, 0, sizeof(*h));
    h->m_packetFormat = F1_PACKET_FORMAT;
    h->m_gameYear = 23;
    h->m_gameMajorVersion = 1;
    h->m_packetVersion = 1;
    h->m_packetId = id;
    h->m_sessionUID = 0x1234567890ABCDEFull;
    h->m_sessionTime = t;
    h->m_frameIdentifier = frame;
    h->m_overallFrameIdentifier = frame;
    h->m_playerCarIndex = SIM_PLAYER_INDEX;
    h->m_secondaryPlayerCarIndex = 255;
}

/* Like the game: lights start at 10 500 rpm and are full at 12 300. */
static uint8_t rev_percent(float rpm)
{
    float p = (rpm - 10500.0f) / (12300.0f - 10500.0f) * 100.0f;
    if (p < 0) p = 0;
    if (p > 100) p = 100;
    return (uint8_t)p;
}

void sim_fill_telemetry(const SimCar *car, float t, uint32_t frame, PacketCarTelemetryData *out)
{
    int i;
    memset(out, 0, sizeof(*out));
    fill_header(&out->m_header, F1_PACKET_CAR_TELEMETRY, t, frame);
    for (i = 0; i < F1_MAX_CARS; i++) {
        out->m_carTelemetryData[i].m_speed = 999;
        out->m_carTelemetryData[i].m_gear = 8;
    }
    CarTelemetryData *me = &out->m_carTelemetryData[SIM_PLAYER_INDEX];
    me->m_speed = (uint16_t)(car->rpm / 1000.0f * KMH_PER_KRPM[car->gear]);
    me->m_throttle = car->throttle;
    me->m_brake = car->brake;
    me->m_gear = (int8_t)car->gear;
    me->m_engineRPM = (uint16_t)car->rpm;
    me->m_drs = (uint8_t)car->drs;
    me->m_revLightsPercent = rev_percent(car->rpm);
    out->m_suggestedGear = 0;
}

void sim_fill_lap_data(const SimCar *car, float t, uint32_t frame, PacketLapData *out)
{
    memset(out, 0, sizeof(*out));
    fill_header(&out->m_header, F1_PACKET_LAP_DATA, t, frame);
    LapData *lap = &out->m_lapData[SIM_PLAYER_INDEX];
    lap->m_currentLapTimeInMS = (uint32_t)(car->lap_time * 1000);
    lap->m_lastLapTimeInMS = (uint32_t)(car->last_lap * 1000);
    lap->m_currentLapNum = (uint8_t)car->lap;
    lap->m_carPosition = 5;
    lap->m_currentLapInvalid = car->lap_time > 70.0f;   /* "track limits" late in the lap */
}

void sim_fill_status(const SimCar *car, float t, uint32_t frame, PacketCarStatusData *out)
{
    memset(out, 0, sizeof(*out));
    fill_header(&out->m_header, F1_PACKET_CAR_STATUS, t, frame);
    CarStatusData *st = &out->m_carStatusData[SIM_PLAYER_INDEX];
    st->m_maxRPM = SIM_MAX_RPM;
    st->m_idleRPM = SIM_IDLE_RPM;
    st->m_maxGears = 8;
    st->m_drsAllowed = car->gear >= 7;
    st->m_vehicleFiaFlags = (int8_t)car->flag;
}
