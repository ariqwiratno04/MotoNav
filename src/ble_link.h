#pragma once
#include <Arduino.h>
#include <ChronosESP32.h>

// Everything the screen needs, copied out of the BLE callbacks.
struct NavState {
  bool connected   = false;
  bool navActive   = false;  // Google Maps route running
  bool isNav       = false;  // false = Chronos sent a status text, not a route
  bool hasIcon     = false;
  String turnDist, street, eta, distance, duration;
  uint8_t icon[288] = {0};   // 48x48, 1 bit per pixel, MSB first
  uint32_t iconCRC = 0xFFFFFFFF;

  bool playing     = false;
  String app, title, artist;

  uint16_t navPkts = 0, musicPkts = 0;  // debug: packets received from Chronos

  // dirty flags: which zone must be redrawn
  bool statusDirty = true, navDirty = true, musicDirty = true;
};

extern ChronosESP32 watch;

void bleBegin();
// Copies the shared state into `out` and clears the dirty flags.
// Returns true if anything changed since the last call.
bool bleTakeSnapshot(NavState &out);
