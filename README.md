# MotoNav: Motorcycle Nav + Spotify Display

A small handlebar display for a motorcycle. An **ESP32-C3 Super Mini** drives a **2.0" ST7789 240x320 IPS** screen and shows Google Maps turn-by-turn directions and the current Spotify song, received from an Android phone over **Bluetooth Low Energy** through the **Chronos** app.

The phone does the heavy work (GPS, routing, music). The ESP32 only receives text and a 48x48 turn icon and draws them.

> **Status (2026-12-18): v1 works on the bench.** BLE link, turn arrows, distance, street name, ETA, Spotify title/artist and the clock all display correctly. Battery reading, temperature (NTC) protection, buttons and the enclosure are **not implemented yet**. See [Roadmap](#roadmap).

---

## Features

| Feature | Status |
| --- | --- |
| BLE connection to the Chronos app (Android) | Done |
| Google Maps turn arrow (48x48 icon drawn at 2x), distance to turn, street, ETA, trip distance/time | Done |
| Music: app name, title, artist, play/pause state (Spotify or any media app) | Done |
| Clock + date when no route is running (time synced from the phone) | Done |
| Flicker-free drawing (per-zone sprites, redraw only what changed) | Done |
| Debug counters on screen (`N` = nav packets, `M` = music packets) | Done |
| Backlight PWM | Done (fixed brightness) |
| Battery voltage reading + percentage + low-battery cutoff | Not started |
| NTC temperature sensing + heat dimming / shutdown | Not started |
| Buttons (play/pause, next, previous) | Not started |
| 3D-printed enclosure + handlebar mount | Not started |

## Hardware

| Part | Notes |
| --- | --- |
| ESP32-C3 Super Mini | USB-C, 4 MB flash, ceramic chip antenna |
| 2.0" IPS ST7789, 240x320 | 8 pins: VCC GND SCL SDA RES DC CS BLK |
| 18650 cell + holder, TP4056 USB-C module (with DW01A protection), slide switch | Planned power system, separate from the bike battery |
| 100k + 100k resistors, 10k NTC (B3950) + 10k resistor, 100 nF caps, 470-1000 uF cap | Planned for battery/NTC sensing |

### Pin map

| C3 pin | Connects to | Used in v1 |
| --- | --- | --- |
| GPIO4 | Display SCL (SPI clock) | Yes |
| GPIO6 | Display SDA (SPI MOSI) | Yes |
| GPIO7 | Display CS | Yes |
| GPIO5 | Display DC | Yes |
| GPIO10 | Display RES | Yes |
| GPIO20 | Display BLK (backlight PWM) | Yes |
| 3V3 / GND | Display VCC / GND | Yes |
| GPIO0 | Battery divider midpoint (100k/100k), ADC1_CH0 | Reserved |
| GPIO1 | NTC divider midpoint (10k/10k NTC), ADC1_CH1 | Reserved |
| GPIO9 | Onboard BOOT button: play/pause | Reserved |
| GPIO3 | Button: next track (INPUT_PULLUP) | Reserved |
| GPIO2 | Button: previous (strapping pin, needs 10k pull-up) | Reserved |
| GPIO8 | Onboard LED (active low) | Free |
| GPIO21 | Spare (toggles at boot, avoid for buttons) | Free |

## Software

| Component | Version | Why |
| --- | --- | --- |
| PlatformIO + pioarduino platform | 55.03.313 (Arduino-ESP32 core 3.3.13) | Pinned. pioarduino `stable` now points to core 4.0, which is untested here |
| [ChronosESP32](https://github.com/fbiego/chronos-esp32) | 1.9.1 | Chronos BLE protocol: navigation, music info, time |
| NimBLE-Arduino | 2.6.0 | BLE stack (dependency of ChronosESP32) |
| [LovyanGFX](https://github.com/lovyan03/LovyanGFX) | 1.3.1 | ST7789 driver + sprites, configured in code |

Build size: about 12% RAM (39 KB) and 24% flash.

### Project structure

```
platformio.ini      board, platform and library versions (all pinned)
src/
  config.h          pins, brightness, BLE name + TX power, layout, colours
  display.h         LovyanGFX class for the ST7789 on SPI2
  ble_link.h/.cpp   Chronos callbacks -> shared NavState (mutex + dirty flags)
  ui.h/.cpp         status bar, nav zone (arrow/distance/street/ETA or clock), music zone
  main.cpp          setup(), loop() at ~20 Hz, serial logging, heartbeat
```

Design rules that keep it stable:
- **BLE callbacks run in the NimBLE task.** They only copy data into `NavState` under a mutex and set dirty flags. They never draw and never `Serial.print` (printing from that task locked up the C3's USB serial with an interrupt-watchdog crash).
- `loop()` takes a snapshot, logs changes, and redraws only dirty zones, each into its own 8-bit sprite (about 77 KB total) pushed in one go.
- Sprites are pushed with `pushSprite(tft, x, y)`; default-constructed sprites have no parent display.

### Screen layout (portrait 240x320)

```
+--------------------------+  y=0
| o Phone  N12 M4    14:35 |  status bar (24 px)
+--------------------------+  y=24
| [arrow]     200 m        |
| [96x96]                  |  nav zone (200 px)
| Jl. Sudirman             |  or big clock when no route
| 14:52  5.2 km  12 min    |
+--------------------------+  y=224
| > Spotify                |
| Song title               |  music zone (96 px)
| Artist                   |
+--------------------------+  y=320
```

## Setup on a new computer

1. Install **VS Code** and the **PlatformIO IDE** extension.
2. Clone this repo and open the folder that contains `platformio.ini` (File > Open Folder).
3. Click **Upload** (arrow icon). The first build downloads the toolchain and libraries (about 1 GB, 5-15 min).
   - Windows: add `C:\Users\<you>\.platformio` and the project folder to Windows Defender exclusions, or builds are very slow and downloads can fail.
4. Open **Serial Monitor** (115200). Expected output:
   ```
   MotoNav starting
   [BLE] advertising as "MotoNav", MAC xx:xx:xx:xx:xx:xx
   [ALIVE] 5s  heap ...  BLE advertising
   ```

Flashing tips:
- Use a **good data cable**. A bad cable caused "Lost connection" / "device does not exist" errors mid-flash.
- If the port is not found: hold **BOOT**, plug in USB (or tap RESET), release BOOT, upload, then tap RESET.
- Close Serial Monitor before uploading. Never plug USB in while the battery switch is on (USB 5V and the battery would be tied together).

## Phone setup (Android, Chronos v3.9.3 tested)

1. Install **Chronos** from the Play Store (navigation needs v3.7.5+).
2. Grant **notification access**, Bluetooth (Nearby devices) and Location.
3. Pair **only from inside Chronos**: Watches > Pair New Devices > Search > MotoNav. Do not pair in Android Bluetooth settings.
4. In Chronos, ESP32 Manager settings: turn **Navigation** on.
5. Xiaomi / HyperOS (tested on Xiaomi 14T Pro, Android 15): Chronos app page > **Mulai otomatis** (Autostart) on, **Penghemat baterai > Tidak ada batasan**, **Izin lainnya**: allow all (start in background), and lock Chronos in recent apps.
6. Connect MotoNav first, then start Google Maps navigation and press **Mulai** (Start).

## Known issues and lessons learned

| Issue | Cause / fix |
| --- | --- |
| Nav data stops arriving on a new session; music still works | HyperOS stops Chronos's notification listener. Workaround: toggle Chronos notification access off/on before riding. Alternative: switch to Gadgetbridge (Bangle.js protocol), which needs a rewrite of `ble_link.cpp`. Not solved yet |
| BLE invisible or drops after 1-3 min when powered from laptop USB | Laptop USB power/noise upsets the C3 Super Mini's weak radio. Stable on a phone charger. TX power lowered to -3 dBm (`BLE_TX_DBM`). If it comes back: try the spare C3, or the 31 mm wire antenna mod |
| Crash: `Load access fault` in `push_sprite` | Fixed: sprites must be pushed with `pushSprite(tft, x, y)` |
| Crash: `Interrupt wdt timeout` in `hw_cdc_isr_handler` | Fixed: no `Serial.print` inside BLE callbacks; `Serial.setTxTimeoutMs(0)` |
| Upload fails mid-flash | Bad USB cable. Use a short, known-good data cable, no hub |
| Debugging crashes | Add `monitor_filters = esp32_exception_decoder` to `platformio.ini` to get file:line backtraces |

## Configuration (`src/config.h`)

| Setting | Default | Notes |
| --- | --- | --- |
| `TFT_SPI_HZ` | 40 MHz | Drop to 27 MHz if the picture shows noise |
| `TFT_INVERT` | true | Set false if colours look inverted |
| `BRIGHTNESS` | 255 | 0-255 |
| `BLE_NAME` | "MotoNav" | Name shown in Chronos |
| `BLE_TX_DBM` | -3 | Radio power in dBm |
| Rotation | `setRotation(0)` in `main.cpp` | Use 2 to flip upside down |

## Roadmap

1. **Battery reading** (`power.cpp`): `analogReadMilliVolts(0) * 2`, 16-sample average, percent table (4.15 V = 100%, 3.80 V = 50%, 3.50 V = 5% warning), deep sleep at 3.3 V, report to the phone with `watch.setBattery()`. Add 100 nF on GPIO0.
2. **Temperature / NTC** (`power.cpp`): B3950 equation on GPIO1; above 50 C cap backlight 50%, above 55 C backlight off, above 60 C deep sleep and recheck every 5 min, resume below 45 C.
3. **Buttons** (`buttons.cpp`): GPIO9 play/pause, GPIO3 next, GPIO2 previous via `watch.musicControl()`, debounced, glove-friendly.
4. **Battery power build**: TP4056 + 18650 + switch to the 5V pin, 470-1000 uF capacitor across 5V/GND, re-test BLE stability on battery.
5. **3D enclosure + mount** (separate design session): light-coloured PETG/ASA (not PLA), sun visor, sealed window, separate vented battery compartment, quarter-turn or 1" ball mount, vibration damping.
6. Optional: fix the HyperOS notification issue (Gadgetbridge firmware variant), auto brightness, nav timeout tuning.

## References

- ChronosESP32 library and `api.md`: https://github.com/fbiego/chronos-esp32
- LovyanGFX: https://github.com/lovyan03/LovyanGFX
- pioarduino platform: https://github.com/pioarduino/platform-espressif32
- Gadgetbridge navigation (possible alternative to Chronos): https://gadgetbridge.org/basics/integrations/navigation/
