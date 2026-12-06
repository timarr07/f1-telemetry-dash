/*
 * f1_packets.h - F1 23 UDP telemetry packet layouts.
 *
 * The game sends binary UDP packets (default port 20777). Every packet
 * starts with the same 29-byte header; m_packetId says which kind of
 * packet follows. We only define the three packets the dashboard needs.
 *
 * Layouts follow EA's published "F1 23 UDP Specification" (packet format
 * 2023). Field names keep EA's m_ prefix so they are easy to look up there.
 *
 * Two things matter when reading raw bytes into a struct:
 *  1. Packing: by default the compiler inserts padding bytes so fields are
 *     aligned (e.g. a float on a 4-byte boundary). The game sends the data
 *     with no padding, so we force 1-byte packing with #pragma pack.
 *  2. Byte order: the data is little-endian. Both x86 PCs and the ESP32
 *     are little-endian too, so the bytes can be used as they are.
 *
 * The _Static_assert lines check the struct sizes at compile time: if a
 * field is wrong, the program does not even compile.
 */
#ifndef F1_PACKETS_H
#define F1_PACKETS_H

#include <stdint.h>

#define F1_UDP_PORT        20777
#define F1_PACKET_FORMAT   2023
#define F1_MAX_CARS        22

/* Values of PacketHeader.m_packetId that we use. */
enum {
    F1_PACKET_LAP_DATA      = 2,
    F1_PACKET_CAR_TELEMETRY = 6,
    F1_PACKET_CAR_STATUS    = 7,
};

#pragma pack(push, 1)

typedef struct {
    uint16_t m_packetFormat;            /* 2023 */
    uint8_t  m_gameYear;                /* 23 */
    uint8_t  m_gameMajorVersion;
    uint8_t  m_gameMinorVersion;
    uint8_t  m_packetVersion;
    uint8_t  m_packetId;                /* which packet this is, see enum above */
    uint64_t m_sessionUID;
    float    m_sessionTime;             /* seconds since the session started */
    uint32_t m_frameIdentifier;
    uint32_t m_overallFrameIdentifier;
    uint8_t  m_playerCarIndex;          /* index of OUR car in the arrays below */
    uint8_t  m_secondaryPlayerCarIndex; /* 255 if there is no second player */
} PacketHeader;

/* ---------- Packet 6: car telemetry (sent up to 60 times a second) ---------- */
typedef struct {
    uint16_t m_speed;                   /* km/h */
    float    m_throttle;                /* 0.0 - 1.0 */
    float    m_steer;                   /* -1.0 (full left) - 1.0 (full right) */
    float    m_brake;                   /* 0.0 - 1.0 */
    uint8_t  m_clutch;                  /* 0 - 100 */
    int8_t   m_gear;                    /* -1 = reverse, 0 = neutral, 1-8 */
    uint16_t m_engineRPM;
    uint8_t  m_drs;                     /* 0 = off, 1 = on (flap open) */
    uint8_t  m_revLightsPercent;        /* 0 - 100, the game's own shift light level */
    uint16_t m_revLightsBitValue;       /* bit 0 = leftmost LED ... bit 14 = rightmost */
    uint16_t m_brakesTemperature[4];    /* celsius; order: RL, RR, FL, FR */
    uint8_t  m_tyresSurfaceTemperature[4];
    uint8_t  m_tyresInnerTemperature[4];
    uint16_t m_engineTemperature;
    float    m_tyresPressure[4];        /* PSI */
    uint8_t  m_surfaceType[4];
} CarTelemetryData;

typedef struct {
    PacketHeader     m_header;
    CarTelemetryData m_carTelemetryData[F1_MAX_CARS];
    uint8_t          m_mfdPanelIndex;
    uint8_t          m_mfdPanelIndexSecondaryPlayer;
    int8_t           m_suggestedGear;   /* 1-8, 0 = no suggestion */
} PacketCarTelemetryData;

/* ---------- Packet 7: car status ---------- */
typedef struct {
    uint8_t  m_tractionControl;
    uint8_t  m_antiLockBrakes;
    uint8_t  m_fuelMix;
    uint8_t  m_frontBrakeBias;
    uint8_t  m_pitLimiterStatus;
    float    m_fuelInTank;
    float    m_fuelCapacity;
    float    m_fuelRemainingLaps;
    uint16_t m_maxRPM;                  /* rev limiter, used for the shift light */
    uint16_t m_idleRPM;
    uint8_t  m_maxGears;
    uint8_t  m_drsAllowed;              /* 0 = not allowed, 1 = allowed */
    uint16_t m_drsActivationDistance;   /* metres until DRS can be used, 0 = n/a */
    uint8_t  m_actualTyreCompound;
    uint8_t  m_visualTyreCompound;
    uint8_t  m_tyresAgeLaps;
    int8_t   m_vehicleFiaFlags;         /* -1 unknown, 0 none, 1 green, 2 blue, 3 yellow */
    float    m_enginePowerICE;
    float    m_enginePowerMGUK;
    float    m_ersStoreEnergy;          /* joules */
    uint8_t  m_ersDeployMode;
    float    m_ersHarvestedThisLapMGUK;
    float    m_ersHarvestedThisLapMGUH;
    float    m_ersDeployedThisLap;
    uint8_t  m_networkPaused;
} CarStatusData;

typedef struct {
    PacketHeader  m_header;
    CarStatusData m_carStatusData[F1_MAX_CARS];
} PacketCarStatusData;

/* ---------- Packet 2: lap data ---------- */
typedef struct {
    uint32_t m_lastLapTimeInMS;
    uint32_t m_currentLapTimeInMS;
    uint16_t m_sector1TimeInMS;
    uint8_t  m_sector1TimeMinutes;
    uint16_t m_sector2TimeInMS;
    uint8_t  m_sector2TimeMinutes;
    uint16_t m_deltaToCarInFrontInMS;
    uint16_t m_deltaToRaceLeaderInMS;
    float    m_lapDistance;             /* metres along the current lap */
    float    m_totalDistance;
    float    m_safetyCarDelta;
    uint8_t  m_carPosition;
    uint8_t  m_currentLapNum;
    uint8_t  m_pitStatus;
    uint8_t  m_numPitStops;
    uint8_t  m_sector;                  /* 0, 1, 2 */
    uint8_t  m_currentLapInvalid;       /* 1 = invalid (track limits etc.) */
    uint8_t  m_penalties;
    uint8_t  m_totalWarnings;
    uint8_t  m_cornerCuttingWarnings;
    uint8_t  m_numUnservedDriveThroughPens;
    uint8_t  m_numUnservedStopGoPens;
    uint8_t  m_gridPosition;
    uint8_t  m_driverStatus;
    uint8_t  m_resultStatus;
    uint8_t  m_pitLaneTimerActive;
    uint16_t m_pitLaneTimeInLaneInMS;
    uint16_t m_pitStopTimerInMS;
    uint8_t  m_pitStopShouldServePen;
} LapData;

typedef struct {
    PacketHeader m_header;
    LapData      m_lapData[F1_MAX_CARS];
    uint8_t      m_timeTrialPBCarIdx;
    uint8_t      m_timeTrialRivalCarIdx;
} PacketLapData;

#pragma pack(pop)

/* C11 spells it _Static_assert, C++ spells it static_assert. */
#ifdef __cplusplus
#define _Static_assert static_assert
#endif

/* Sizes from the official spec. A mismatch means a field above is wrong. */
_Static_assert(sizeof(PacketHeader) == 29, "PacketHeader must be 29 bytes");
_Static_assert(sizeof(CarTelemetryData) == 60, "CarTelemetryData must be 60 bytes");
_Static_assert(sizeof(PacketCarTelemetryData) == 1352, "Car telemetry packet must be 1352 bytes");
_Static_assert(sizeof(CarStatusData) == 55, "CarStatusData must be 55 bytes");
_Static_assert(sizeof(PacketCarStatusData) == 1239, "Car status packet must be 1239 bytes");
_Static_assert(sizeof(LapData) == 50, "LapData must be 50 bytes");
_Static_assert(sizeof(PacketLapData) == 1131, "Lap data packet must be 1131 bytes");

#endif /* F1_PACKETS_H */
