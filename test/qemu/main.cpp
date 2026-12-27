#include <Arduino.h>
#include <FS.h>
#include <esp_partition.h>
#include <esp_vfs_fat.h>
#include <diskio_impl.h>
#include <esp_timer.h>
#include <cstdarg>
#include <dirent.h>
#include "app.h"
#include "plat.h"
#include "files.h"
#include <map>
static const esp_partition_t *P;
static uint32_t nr;
static const uint8_t *img;
static DSTATUS st(uint8_t) { return 0; }
static std::map<uint32_t, std::vector<uint8_t>> wrote;   // written sectors stay in RAM
static DRESULT rd(uint8_t, uint8_t *b, uint32_t s, UINT n) { nr++; for (UINT i = 0; i < n; i++) if ((s + i + 1) * 512 <= P->size) memcpy(b + i * 512, img + (s + i) * 512, 512); else memset(b + i * 512, 0, 512);
  for (UINT i = 0; i < n; i++) { auto w = wrote.find(s + i); if (w != wrote.end()) memcpy(b + i * 512, w->second.data(), 512); }
  return RES_OK; }
static DRESULT wr(uint8_t, const uint8_t *b, uint32_t s, UINT n) { for (UINT i = 0; i < n; i++) wrote[s + i].assign(b + i * 512, b + i * 512 + 512); return RES_OK; }
static DRESULT io(uint8_t, uint8_t c, void *b) { if (c == GET_SECTOR_COUNT) *(uint32_t *)b = 131072; else if (c == GET_SECTOR_SIZE) *(WORD *)b = 512; else if (c == GET_BLOCK_SIZE) *(uint32_t *)b = 1; return RES_OK; }
void *bigAlloc(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
void *bigRealloc(void *p, size_t n) { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
void bigFree(void *p) { heap_caps_free(p); }
uint32_t nowMs() { return esp_timer_get_time() / 1000; }
Clock platClock() { return {2026, 12, 27, 10, 30, true}; }
int platBattery() { return 80; }
bool platCharging() { return false; }
bool platIdleOk() { return true; }
std::string sdRoot() { return "/sd"; }
std::string intRoot() { return ""; }
bool platRemountSd() { return true; }
bool platSdRecover() { return false; }
void platQuiet() {}
bool platDiskInfo(const std::string &, uint64_t &t, uint64_t &u) { t = u = 1; return true; }
void platRestart() {} void platPowerOff() {}
void logf_(const char *f, ...) { char b[256]; va_list a; va_start(a, f); vsnprintf(b, 256, f, a); va_end(a); Serial.println(b); }
void platPresent(const Canvas &c, Rect r, Refresh) { uint32_t h = 0; for (int i = 0; i < c.w * c.h; i++) h = h * 31 + c.px[i]; Serial.printf("screen %08x\n", (unsigned)h); }
static void run(void *) {
  static App a;
  uint8_t *fb = (uint8_t *)bigAlloc(SCREEN_W * SCREEN_H);
  Serial.printf("fb %p mupdf %d text %d\n", fb, mupdfInit(), textInit());
  a.begin(fb);
  DIR *d = opendir("/sd"); std::vector<std::string> n; while (dirent *e = readdir(d)) n.push_back(e->d_name); closedir(d);
  for (auto &x : n) {
    std::string p = "/sd/" + x, err; if (!isBookFile(x) && !isBadgeFile(x)) continue;
    uint8_t h[8] = {}; { FileSrc f(p); size_t g = f.read(h, 8); Serial.printf("\n%s: %lld B, read %u: %02x %02x %02x %02x\n", x.c_str(), (long long)fileSize(p), (unsigned)g, h[0], h[1], h[2], h[3]); }
    uint32_t t = nowMs();
    if (isBookFile(x)) { bool ok = a.reader.open(p, err); if (ok) { a.reader.page(); a.reader.turn(1); a.reader.page(); if (!a.reader.book->paged()) { auto c = a.reader.book->cover(); if (!c) c = a.reader.book->firstPicture(); ImageInfo i{}; Bitmap b; uint32_t t1 = nowMs(); bool good = c && imageSize(*c, i) && imageDecode(*c, 540, 860, b); Serial.printf("  COVER %s: %dx%d (%u ms)\n", good ? "OK" : "none", i.w, i.h, (unsigned)(nowMs() - t1)); } }
      Serial.printf("  BOOK %s: %s %s (%u ms)\n", ok ? "OK" : "FAIL", ok ? a.reader.book->title.c_str() : "", err.c_str(), (unsigned)(nowMs() - t)); a.reader.close(); }
    else { FileSrc f(p); ImageInfo i{}; Bitmap b; bool s = imageSize(f, i), ok = s && imageDecode(f, 540, 896, b, &err); Serial.printf("  IMAGE %s: %dx%d %s (%u ms)\n", ok ? "OK" : "FAIL", i.w, i.h, err.c_str(), (unsigned)(nowMs() - t)); }
  }
  // preferences on FAT: written twice, read by another instance
  a.set.size = 40; a.set.marginMm = 5; a.set.save();
  a.set.size = 44; a.set.save();
  { static Settings again; again.load(); Serial.printf("PREFS %s: size %d margin %d recent %u\n", again.size == 44 && again.marginMm == 5 ? "OK" : "FAIL", again.size, again.marginMm, (unsigned)again.recent.size()); }
  Serial.println(readFile("/sd/paperito_cnfg/settings.toml").c_str());
  if (DIR *c = opendir("/sd/paperito_cnfg/books")) { int k = 0; while (dirent *e = readdir(c)) { k++; Serial.printf("  book state %s\n", e->d_name); } closedir(c); }
  { std::string err; bool ok = a.reader.open("/sd/links.epub", err); LinkTarget t; if (ok) t = a.reader.book->target(0, "notes.xhtml#n1"); Serial.printf("LINK %s: %s spine %d off %u\n", t.found && t.spine == 2 && t.off ? "OK" : "FAIL", t.full.c_str(), t.spine, (unsigned)t.off); }
  Serial.printf("DONE stack free %u, psram free %u, disk reads %u\n", (unsigned)uxTaskGetStackHighWaterMark(nullptr), (unsigned)ESP.getFreePsram(), (unsigned)nr);
  vTaskDelete(nullptr);
}
void setup() {
  heap_caps_malloc_extmem_enable(512);
  Serial.begin(115200); Serial.printf("psram %u\n", (unsigned)ESP.getPsramSize());
  P = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t)0x40, "sdimg");
  { esp_partition_mmap_handle_t h; const void *m; int x = esp_partition_mmap(P, 0, P->size, ESP_PARTITION_MMAP_DATA, &m, &h); img = (const uint8_t *)m; Serial.printf("map %d: %02x %02x %02x\n", x, img[0], img[1], img[2]); }
  static const ff_diskio_impl_t impl = {st, st, rd, wr, io};
  uint8_t v = 0; ff_diskio_get_drive(&v); ff_diskio_register(v, &impl);
  char drv[3] = {(char)('0' + v), ':', 0}; FATFS *fs; esp_vfs_fat_conf_t c = {.base_path = "/sd", .fat_drive = drv, .max_files = 8};
  Serial.printf("vfs %d", esp_vfs_fat_register_cfg(&c, &fs)); Serial.printf(" mount %d type %d\n", f_mount(fs, drv, 1), fs->fs_type);
  xTaskCreatePinnedToCore(run, "app", 72 * 1024, nullptr, 2, nullptr, 1);
}
void loop() { vTaskDelay(1000); }
