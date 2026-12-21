#include <Arduino.h>
#include "config.h"
#include "display.h"
#include "ble_link.h"
#include "ui.h"
#include "power.h"

LGFX tft;
static NavState view;        // loop()'s own copy of the state
static int lastMinute = -1;

// Log what changed. Runs in loop(), never in the BLE callbacks.
static void logChanges(const NavState &prev, const NavState &s) {
  if (s.connected != prev.connected)
    Serial.printf("[BLE] %s\n", s.connected ? "connected" : "disconnected");
  if (s.navActive != prev.navActive || s.turnDist != prev.turnDist || s.street != prev.street)
    Serial.printf("[NAV] %s | %s | %s\n", s.navActive ? "on" : "off", s.turnDist.c_str(), s.street.c_str());
  if (s.title != prev.title || s.artist != prev.artist || s.playing != prev.playing)
    Serial.printf("[MUSIC] %s | %s - %s\n", s.playing ? "playing" : "paused", s.artist.c_str(), s.title.c_str());
}

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);  // never block when no PC is reading the USB port
  delay(300);
  Serial.println("\nMotoNav starting");
  powerBegin();              // first: goes back to sleep if the cell is still too low

  tft.init();
  tft.setRotation(0);        // portrait, USB at the bottom; 2 = upside down
  tft.setBrightness(BRIGHTNESS);
  tft.fillScreen(TFT_BLACK);

  uiBegin(tft);
  bleBegin();
  uiDraw(view, true);        // first frame: clock + "Pair in the Chronos app"
}

void loop() {
  watch.loop();              // Chronos housekeeping, call every loop

  NavState prev = view;
  bool changed = bleTakeSnapshot(view);
  if (changed) logChanges(prev, view);
  int m = watch.getMinute();
  bool clockTick = (m != lastMinute);
  if (clockTick) lastMinute = m;

  bool batChanged = powerUpdate();
  if (batChanged) {
    const BatteryInfo &b = powerInfo();
    Serial.printf("[BAT] %u mV  %u%%%s\n", b.mV, b.pct, b.present ? (b.warn ? "  LOW" : "") : "  (no battery)");
    if (b.present) watch.setBattery(b.pct);   // shows in the Chronos app
  }

  if (changed || clockTick || batChanged) uiDraw(view, clockTick, batChanged);

  static uint32_t lastBeat = 0;
  if (millis() - lastBeat > 5000) {
    lastBeat = millis();
    Serial.printf("[ALIVE] %lus  heap %u  BLE %s  bat %u mV\n", millis() / 1000,
                  ESP.getFreeHeap(), view.connected ? "connected" : "advertising",
                  powerInfo().mV);
  }

  delay(50);                 // ~20 Hz
}
