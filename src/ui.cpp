#include "ui.h"
#include "config.h"
#include "power.h"

static LGFX *tft;
static LGFX_Sprite statusSpr, navSpr, musicSpr;

// ---------- text helpers ----------
// Cut a UTF-8 string to fit maxW pixels, adding "..." if it was cut.
static String fitText(LGFX_Sprite &spr, String s, int maxW) {
  if (spr.textWidth(s) <= maxW) return s;
  while (s.length() > 0 && spr.textWidth(s + "...") > maxW) {
    s.remove(s.length() - 1);
    while (s.length() > 0 && (s[s.length() - 1] & 0xC0) == 0x80) s.remove(s.length() - 1);
  }
  return s + "...";
}

// Split text into up to 2 lines at spaces; line 2 gets "..." if too long.
static void drawTwoLines(LGFX_Sprite &spr, const String &text, int x, int y, int maxW, int lineH) {
  if (spr.textWidth(text) <= maxW) { spr.drawString(text, x, y); return; }
  int cut = -1;
  for (int i = 0; i < (int)text.length(); i++) {
    if (text[i] == ' ' && spr.textWidth(text.substring(0, i)) <= maxW) cut = i;
  }
  if (cut < 0) { spr.drawString(fitText(spr, text, maxW), x, y); return; }
  spr.drawString(text.substring(0, cut), x, y);
  spr.drawString(fitText(spr, text.substring(cut + 1), maxW), x, y + lineH);
}

static bool timeValid() { return watch.getYear() >= 2024; }

static String clockText() {
  if (!timeValid()) return "--:--";
  char buf[6];
  int h = watch.is24Hour() ? watch.getHour(true) : watch.getHour(false);
  snprintf(buf, sizeof(buf), "%02d:%02d", h, watch.getMinute());
  return String(buf);
}

// ---------- 48x48 1-bit icon drawn at 2x (96x96) ----------
static void drawNavIcon(LGFX_Sprite &spr, const uint8_t *icon, int ox, int oy) {
  for (int y = 0; y < 48; y++) {
    for (int x = 0; x < 48; x++) {
      int idx = (y * 48 + x) / 8;
      int bit = 7 - (x % 8);
      if ((icon[idx] >> bit) & 1) spr.fillRect(ox + x * 2, oy + y * 2, 2, 2, COL_TEXT);
    }
  }
}

// ---------- status bar ----------
// Layout, left to right (all positions derived from real text widths, so nothing overlaps):
//   [dot] N12 M4 ............ [battery] 100%   14:35
//   PAD                            GAP_ICON  GAP  PAD
static const int SB_PAD      = 6;   // screen edge margin
static const int SB_GAP      = 12;  // gap between the battery group and the clock
static const int SB_GAP_ICON = 4;   // gap between the battery icon and its percent
static const int BAT_W = 20, BAT_H = 10, BAT_NUB = 2;

// Battery icon at (x, y-centre) followed by its percent, left-aligned.
static void drawBattery(LGFX_Sprite &g, int x, int y) {
  const BatteryInfo &b = powerInfo();
  const int top = y - BAT_H / 2;
  uint32_t col = !b.present ? COL_DIM : b.low ? COL_WARN : COL_TEXT;
  g.drawRect(x, top, BAT_W, BAT_H, col);
  g.fillRect(x + BAT_W, top + 3, BAT_NUB, BAT_H - 6, col);    // terminal nub
  if (b.present) {
    int fill = (BAT_W - 4) * b.pct / 100;
    if (fill < 1 && b.pct > 0) fill = 1;
    g.fillRect(x + 2, top + 2, fill, BAT_H - 4, b.low ? COL_WARN : COL_ACCENT);
  }
  g.setTextDatum(middle_left);
  g.setTextColor(col);
  g.drawString(b.present ? String(b.pct) + "%" : String("USB"), x + BAT_W + BAT_NUB + SB_GAP_ICON, y);
}

// ---------- zones ----------
static void drawStatus(const NavState &s) {
  auto &g = statusSpr;
  const int cy = STATUS_H / 2;
  g.fillScreen(COL_BG);
  g.setFont(&fonts::DejaVu12);

  // Right: clock, right-aligned. Width reserved for "00:00" so the battery never shifts.
  const int clockW = g.textWidth("00:00");
  g.setTextDatum(middle_right);
  g.setTextColor(COL_TEXT);
  g.drawString(clockText(), SCREEN_W - SB_PAD, cy);

  // Middle-right: battery group, width reserved for the widest label ("100%").
  const int batGroupW = BAT_W + BAT_NUB + SB_GAP_ICON + g.textWidth("100%");
  const int batX = SCREEN_W - SB_PAD - clockW - SB_GAP - batGroupW;
  drawBattery(g, batX, cy);

  // Left: connection dot (green = phone connected, red = not).
  const int dotR = 5;
  g.fillCircle(SB_PAD + dotR, cy, dotR, s.connected ? COL_ACCENT : COL_WARN);

  // Debug counters (nav / music packets), clipped to the space before the battery.
  const int cntX = SB_PAD + 2 * dotR + 8;
  g.setTextDatum(middle_left);
  g.setTextColor(COL_DIM);
  g.drawString(fitText(g, "N" + String(s.navPkts) + " M" + String(s.musicPkts), batX - SB_GAP - cntX), cntX, cy);

  g.drawFastHLine(0, STATUS_H - 1, SCREEN_W, 0x333333u);
  g.pushSprite(tft, 0, 0);
}

static void drawClockScreen(const NavState &s) {
  auto &g = navSpr;
  g.setTextColor(COL_TEXT);
  g.setTextDatum(middle_center);
  g.setFont(&fonts::Font7);              // 7-segment digits, 48 px
  g.setTextSize(1.4f);
  g.drawString(clockText(), SCREEN_W / 2, 80);
  g.setTextSize(1);

  g.setFont(&fonts::DejaVu18);
  g.setTextColor(COL_DIM);
  if (timeValid()) g.drawString(watch.getTime("%a %d %b"), SCREEN_W / 2, 135);

  g.setFont(&fonts::DejaVu12);
  if (powerInfo().present && powerInfo().warn) {
    g.setTextColor(COL_WARN);
    g.drawString("LOW BATTERY - charge soon", SCREEN_W / 2, 175);
    return;
  }
  const char *hint = !s.connected ? "Pair in the Chronos app"
                                  : "Start Google Maps navigation";
  g.drawString(hint, SCREEN_W / 2, 175);
}

static void drawNavScreen(const NavState &s) {
  auto &g = navSpr;
  g.setTextColor(COL_TEXT);

  if (!s.isNav) {                         // Chronos status text, e.g. "Check Chronos app settings"
    g.setTextDatum(top_left);
    g.setFont(&fonts::DejaVu24);
    g.drawString(fitText(g, s.turnDist, SCREEN_W - 16), 8, 20);
    g.setFont(&fonts::DejaVu18);
    drawTwoLines(g, s.street, 8, 70, SCREEN_W - 16, 24);
    return;
  }

  // Turn arrow, 96x96, top-left
  if (s.hasIcon) drawNavIcon(g, s.icon, 4, 4);

  // Distance to next turn, as large as fits to the right of the arrow
  g.setTextDatum(middle_center);
  const int distX = 104, distW = SCREEN_W - distX - 4;
  g.setFont(&fonts::FreeSansBold24pt7b);
  if (g.textWidth(s.turnDist) > distW) g.setFont(&fonts::FreeSansBold18pt7b);
  g.drawString(fitText(g, s.turnDist, distW), distX + distW / 2, 52);

  // Street / instruction, 2 lines
  g.setTextDatum(top_left);
  g.setFont(&fonts::DejaVu18);
  drawTwoLines(g, s.street, 8, 112, SCREEN_W - 16, 24);

  // Trip summary
  g.setFont(&fonts::DejaVu12);
  g.setTextColor(COL_DIM);
  String trip = s.eta;
  if (s.distance.length()) trip += "  " + s.distance;
  if (s.duration.length()) trip += "  " + s.duration;
  g.drawString(fitText(g, trip, SCREEN_W - 16), 8, 176);
}

static void drawNav(const NavState &s) {
  navSpr.fillScreen(COL_BG);
  if (s.connected && s.navActive) drawNavScreen(s);
  else                            drawClockScreen(s);
  navSpr.pushSprite(tft, 0, NAV_Y);
}

static void drawMusic(const NavState &s) {
  auto &g = musicSpr;
  g.fillScreen(COL_BG);
  g.drawFastHLine(0, 0, SCREEN_W, 0x333333u);

  if (!s.connected || s.title.length() == 0) {
    g.setFont(&fonts::DejaVu12);
    g.setTextColor(COL_DIM);
    g.setTextDatum(middle_center);
    g.drawString("No music", SCREEN_W / 2, MUSIC_H / 2);
    g.pushSprite(tft, 0, MUSIC_Y);
    return;
  }

  // Play / pause glyph
  int gx = 12, gy = 12;
  if (s.playing) {
    g.fillTriangle(gx, gy, gx, gy + 14, gx + 12, gy + 7, COL_ACCENT);
  } else {
    g.fillRect(gx, gy, 4, 14, COL_DIM);
    g.fillRect(gx + 7, gy, 4, 14, COL_DIM);
  }

  g.setTextDatum(top_left);
  g.setFont(&fonts::DejaVu12);
  g.setTextColor(s.playing ? COL_ACCENT : COL_DIM);
  g.drawString(fitText(g, s.app.length() ? s.app : String("Music"), SCREEN_W - 40), 32, 13);

  g.setFont(&fonts::DejaVu18);
  g.setTextColor(COL_TEXT);
  g.drawString(fitText(g, s.title, SCREEN_W - 16), 8, 38);

  g.setFont(&fonts::DejaVu12);
  g.setTextColor(COL_DIM);
  g.drawString(fitText(g, s.artist, SCREEN_W - 16), 8, 66);

  g.pushSprite(tft, 0, MUSIC_Y);
}

// ---------- public ----------
void uiBegin(LGFX &t) {
  tft = &t;
  // 8-bit sprites: 240x200 + 240x96 + 240x24 = ~77 KB, leaves room for BLE
  for (auto *spr : {&statusSpr, &navSpr, &musicSpr}) {
    spr->setPsram(false);
    spr->setColorDepth(8);
  }
  bool ok = statusSpr.createSprite(SCREEN_W, STATUS_H)
         && navSpr.createSprite(SCREEN_W, NAV_H)
         && musicSpr.createSprite(SCREEN_W, MUSIC_H);
  if (!ok) Serial.println("[UI] sprite alloc failed");
}

void uiDraw(const NavState &s, bool clockTick, bool batDirty) {
  if (s.statusDirty || clockTick || batDirty) drawStatus(s);
  // the big clock (and its low-battery hint) only shows when not navigating
  if (s.navDirty || ((clockTick || batDirty) && !(s.connected && s.navActive))) drawNav(s);
  if (s.musicDirty) drawMusic(s);
}

void uiDrawBatteryEmpty() {
  tft->fillScreen(TFT_BLACK);
  tft->setTextDatum(middle_center);
  tft->setFont(&fonts::DejaVu24);
  tft->setTextColor(COL_WARN, COL_BG);
  tft->drawString("Battery empty", SCREEN_W / 2, 140);
  tft->setFont(&fonts::DejaVu12);
  tft->setTextColor(COL_DIM, COL_BG);
  tft->drawString("Charge, then switch off and on", SCREEN_W / 2, 180);
}
