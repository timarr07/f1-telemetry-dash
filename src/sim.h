/*
 * sim.h - a simulated F1 car that produces real F1 23 packets.
 *
 * Used to test without the game: tools/fake_game.c sends these packets
 * over UDP, and the ESP32 "demo mode" feeds them straight into the parser.
 * Plain C, no platform code.
 */
#ifndef SIM_H
#define SIM_H

#include <stdint.h>
#include "f1_packets.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SIM_PLAYER_INDEX 3   /* not 0, to prove the parser reads the right car */
#define SIM_MAX_RPM      12500
#define SIM_IDLE_RPM     4000

typedef struct {
    int   gear;
    float rpm;
    float throttle, brake;
    int   drs;
    int   flag;            /* 0 none, 3 yellow */
    float lap_time;        /* seconds into the current lap */
    float last_lap;
    int   lap;
} SimCar;

void sim_init(SimCar *car);

/* Advances the car by dt seconds; t is the total time since the start. */
void sim_step(SimCar *car, float t, float dt);

/* Fill a packet the way the game would. Other cars get obviously wrong
   values, so reading the wrong car shows up immediately. */
void sim_fill_telemetry(const SimCar *car, float t, uint32_t frame, PacketCarTelemetryData *out);
void sim_fill_lap_data(const SimCar *car, float t, uint32_t frame, PacketLapData *out);
void sim_fill_status(const SimCar *car, float t, uint32_t frame, PacketCarStatusData *out);

#ifdef __cplusplus
}
#endif

#endif /* SIM_H */
