#pragma once
#include "display.h"
#include "ble_link.h"

void uiBegin(LGFX &tft);
// redraws only dirty zones; batDirty = battery info changed (status bar + clock hint)
void uiDraw(const NavState &s, bool clockTick, bool batDirty = false);
void uiDrawBatteryEmpty();  // full-screen message shown just before deep sleep
