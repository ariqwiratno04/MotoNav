#pragma once
#include "display.h"
#include "ble_link.h"

void uiBegin(LGFX &tft);
void uiDraw(const NavState &s, bool clockTick);  // redraws only dirty zones
