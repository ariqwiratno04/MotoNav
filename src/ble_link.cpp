#include "ble_link.h"
#include "config.h"

ChronosESP32 watch(BLE_NAME);

static NavState shared;               // written by BLE task, read by loop()
static SemaphoreHandle_t lock;        // guards `shared`

// NOTE: these callbacks run in the NimBLE task, not in loop().
// They only copy data and set flags. Never draw or Serial.print from here:
// printing from this task can lock up the C3's USB serial (interrupt watchdog).

static void onConnection(bool c) {
  xSemaphoreTake(lock, portMAX_DELAY);
  shared.connected = c;
  shared.statusDirty = true;
  if (!c) { shared.navActive = false; shared.navDirty = true; }
  xSemaphoreGive(lock);
}

static void onConfig(Config cfg, uint32_t a, uint32_t b) {
  switch (cfg) {
    case CF_NAV_DATA: {
      Navigation &n = watch.getNavigation();
      xSemaphoreTake(lock, portMAX_DELAY);
      shared.navActive = (a == 1);
      shared.isNav     = n.isNavigation;
      shared.hasIcon   = n.hasIcon;
      shared.turnDist  = n.title;       // distance to next turn, e.g. "200 m"
      shared.street    = n.directions;  // street or instruction
      shared.eta       = n.eta;
      shared.distance  = n.distance;    // remaining trip distance
      shared.duration  = n.duration;    // remaining trip time
      shared.navDirty  = true;
      shared.navPkts++; shared.statusDirty = true;
      xSemaphoreGive(lock);
      break;
    }
    case CF_NAV_ICON:
      if (a == 2) {                      // icon complete, b = CRC
        xSemaphoreTake(lock, portMAX_DELAY);
        if (b != shared.iconCRC) {
          memcpy(shared.icon, watch.getNavigationIcon(), sizeof(shared.icon));
          shared.iconCRC  = b;
          shared.navDirty = true;
        }
        xSemaphoreGive(lock);
      }
      break;
    case CF_MUSIC: {                     // a: 0 state/app, 1 title, 2 artist
      MusicInfo &m = watch.getMusicInfo();
      xSemaphoreTake(lock, portMAX_DELAY);
      shared.playing = (b == 1);
      shared.app     = m.appName;
      shared.title   = m.title;
      shared.artist  = m.artist;
      shared.musicDirty = true;
      shared.musicPkts++; shared.statusDirty = true;
      xSemaphoreGive(lock);
      break;
    }
    case CF_TIME:
      xSemaphoreTake(lock, portMAX_DELAY);
      shared.statusDirty = true; shared.navDirty = true;
      xSemaphoreGive(lock);
      break;
    default: break;
  }
}

void bleBegin() {
  lock = xSemaphoreCreateMutex();
  watch.setConnectionCallback(onConnection);   // register before begin()
  watch.setConfigurationCallback(onConfig);
  watch.begin();
  NimBLEDevice::setPower(BLE_TX_DBM);           // after begin(): BLE stack is up now
  Serial.printf("[BLE] advertising as \"%s\", MAC %s\n", BLE_NAME, watch.getAddress().c_str());
}

bool bleTakeSnapshot(NavState &out) {
  xSemaphoreTake(lock, portMAX_DELAY);
  bool changed = shared.statusDirty || shared.navDirty || shared.musicDirty;
  if (changed) {
    out = shared;
    shared.statusDirty = shared.navDirty = shared.musicDirty = false;
  }
  xSemaphoreGive(lock);
  return changed;
}
