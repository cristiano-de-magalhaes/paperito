// PC simulator: runs the application code against a folder and a script of touches.
//   sim <root> <outdir> < script
// Script: tap x y | hold x y | left | right | up | down | idle | shot name | sleep s | clock HH MM | battery n | save | stats
#include "app.h"
#include "plat.h"
#include <cstdarg>
#include <cstring>
#include <dirent.h>
#include <dlfcn.h>
#include <malloc.h>
#include <pthread.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static std::string root, outDir;
static uint32_t skew;
static int hh = 21, mi = 47, bat = 82, presents, cleans;
static uint8_t panel[SCREEN_W * SCREEN_H];
static size_t live, peak;

// live heap, to compare with the 8 MB of the device
#ifndef __SANITIZE_ADDRESS__   // ASan brings its own allocator
extern "C" void *__libc_malloc(size_t); extern "C" void __libc_free(void *); extern "C" void *__libc_realloc(void *, size_t); extern "C" void *__libc_calloc(size_t, size_t);
static void add(void *p) { if (p) { live += malloc_usable_size(p); if (live > peak) peak = live; } }
extern "C" void *malloc(size_t n) { void *p = __libc_malloc(n); add(p); return p; }
extern "C" void *calloc(size_t a, size_t b) { void *p = __libc_calloc(a, b); add(p); return p; }
extern "C" void free(void *p) { if (p) live -= malloc_usable_size(p); __libc_free(p); }
extern "C" void *realloc(void *o, size_t n) { if (o) live -= malloc_usable_size(o); void *p = __libc_realloc(o, n); add(p); return p; }
#endif

void *bigAlloc(size_t n) { return malloc(n); }
void *bigRealloc(void *p, size_t n) { return realloc(p, n); }
void bigFree(void *p) { free(p); }
uint32_t nowMs() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000) + skew; }
Clock platClock() { return {2026, 12, 27, hh, mi, true}; }
int platBattery() { return bat; }
bool platCharging() { return false; }
bool platIdleOk() { return true; }
static std::string rootOf(const char *n) { struct stat s; std::string p = root + "/" + n; return stat(p.c_str(), &s) ? "" : p; }
std::string sdRoot() { return rootOf("sd"); }
std::string intRoot() { return rootOf("int"); }
bool platRemountSd() { return true; }
static uint64_t du(const std::string &d) { uint64_t n = 0; if (DIR *h = opendir(d.c_str())) { while (dirent *e = readdir(h)) if (e->d_name[0] != '.') n += e->d_type == DT_DIR ? du(d + "/" + e->d_name) : fileSize(d + "/" + e->d_name); closedir(h); } return n; }
void platQuiet() {}
bool platSdRecover() { return false; }
bool platDiskInfo(const std::string &r, uint64_t &t, uint64_t &u) { t = r == sdRoot() ? 31ull << 30 : 2ull << 20; u = du(r); return true; }
void platRestart() { puts("restart"); }
void platPowerOff() { puts("poweroff"); }
void logf_(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }

// same dithering to 16 levels as M5GFX's Panel_EPD
void platPresent(const Canvas &c, Rect r, Refresh m) {
  static const uint8_t B[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  presents++; cleans += m == Refresh::CLEAN;
  for (int y = r.y; y < r.y + r.h; y++) for (int x = r.x; x < r.x + r.w; x++) {
    int v = (c.px[y * c.w + x] + B[(y & 3) * 4 + (x & 3)] - 8) >> 4;
    panel[y * SCREEN_W + x] = (v < 0 ? 0 : v > 15 ? 15 : v) * 17;
  }
}

static void *run(void *) {
  static uint8_t fb[SCREEN_W * SCREEN_H];
  if (!mupdfInit() || !textInit()) { puts("init failed"); return nullptr; }
  App app;
  app.begin(fb);
  char line[512], a[400];
  int x, y;
  while (fgets(line, sizeof line, stdin)) {
    uint32_t t = nowMs();
    if (sscanf(line, "tap %d %d", &x, &y) == 2) app.touch(Touch::TAP, x, y);
    else if (sscanf(line, "hold %d %d", &x, &y) == 2) app.touch(Touch::HOLD, x, y);
    else if (sscanf(line, "pick %399[^\n]", a) == 1) app.pickFile(root + "/" + a);
    else if (!strncmp(line, "left", 4)) app.touch(Touch::LEFT, 270, 400);
    else if (!strncmp(line, "right", 5)) app.touch(Touch::RIGHT, 270, 400);
    else if (sscanf(line, "sleep %d", &x) == 1) skew += x * 1000;
    else if (sscanf(line, "clock %d %d", &hh, &mi) == 2) {}
    else if (sscanf(line, "battery %d", &bat) == 1) {}
    else if (!strncmp(line, "idle", 4)) { skew += 800; int n = 0; while (app.idle() && n++ < 100000) skew += 10; }
    else if (!strncmp(line, "save", 4)) app.beforeSleep();
    else if (sscanf(line, "open %399[^\n]", a) == 1) { std::string e; uint32_t t0 = nowMs(); bool ok = app.reader.open(root + "/" + a, e); printf("OPEN %s: %s %u ms %s\n", a, ok ? "ok" : "FAIL", nowMs() - t0, e.c_str()); }
    else if (!strncmp(line, "walk", 4)) {   // every page, forward and back
      Reader &r = app.reader;
      if (!r.isOpen()) continue;
      r.go({0, 0});
      int n = 1, bad = 0, last = r.pageNumber();
      while (r.turn(1)) { n++; if (n % 7 == 0 || r.book->spineCount() < 30) r.page(); int k = r.pageNumber(); if (r.totalKnown() && k != last + 1) bad++; last = k; }
      int back = 1;
      while (r.turn(-1)) back++;
      printf("WALK pages=%d back=%d total=%d known=%d jumps=%d toc=%zu title=\"%s\" author=\"%s\" lang=%s\n", n, back, r.pageTotal(), r.totalKnown(), bad, r.book->toc.size(), r.book->title.c_str(), r.book->author.c_str(), r.book->lang.c_str());
    }
    else if (sscanf(line, "goto %d", &x) == 1) { app.reader.goPermille(x); }
    else if (sscanf(line, "shot %399s", a) == 1) {
      std::string p = outDir + "/" + a + ".pgm";
      FILE *f = fopen(p.c_str(), "wb");
      fprintf(f, "P5\n%d %d\n255\n", SCREEN_W, SCREEN_H);
      fwrite(panel, 1, sizeof panel, f);
      fclose(f);
    } else if (!strncmp(line, "stats", 5)) printf("STATS peak=%zu KB live=%zu KB presents=%d cleans=%d\n", peak >> 10, live >> 10, presents, cleans);
    if (nowMs() - t > 1500) printf("slow step (%u ms): %s", nowMs() - t, line);
  }
  return nullptr;
}

int main(int c, char **v) {
  setvbuf(stdout, nullptr, _IOLBF, 0);
  root = v[1]; outDir = c > 2 ? v[2] : ".";
  // painted stack, to know how much the device task needs
  const size_t S = 1 << 20;
  uint8_t *st = (uint8_t *)aligned_alloc(4096, S);
  memset(st, 0xa5, S);
  pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstack(&at, st, S);
  pthread_t t; pthread_create(&t, &at, run, nullptr); pthread_join(t, nullptr);
  size_t i = 0; while (i < S && st[i] == 0xa5) i++;
  printf("STACK %zu KB\n", (S - i) >> 10);
}
