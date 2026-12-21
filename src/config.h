#pragma once
// ---------- Pins (from the build plan) ----------
#define PIN_TFT_SCLK  4
#define PIN_TFT_MOSI  6
#define PIN_TFT_DC    5
#define PIN_TFT_CS    7
#define PIN_TFT_RST  10
#define PIN_TFT_BLK  20   // backlight, PWM

// ---------- Display ----------
#define TFT_SPI_HZ   40000000  // drop to 27000000 if you see noise
#define TFT_INVERT   true      // set false if colours look inverted
#define BRIGHTNESS   255       // 0..255, full for direct sun

// ---------- BLE ----------
#define BLE_NAME     "MotoNav" // name you pick in the Chronos app
#define BLE_TX_DBM   -3 

// ---------- Battery (18650 via 100k/100k divider on GPIO0) ----------
#define PIN_BAT_ADC        0      // ADC1_CH0
#define BAT_DIVIDER        2.0f   // (R1+R2)/R2
#define BAT_CAL            1.000f // multiply reading by this; set = multimeter_V / shown_V
#define BAT_SAMPLE_MS      1000   // one 16-sample average every second
#define BAT_ABSENT_MV      2500   // below this: no battery wired (USB bench) -> no cutoff
#define BAT_LOW_PCT        15     // icon turns red at/below this
#define BAT_WARN_MV        3500   // ~5 %: "LOW BATTERY" warning
#define BAT_CUTOFF_MV      3300   // deep sleep below this (after BAT_CUTOFF_S seconds)
#define BAT_CUTOFF_S       10     // must stay below cutoff this long (ignores load dips)
#define BAT_RESUME_MV      3450   // on wake, stay asleep until the cell is above this
#define BAT_RECHECK_MIN    5      // wake from deep sleep every N minutes to recheck

// ---------- Layout (portrait 240 x 320) ----------
#define SCREEN_W     240
#define STATUS_H      24       // y 0..23   : status bar
#define NAV_Y         24       // y 24..223 : nav / clock zone
#define NAV_H        200
#define MUSIC_Y      224       // y 224..319: music zone
#define MUSIC_H       96

// ---------- Colours (RGB888, converted by LovyanGFX) ----------
#define COL_BG       0x000000u
#define COL_TEXT     0xFFFFFFu
#define COL_DIM      0x9E9E9Eu
#define COL_ACCENT   0x1DB954u  // Spotify green
#define COL_WARN     0xFF5252u
