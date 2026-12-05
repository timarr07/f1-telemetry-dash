# F1 Telemetry Dash

A race dashboard driven by live UDP telemetry from the **F1 23** game, written in C: F1-style shift lights, flag warnings, gear, speed, DRS and lap times.

**Status:** the PC version works and is tested with the real game: it receives the game's telemetry and shows the LED bar and dashboard in the terminal. **Next:** port it to an **ESP32** with a real WS2812B LED strip and an OLED display.

![F1 23 running next to the terminal dashboard: the LED bar matches the rev lights on the in-game steering wheel](docs/screenshot.png)

The terminal version of the same dashboard:

```
F1 Telemetry Dash - PC preview    (UDP port 20777, Ctrl+C to quit)

   ● ● ● ● ● ● ● ● ● ● ● ● ○ ○ ○        <- green / red / blue, blinks at the shift point

   GEAR  6                  SPEED 245 km/h   RPM 11977 / 12500

   THROTTLE [####################] 100%    BRAKE [--------------------]   0%

   DRS   AVAILABLE      FLAG  none

   LAP 3   P5   current 0:42.316   last 1:28.004
```

## How it works

1. With UDP telemetry turned on, F1 23 sends binary packets over the network up to 60 times a second (car telemetry, lap data, car status and more).
2. The program listens on UDP port 20777 and reads each packet's 29-byte header to find out what type it is.
3. For the three packet types it needs, it copies the **player's car** out of the 22-car array and updates a small `DashState` struct.
4. The shift light logic turns the game's rev-light percentage into LED colours, F1 style: green, then red, then blue; at the shift point every LED blinks.

### Embedded-minded design

- **Portable core.** [`src/dash.c`](src/dash.c) and [`src/f1_packets.h`](src/f1_packets.h) contain no sockets, printing or hardware code, so the same files will run unchanged on the ESP32. Only the platform layer ([`pc/main.c`](pc/main.c)) gets replaced.
- **Exact binary layouts.** The packet structs use `#pragma pack(1)` to match the game's byte layout, and `_Static_assert` checks every struct size against the official spec at compile time.
- **Safe reads.** Data is copied out of the receive buffer with `memcpy` instead of casting pointers, because reading a `float` from an unaligned address can crash some microcontrollers.
- **Defensive parsing.** Packets from other game years, truncated packets and unknown packet types are rejected without reading past the end of the buffer.
- **No dynamic memory.** No `malloc` anywhere, which matters on small devices.

## Build

Needs GCC (MinGW-w64) on Windows.

```
build.bat
```

This builds three programs into `build/` and runs the tests:

| Program | What it does |
|---|---|
| `telemetry_dash.exe` | The dashboard. Listens for telemetry and draws it in the terminal. |
| `fake_game.exe` | Pretends to be F1 23 and sends simulated telemetry, for testing without the game. |
| `test_dash.exe` | Automatic tests for the parser and the shift light logic. |

## Run

**With the game:** in F1 23 open *Settings → Telemetry Settings* and set:

| Setting | Value |
|---|---|
| UDP Telemetry | On |
| UDP Broadcast Mode | Off |
| UDP IP Address | `127.0.0.1` (when the dashboard runs on the same PC) |
| UDP Port | `20777` |
| UDP Send Rate | 60 Hz |
| UDP Format | 2023 |

Then start `build\telemetry_dash.exe` and drive.

**Without the game:** start `build\telemetry_dash.exe` in one terminal and `build\fake_game.exe` in another.

## Project structure

```
src/f1_packets.h    F1 23 packet layouts (header, car telemetry, car status, lap data)
src/dash.h, dash.c  packet parsing + shift light logic (portable, reused on ESP32)
pc/main.c           Windows UDP listener and terminal dashboard
tools/fake_game.c   simulated game for testing
tests/test_dash.c   unit tests
build.bat           build script
```

## Roadmap

- [x] Parse F1 23 UDP telemetry on the PC
- [x] Shift light logic + terminal preview
- [x] Game simulator and unit tests
- [ ] ESP32 port: Wi-Fi + UDP
- [ ] WS2812B LED strip (with a brightness limit to stay within USB power)
- [ ] OLED display: gear, speed, DRS
- [ ] Enclosure

---

Packet layouts follow EA's public F1 23 UDP specification. Unofficial hobby project, not affiliated with EA, Codemasters or Formula 1.
