// Paperito on the M5Stack PaperS3: display, touch, storage, power.
//
// Notes on living with M5Launcher:
//  - the application may sit in any OTA slot, so nothing here depends on addresses;
//  - the internal storage is a partition of our own, found by its label. It may be missing
//    or have another size, and no other partition is ever formatted;
//  - NVS is shared by every installed firmware, so settings live in files instead;
//  - otadata and the boot partition are never touched: a restart always goes back
//    through the Launcher.
#include <Arduino.h>
#include <FS.h>
#include <LittleFS.h>
#include <M5Unified.h>
#include <SD.h>
#include <SPI.h>
#include <esp_heap_caps.h>
#include <esp_partition.h>
#include <esp_timer.h>
#include <diskio_impl.h>
#include <cstdarg>
#include "app.h"
#include "plat.h"
#include "version.h"

static constexpr int SD_CS = 47, SD_SCK = 39, SD_MISO = 40, SD_MOSI = 38, USB_DET = 5;
static constexpr const char *PART = "paperito";

static bool sdOk, intOk;
static SemaphoreHandle_t i2c;       // touch, RTC and light sleep share the bus
struct Ev { Touch t; int16_t x, y; uint32_t ms; };
static QueueHandle_t events;
static volatile bool fingerDown;
static App *app;

struct BusLock {
  BusLock() { xSemaphoreTake(i2c, portMAX_DELAY); }
  ~BusLock() { xSemaphoreGive(i2c); }
};

// ---- platform services ----
void *bigAlloc(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
void *bigRealloc(void *p, size_t n) { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
void bigFree(void *p) { heap_caps_free(p); }
uint32_t nowMs() { return (uint32_t)(esp_timer_get_time() / 1000); }

Clock platClock() {
  static m5::rtc_datetime_t d;
  static uint32_t at;
  static bool ok;
  if (!at || nowMs() - at > 5000) {
    BusLock l;
    ok = M5.Rtc.isEnabled() && M5.Rtc.getDateTime(&d);
    at = nowMs() | 1;
  }
  return {d.date.year, d.date.month, d.date.date, d.time.hours, d.time.minutes, ok && d.date.year >= 2025 && d.date.year < 2070};
}

int platBattery() {
  static int last = -1;
  static uint32_t at;
  if (!at || nowMs() - at > 30000) { last = M5.Power.getBatteryLevel(); at = nowMs() | 1; }
  return last < 0 ? -1 : std::min(last, 100);
}
static bool onUsb() { return digitalRead(USB_DET); }
bool platCharging() { return onUsb() && M5.Power.isCharging() == m5::Power_Class::is_charging; }
bool platIdleOk() { return !fingerDown && !uxQueueMessagesWaiting(events); }

// ---- SD card: FatFs goes through these instead of straight to the driver ----
// A refresh of the panel draws a lot of current and moves a lot of memory. The card is only
// used while the panel rests, and a failed transfer is repeated, on a restarted card if needed.
DSTATUS ff_sd_initialize(uint8_t drv);      // from the SD library
DSTATUS ff_sd_status(uint8_t drv);
DRESULT ff_sd_read(uint8_t drv, uint8_t *b, DWORD sector, UINT n);
DRESULT ff_sd_write(uint8_t drv, const uint8_t *b, DWORD sector, UINT n);
DRESULT ff_sd_ioctl(uint8_t drv, uint8_t cmd, void *b);

static bool sdFailed;                       // a transfer was given up
static uint32_t sdHz = 10000000;
void platQuiet() { M5.Display.waitDisplay(); }

template <class F> static DRESULT sdRetry(uint8_t drv, const char *what, DWORD sector, UINT n, F f) {
  DRESULT r = RES_ERROR;
  for (int i = 0; i < 5; i++) {
    platQuiet();
    if ((r = f()) == RES_OK) return r;
    logf_("sd %s failed: sector %lu x%u, result %d, try %d", what, (unsigned long)sector, (unsigned)n, (int)r, i + 1);
    if (r == RES_WRPRT || r == RES_PARERR) break;
    delay(10 << i);
    if (r == RES_NOTRDY) ff_sd_initialize(drv);
  }
  sdFailed = true;
  return r;
}
static DSTATUS sdInit(uint8_t d) { platQuiet(); return ff_sd_initialize(d); }
static DSTATUS sdStatus(uint8_t d) { platQuiet(); return ff_sd_status(d); }
static DRESULT sdRead(uint8_t d, uint8_t *b, uint32_t s, UINT n) { return sdRetry(d, "read", s, n, [=] { return ff_sd_read(d, b, s, n); }); }
static DRESULT sdWrite(uint8_t d, const uint8_t *b, uint32_t s, UINT n) { 
  // Read back: the driver takes some rejected writes for good ones.
  return sdRetry(d, "write", s, n, [=] {
    DRESULT r = ff_sd_write(d, b, s, n);
    uint8_t t[512];
    for (UINT i = 0; i < n && r == RES_OK; i++) {
      r = ff_sd_read(d, t, s + i, 1);
      if (r == RES_OK && memcmp(t, b + i * 512, 512)) r = RES_ERROR;
    }
    return r;
  });
}

static bool mountSd() {
  platQuiet();
  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  uint8_t drv = 0xff;
  ff_diskio_get_drive(&drv);                // the number SD.begin is about to take
  sdFailed = false;
  for (uint32_t hz : {10000000u, 4000000u}) {
    if (hz > sdHz) continue;
    if (SD.begin(SD_CS, SPI, hz, "/sd", 8) && SD.cardType() != CARD_NONE) {
      static const ff_diskio_impl_t io = {sdInit, sdStatus, sdRead, sdWrite, ff_sd_ioctl};
      ff_diskio_register(drv, &io);
      return true;
    }
    SD.end();
  }
  return false;
}
std::string sdRoot() { return sdOk ? "/sd" : ""; }
std::string intRoot() { return intOk ? "/int" : ""; }
bool platRemountSd() {      // the card may have been changed since the last look
  if (sdOk) {
    File f = SD.open("/");
    if (f && SD.cardType() != CARD_NONE && SD.totalBytes()) return true;
    SD.end();
  }
  return sdOk = mountSd();
}
bool platSdRecover() {      // after a failure: start over, slower
  if (!sdFailed) return false;
  sdHz = 4000000;
  SD.end();
  return sdOk = mountSd();
}
bool platDiskInfo(const std::string &r, uint64_t &t, uint64_t &u) {
  if (r == "/sd") { t = SD.totalBytes(); u = SD.usedBytes(); return t > 0; }
  t = LittleFS.totalBytes(); u = LittleFS.usedBytes();
  return t > 0;
}

static void mountInternal() {
  const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, PART);
  if (!p) { logf_("no internal partition"); return; }
  intOk = LittleFS.begin(false, "/int", 8, PART);
  if (!intOk) intOk = LittleFS.begin(true, "/int", 8, PART);   // first run
  logf_("internal: %u KB, mounted=%d", (unsigned)(p->size >> 10), intOk);
}

void logf_(const char *f, ...) {
  char b[256];
  va_list a;
  va_start(a, f);
  vsnprintf(b, sizeof b, f, a);
  va_end(a);
  Serial.println(b);
}

// ---- display ----
void platPresent(const Canvas &c, Rect r, Refresh m) {
  M5.Display.setEpdMode(m == Refresh::CLEAN ? epd_mode_t::epd_quality : epd_mode_t::epd_text);
  M5.Display.setClipRect(r.x, r.y, r.w, r.h);
  M5.Display.pushImage(0, 0, c.w, c.h, reinterpret_cast<const lgfx::grayscale_t *>(c.px));
  M5.Display.clearClipRect();
  M5.Display.display(r.x, r.y, r.w, r.h);
}

void platRestart() {
  M5.Display.waitDisplay();
  if (sdOk) SD.end();
  LittleFS.end();
  delay(100);
  ESP.restart();
}

void platPowerOff() {
  M5.Display.waitDisplay();
  if (sdOk) { SD.end(); sdOk = false; }
  LittleFS.end();
  delay(200);
  if (!onUsb()) M5.Power.powerOff();
  // On USB the board stays powered: carry on.
  LittleFS.begin(false, "/int", 8, PART);
  sdOk = mountSd();
}

// ---- touch: one finger, turned into taps, holds and swipes ----
static void touchTask(void *) {
  bool down = false, held = false;
  int x0 = 0, y0 = 0, x = 0, y = 0;
  uint32_t t0 = 0, seen = 0;
  for (;;) {
    bool now;
    {
      BusLock l;
      M5.update();
      now = M5.Touch.getCount() > 0;
      if (now) { auto t = M5.Touch.getTouchPointRaw(0); (void)t; auto d = M5.Touch.getDetail(0); x = d.x; y = d.y; now = d.isPressed(); }
    }
    uint32_t ms = nowMs();
    auto send = [&](Touch t, int px, int py) { Ev e{t, (int16_t)px, (int16_t)py, ms}; xQueueSend(events, &e, 0); };
    if (now) {
      seen = ms;
      if (!down) { down = true; held = false; x0 = x; y0 = y; t0 = ms; }
      if (!held && ms - t0 > 550 && abs(x - x0) < 28 && abs(y - y0) < 28) { held = true; send(Touch::HOLD, x0, y0); }
    } else if (down && ms - seen > 25) {   // short gaps are contact noise
      down = false;
      int dx = x - x0, dy = y - y0;
      if (!held) {
        if (abs(dx) < 40 && abs(dy) < 40) send(Touch::TAP, x0, y0);
        else if (abs(dx) > abs(dy)) send(dx < 0 ? Touch::LEFT : Touch::RIGHT, x0, y0);
        else send(dy < 0 ? Touch::UP : Touch::DOWN, x0, y0);
      }
    }
    fingerDown = down;
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// ---- application ----
static void appTask(void *) {
  static App a;
  app = &a;
  uint8_t *fb = (uint8_t *)bigAlloc(SCREEN_W * SCREEN_H);
  if (!fb || !mupdfInit() || !textInit()) {
    M5.Display.setTextSize(3);
    M5.Display.drawString("Paperito: sem memoria (PSRAM)", 20, 40);
    M5.Display.display();
    vTaskDelete(nullptr);
  }
  a.begin(fb);
  logf_("ready: psram %u KB free, internal %u KB free, stack %u B unused", (unsigned)(ESP.getFreePsram() >> 10), (unsigned)(ESP.getFreeHeap() >> 10), (unsigned)uxTaskGetStackHighWaterMark(nullptr));
  uint32_t lastUse = nowMs();
  for (;;) {
    Ev e;
    if (xQueueReceive(events, &e, pdMS_TO_TICKS(15))) {
      lastUse = nowMs();
      if (nowMs() - e.ms < 1500) a.touch(e.t, e.x, e.y);   // taps made during a long operation are dropped
      continue;
    }
    if (fingerDown) continue;
    if (a.idle()) continue;
    uint32_t quiet = nowMs() - lastUse;
    if (onUsb()) { a.tick(); vTaskDelay(pdMS_TO_TICKS(40)); lastUse = std::max(lastUse, nowMs() - 60000); continue; }
    if (a.sleepMinutes() && quiet > a.sleepMinutes() * 60000u) { a.powerDown(); lastUse = nowMs(); continue; }
    if (quiet < 8000) continue;
    M5.Display.waitDisplay();
    if (!platIdleOk()) continue;
    {
      BusLock l;                      // keep the touch task off the bus
      M5.Power.lightSleep(60ull * 1000000, true);
    }
    vTaskDelay(pdMS_TO_TICKS(60));    // lets the touch task see the finger that woke us
    a.tick();
  }
}

void setup() {
  Serial.setTxTimeoutMs(0);           // never wait for a computer that is not there
  Serial.begin(115200);
  heap_caps_malloc_extmem_enable(512);
  auto cfg = M5.config();
  cfg.clear_display = false;          // the first draw does a full refresh anyway
  cfg.internal_imu = false;
  cfg.internal_spk = false;
  cfg.internal_mic = false;
  cfg.fallback_board = m5::board_t::board_M5PaperS3;
  M5.begin(cfg);
  M5.Display.setRotation(0);
  if (M5.Display.width() > M5.Display.height()) M5.Display.setRotation(1);
  M5.Display.setAutoDisplay(false);
  pinMode(USB_DET, INPUT);
  logf_("Paperito %s, screen %dx%d", PAPERITO_VERSION, (int)M5.Display.width(), (int)M5.Display.height());
  i2c = xSemaphoreCreateMutex();
  events = xQueueCreate(6, sizeof(Ev));
  mountInternal();
  sdOk = mountSd();
  logf_("sd: %d", sdOk);
  xTaskCreatePinnedToCore(touchTask, "touch", 6144, nullptr, 4, nullptr, 0);
  // Internal RAM: flash writes are not allowed from a stack in PSRAM.
  for (uint32_t kb : {72, 60, 52})
    if (xTaskCreatePinnedToCore(appTask, "app", kb * 1024, nullptr, 2, nullptr, 1) == pdPASS) return;
  M5.Display.setTextSize(3);
  M5.Display.drawString("Paperito: sem memoria interna", 20, 40);
  M5.Display.display();
}

void loop() { vTaskDelete(nullptr); }
