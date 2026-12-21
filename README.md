# MotoNav: Motorcycle Nav + Spotify Display

A small handlebar display for a motorcycle. An **ESP32-C3 Super Mini** drives a **2.0" ST7789 240x320 IPS** screen and shows Google Maps turn-by-turn directions and the current Spotify song, received from an Android phone over **Bluetooth Low Energy** through the **Chronos** app.

The phone does the heavy work (GPS, routing, music). The ESP32 only receives text and a 48x48 turn icon and draws them.

> **Status (2026-12-18): v1 works on the bench.** BLE link, turn arrows, distance, street name, ETA, Spotify title/artist and the clock all display correctly. Battery SOC estimation is implemented (needs on-bike testing). Temperature (NTC) protection, buttons and the enclosure are **not implemented yet**. See [Roadmap](#roadmap).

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
| Battery voltage reading + percentage + low-battery cutoff | Done (untested on battery) |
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
| GPIO0 | Battery divider midpoint (100k/100k), ADC1_CH0 | Yes |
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

Build size: about 12% RAM (39 KB) and 25% flash.

### Project structure

```
platformio.ini      board, platform and library versions (all pinned)
src/
  config.h          pins, brightness, BLE name + TX power, layout, colours
  display.h         LovyanGFX class for the ST7789 on SPI2
  ble_link.h/.cpp   Chronos callbacks -> shared NavState (mutex + dirty flags)
  power.h/.cpp      battery voltage, SOC %, low-battery warning + deep-sleep cutoff
  ui.h/.cpp         status bar, nav zone (arrow/distance/street/ETA or clock), music zone
  main.cpp          setup(), loop() at ~20 Hz, serial logging, heartbeat
```

Design rules that keep it stable:
- **BLE callbacks run in the NimBLE task.** They only copy data into `NavState` under a mutex and set dirty flags. They never draw and never `Serial.print` (printing from that task locked up the C3's USB serial with an interrupt-watchdog crash).
- `loop()` takes a snapshot, logs changes, and redraws only dirty zones, each into its own 8-bit sprite (about 77 KB total) pushed in one go.
- Sprites are pushed with `pushSprite(tft, x, y)`; default-constructed sprites have no parent display.

### Battery SOC estimation (`power.cpp`)

SOC (state of charge) is **estimated from the cell voltage**. An 18650's voltage drops in a known shape as it empties, so a voltage-to-percent table gives a usable estimate without a fuel-gauge chip.

#### 1. Hardware path

```
18650 (+) --[100k]--+--[100k]-- GND
                    |
                  GPIO0 (ADC1_CH0)
```

The two equal resistors halve the voltage, so a full cell (4.2 V) shows up as 2.1 V on the pin. The C3's ADC is accurate up to about 2.5 V with 11 dB attenuation, so a full cell stays inside that range. The divider draws only about 21 uA from the cell.

#### 2. Boot check: `powerBegin()`, first thing in `setup()`

- Releases the GPIO20 (backlight) hold left over from a previous deep sleep.
- Sets the ADC to 12-bit, 11 dB attenuation.
- Takes one reading. If a battery is present but below `BAT_RESUME_MV` (3.45 V), it goes **straight back to deep sleep** before the display or BLE is started. This is how a low-battery wake-up (every 5 min) checks the cell without lighting the screen.
- Otherwise it seeds the filter with this reading, so the first value shown on screen is correct instead of rising from 0.

#### 3. Sampling: `readCellMV()`, once per second from `powerUpdate()`

```
cell_mV = average of 16 x analogReadMilliVolts(GPIO0)  x  BAT_DIVIDER (2.0)  x  BAT_CAL
```

- `analogReadMilliVolts()` uses the factory ADC calibration stored in the chip's eFuses, so it returns millivolts rather than raw counts.
- Averaging 16 readings removes most of the ADC's random noise.
- `BAT_CAL` corrects for resistor tolerance and ADC offset. Measure the cell with a multimeter, then set `BAT_CAL = multimeter_V / logged_V`.

#### 4. Filtering: exponential moving average

```
filtMV = filtMV + 0.12 * (newReading - filtMV)
```

Each new reading moves the filtered value 12% of the way towards it. At one reading per second, that is a time constant of about 8 seconds. Short dips are smoothed out, for example when BLE transmits, the backlight draws current or the bike vibrates the contacts. A real drop in charge still shows within about 30 seconds.

#### 5. Voltage to percent: `mvToPct()`

A lookup table of points on an 18650 discharge curve (at light load):

| Voltage | 4.15 | 4.10 | 4.00 | 3.90 | 3.80 | 3.70 | 3.60 | 3.50 | 3.40 | 3.30 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| % | 100 | 94 | 83 | 71 | 50 | 30 | 15 | 5 | 2 | 0 |

Between two points it interpolates linearly. Example for 3.85 V: halfway between 3.90 V (71%) and 3.80 V (50%), so `50 + 0.5 x (71 - 50) = 60.5`, which rounds to **61%**. Above 4.15 V is 100% and below 3.30 V is 0%.

The curve is not linear. The cell spends most of its capacity on a flat "plateau" between 3.6 and 3.9 V, which is why the percentage changes quickly there.

#### 6. Display hysteresis

The shown percent only updates when the new value differs by **2% or more** (or reaches 0 or 100). This stops the display flickering between, for example, 49% and 50% when the voltage sits on a boundary.

#### 7. Flags

| Flag | Condition | Effect |
| --- | --- | --- |
| `present` | filtered voltage >= 2.5 V (`BAT_ABSENT_MV`) | If false (no cell, USB bench power), the status bar shows "USB" and the cutoff is disabled |
| `low` | percent <= 15 (`BAT_LOW_PCT`) | Battery icon and percent turn red |
| `warn` | filtered voltage < 3.5 V (`BAT_WARN_MV`), about 5% | Clock screen shows "LOW BATTERY - charge soon" |

#### 8. Cutoff: `powerShutdown()`

- The cutoff check uses the **raw 16-sample average** (not the filter), but it only triggers after **10 consecutive seconds** below 3.30 V (`BAT_CUTOFF_MV`, `BAT_CUTOFF_S`). A single sag under load does not shut the device down.
- Shutdown sequence: show "Battery empty" for 3 s, set the backlight to 0, put the panel to sleep (`tft.sleep()`), then drive GPIO20 low and **hold it**. The hold matters because many of these displays pull BLK up, and a floating pin would turn the backlight on during sleep.
- Deep sleep with a 5-minute timer wake (`BAT_RECHECK_MIN`). On each wake, the boot check in step 2 decides whether to sleep again or start normally.
- The thresholds are deliberately different: sleep below 3.30 V, resume only above 3.45 V. A Li-ion cell's voltage rises once the load is removed. If both thresholds were 3.30 V, the device would boot, sag, shut down, recover and loop. The gap prevents that.

#### 9. How it reaches the screen and phone (`main.cpp`)

```
loop()
  powerUpdate()   -> true when present / pct / low / warn changed
    -> Serial "[BAT] 3987 mV  82%"
    -> watch.setBattery(pct)            battery level shown in the Chronos app
    -> uiDraw(view, clockTick, true)    redraws the status bar (and the clock screen, if no route is running)
```

`ui.cpp` reads the values with `powerInfo()`. `drawBattery()` draws a 20x10 outline with a terminal nub, a fill bar `(16 px x pct / 100)` (green, or red when low) and the percent text. All of this runs in `loop()`, never in the BLE task, which follows the design rules above.

#### Limitations

- **Load sag:** voltage under load reads lower than the resting voltage, so the percent can drop a few points when the backlight is on and recover when it is off. The filter hides most of this.
- **Charging:** while the TP4056 is charging, the pin sees the charger's voltage (up to 4.2 V), so the display reads high. Charging detection needs the TP4056 CHRG pin wired to a GPIO.
- **Accuracy:** expect about ±5-10%. Cells differ, and the curve changes with age and temperature. For better accuracy, adjust the table in `power.cpp` for your own cell by logging voltage over a full ride.

### Screen layout (portrait 240x320)

```
+--------------------------+  y=0
| o N12 M4  [=] 80%  14:35 |  status bar (24 px)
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
| `BAT_CAL` | 1.000 | ADC correction: multimeter voltage / voltage in `[BAT]` log |
| `BAT_WARN_MV` / `BAT_CUTOFF_MV` / `BAT_RESUME_MV` | 3500 / 3300 / 3450 | Warning, deep-sleep cutoff (after 10 s below), wake-up threshold |
| Rotation | `setRotation(0)` in `main.cpp` | Use 2 to flip upside down |

## Roadmap

1. ~~**Battery reading**~~ Done (`power.cpp`): `analogReadMilliVolts(0) * 2 * BAT_CAL`, 16-sample average every 1 s + moving-average filter, piecewise 18650 curve (4.15 V = 100%, 3.80 V = 50%, 3.50 V = 5% warning), 2% display hysteresis, deep sleep below 3.3 V for 10 s (wakes every 5 min, resumes above 3.45 V), reported to the phone with `watch.setBattery()`. Below 2.5 V the battery counts as absent (USB bench) and the status bar shows "USB". Still to do: 100 nF on GPIO0, calibrate `BAT_CAL`, no charging detection (TP4056 CHRG pin not wired).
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
