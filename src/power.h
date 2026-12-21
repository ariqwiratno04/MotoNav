#pragma once
#include <Arduino.h>

struct BatteryInfo {
  bool     present = false;  // false = divider reads ~0 V (no cell, USB bench power)
  uint16_t mV      = 0;      // filtered cell voltage
  uint8_t  pct     = 0;      // 0..100, shown value (with hysteresis)
  bool     low     = false;  // pct <= BAT_LOW_PCT
  bool     warn    = false;  // mV < BAT_WARN_MV
};

// Call first thing in setup(). If the cell is below BAT_RESUME_MV it goes
// straight back to deep sleep (we woke from a low-battery sleep).
void powerBegin();

// Call from loop(). Samples once per BAT_SAMPLE_MS. Returns true when the
// shown battery info changed (status bar must be redrawn).
// Returns false and never comes back if the cell hit the cutoff (deep sleep).
bool powerUpdate();

const BatteryInfo &powerInfo();

// Show "Battery empty", turn the backlight off and deep sleep.
void powerShutdown();
