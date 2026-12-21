#include "power.h"
#include "config.h"
#include "display.h"
#include "ui.h"
#include <driver/gpio.h>
#include <esp_sleep.h>

extern LGFX tft;

static BatteryInfo info;
static float    filtMV = 0;        // exponential moving average of the cell voltage
static bool     filtInit = false;
static uint32_t lastSample = 0;
static uint8_t  belowCutoffS = 0;  // consecutive seconds below BAT_CUTOFF_MV

// 18650 open-circuit-ish curve at light load (mV -> %). Linear between points.
struct CurvePt { uint16_t mV; uint8_t pct; };
static const CurvePt curve[] = {
  {4150, 100}, {4100, 94}, {4000, 83}, {3900, 71}, {3800, 50},
  {3700, 30},  {3600, 15}, {3500, 5},  {3400, 2},  {3300, 0},
};

static uint8_t mvToPct(float mv) {
  const int n = sizeof(curve) / sizeof(curve[0]);
  if (mv >= curve[0].mV)     return 100;
  if (mv <= curve[n - 1].mV) return 0;
  for (int i = 1; i < n; i++) {
    if (mv >= curve[i].mV) {
      float t = (mv - curve[i].mV) / float(curve[i - 1].mV - curve[i].mV);
      return uint8_t(curve[i].pct + t * (curve[i - 1].pct - curve[i].pct) + 0.5f);
    }
  }
  return 0;
}

// 16-sample average, calibrated by the ESP-IDF eFuse curve, times the divider.
static float readCellMV() {
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(PIN_BAT_ADC);
  return (sum / 16.0f) * BAT_DIVIDER * BAT_CAL;
}

static void deepSleep() {
  // Backlight pin floats in deep sleep and many modules pull BLK up (= on).
  // Drive it low and hold it there.
  gpio_reset_pin((gpio_num_t)PIN_TFT_BLK);
  gpio_set_direction((gpio_num_t)PIN_TFT_BLK, GPIO_MODE_OUTPUT);
  gpio_set_level((gpio_num_t)PIN_TFT_BLK, 0);
  gpio_hold_en((gpio_num_t)PIN_TFT_BLK);
  gpio_deep_sleep_hold_en();

  esp_sleep_enable_timer_wakeup((uint64_t)BAT_RECHECK_MIN * 60ULL * 1000000ULL);
  Serial.flush();
  esp_deep_sleep_start();
}

void powerBegin() {
  gpio_hold_dis((gpio_num_t)PIN_TFT_BLK);  // release the hold from a previous sleep
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_BAT_ADC, ADC_11db);  // 0..~2.5 V usable on the C3

  float mv = readCellMV();
  bool woke = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;
  Serial.printf("[BAT] boot %.0f mV%s\n", mv, woke ? " (woke from low-battery sleep)" : "");
  if (mv >= BAT_ABSENT_MV && mv < BAT_RESUME_MV) {
    Serial.println("[BAT] still too low, back to sleep");
    deepSleep();                           // display never turned on
  }
  filtMV = mv; filtInit = true;
}

bool powerUpdate() {
  if (millis() - lastSample < BAT_SAMPLE_MS && lastSample != 0) return false;
  lastSample = millis();

  float mv = readCellMV();
  // Smooth out BLE TX dips and vibration: ~8 s time constant at 1 Hz.
  filtMV = filtInit ? filtMV + 0.12f * (mv - filtMV) : mv;
  filtInit = true;

  BatteryInfo next = info;
  next.present = filtMV >= BAT_ABSENT_MV;
  next.mV      = uint16_t(filtMV + 0.5f);

  if (!next.present) {
    next.pct = 0; next.low = false; next.warn = false;
    belowCutoffS = 0;
  } else {
    uint8_t p = mvToPct(filtMV);
    // Hysteresis: only move the shown % by 2 or more, so it doesn't flicker 49/50.
    if (!info.present || abs(int(p) - int(info.pct)) >= 2 || p == 0 || p == 100) next.pct = p;
    next.low  = next.pct <= BAT_LOW_PCT;
    next.warn = filtMV < BAT_WARN_MV;

    // Cutoff uses the raw average (not the filter) but must persist BAT_CUTOFF_S.
    belowCutoffS = (mv < BAT_CUTOFF_MV) ? belowCutoffS + 1 : 0;
    if (belowCutoffS >= BAT_CUTOFF_S) powerShutdown();
  }

  bool changed = next.present != info.present || next.pct != info.pct ||
                 next.low != info.low || next.warn != info.warn;
  info = next;
  return changed;
}

const BatteryInfo &powerInfo() { return info; }

void powerShutdown() {
  Serial.printf("[BAT] %u mV below cutoff, shutting down\n", info.mV);
  uiDrawBatteryEmpty();
  delay(3000);
  tft.setBrightness(0);
  tft.sleep();                               // panel SLPIN, cuts its current
  deepSleep();
}
