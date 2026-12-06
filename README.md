# F1 Telemetry Dash

A race dashboard driven by live UDP telemetry from the **F1 23** game, written in C: F1-style shift lights, flag warnings, gear, speed, DRS and lap times.

**Status:** the PC version works and is tested with the real game. The **ESP32** version (WS2812B LED strip + SSD1306 OLED) runs in the Wokwi simulator; real hardware is next.

**[▶ Try the ESP32 version in your browser (Wokwi)](https://wokwi.com/projects/482656813308123137)** - no hardware or install needed, just press Play.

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

- **Portable core.** [`src/dash.c`](src/dash.c), [`src/sim.c`](src/sim.c) and [`src/f1_packets.h`](src/f1_packets.h) contain no sockets, printing or hardware code, so the same files run unchanged on the PC and on the ESP32. Only the platform layer ([`pc/main.c`](pc/main.c) or [`esp32/sketch.ino`](esp32/sketch.ino)) differs.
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

`fake_game.exe [port] [seconds] [ip]` sends to `127.0.0.1:20777` by default; give an IP to send to another device, for example an ESP32 on your network.

## ESP32 version

[`esp32/sketch.ino`](esp32/sketch.ino) shows the shift lights on a 16-LED WS2812B strip and gear, speed, RPM, DRS, flags and lap time on a 128x64 SSD1306 OLED. It uses the same `dash.c` parser as the PC version.

| Part | ESP32 pin |
|---|---|
| LED strip DIN (through a 330 ohm resistor) | GPIO 4 |
| LED strip 5V / GND | 5V / GND |
| OLED SDA / SCL | GPIO 21 / GPIO 22 |
| OLED VCC / GND | 3V3 / GND |

Set `DEMO_MODE` at the top of the sketch:

- `1` (default): a simulated car runs on the ESP32 itself and its packets go through the real parser. Use this in Wokwi, which cannot receive UDP from your PC.
- `0`: joins your Wi-Fi (fill in `WIFI_SSID` and `WIFI_PASSWORD`) and listens for the game on port 20777. The serial monitor and the OLED show the IP address to enter in the game's telemetry settings.

**Try it in Wokwi:** open the [ready-made project](https://wokwi.com/projects/482656813308123137) and press Play. To set it up yourself instead, create a new ESP32 project at [wokwi.com](https://wokwi.com), replace `sketch.ino` and `diagram.json` with the ones in `esp32/`, add `libraries.txt`, add `dash.h`, `dash.c`, `sim.h`, `sim.c` and `f1_packets.h` from `src/` as new files, then press Play. The LEDs light up once the simulated car passes 10500 rpm.

## Project structure

```
src/f1_packets.h    F1 23 packet layouts (header, car telemetry, car status, lap data)
src/dash.h, dash.c  packet parsing + shift light logic (portable, reused on ESP32)
src/sim.h, sim.c    simulated car that builds real F1 23 packets (fake_game + ESP32 demo)
pc/main.c           Windows UDP listener and terminal dashboard
esp32/              ESP32 sketch, Wokwi wiring diagram and library list
tools/fake_game.c   simulated game for testing
tests/test_dash.c   unit tests
build.bat           build script
```

## Roadmap

- [x] Parse F1 23 UDP telemetry on the PC
- [x] Shift light logic + terminal preview
- [x] Game simulator and unit tests
- [x] ESP32 port: Wi-Fi + UDP, plus a demo mode
- [x] WS2812B LED strip (with a brightness limit to stay within USB power)
- [x] OLED display: gear, speed, DRS
- [x] Runs in the Wokwi simulator
- [ ] Build it on real hardware
- [ ] Enclosure

---

Packet layouts follow EA's public F1 23 UDP specification. Unofficial hobby project, not affiliated with EA, Codemasters or Formula 1.
